import { isObject, parseJson } from "../core/json.ts"
import { pageEnv } from "./env.ts"
import type { UsageService } from "./services.ts"
import type { LauncherSettings } from "./settings.ts"
import { isUsageEvent, usageCapture, usageFacts, usageVersion } from "./usage-events.ts"
import type { UsageFacts, UsageFields, UsageName, UsageOccurrence } from "./usage-events.ts"

// Usage data, only after a yes. Events wait in this browser under a visitor number made at random, and go out a moment
// later. A no deletes both and stops what is on its way. Every step reads the stored record first, so several tabs can
// share it, and an answer given in one counts in all.

const limits = {
  waiting: 300,
  batch: 32,
  minutes: 7 * 24 * 60,
  firstDelay: 2000,
  firstRetry: 5000,
  lastRetry: 3_600_000,
  patience: 20_000,
}

interface Journal {
  readonly visitor: string
  /** The last day that was counted, so that opening the page counts once a day. */
  readonly day: number
  /** The version that was open last. */
  readonly version: string
  /** The game that was started last, until it is known how it ended. */
  readonly game: number | null
  readonly events: ReadonlyArray<UsageOccurrence>
}

interface UsageEnvironment {
  readonly GameLaunch: Pick<typeof GameLaunch, "scope">
  readonly localStorage: Pick<Storage, "getItem" | "setItem" | "removeItem">
  readonly navigator: { readonly locks?: Pick<LockManager, "request"> }
  readonly fetch: typeof fetch
  readonly setTimeout: typeof setTimeout
  readonly clearTimeout: typeof clearTimeout
}

interface UsageOptions {
  readonly service: UsageService | null
  readonly settings: Pick<LauncherSettings, "page" | "preferences" | "save" | "reload" | "subscribe">
  readonly facts: () => UsageFacts
  readonly now?: () => number
}

const uuid = /^[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}$/

const count = (stored: unknown): number =>
  typeof stored === "number" && Number.isSafeInteger(stored) ? stored : 0

type UsageState = { readonly visitor: string | null }

export class UsageData {
  readonly service: UsageService | null
  readonly #env: UsageEnvironment
  readonly #settings: UsageOptions["settings"]
  readonly #facts: () => UsageFacts
  readonly #now: () => number
  readonly #key: string
  readonly #listeners = new Set<() => void>()
  #sending: AbortController | null = null
  #timer: ReturnType<typeof setTimeout> | null = null
  #retry = limits.firstRetry
  #started = false
  #held = false
  #pendingSteps: Array<{ name: UsageName; fields: UsageOccurrence["fields"] }> = []
  /** The visitor number while usage data is on. */
  state: UsageState = { visitor: null }

  constructor({ service, settings, facts, now = Date.now }: UsageOptions, env: UsageEnvironment = pageEnv) {
    this.service = service
    this.#env = env
    this.#settings = settings
    this.#facts = facts
    this.#now = now
    this.#key = `${env.GameLaunch.scope}usage`
    this.#show()
    settings.subscribe(() => this.#follow())
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  get #on(): boolean {
    return this.service !== null && this.#settings.page.usageData === "yes"
  }

  /** The page is open and may send. A yes without its number, after its record was lost, counts as a no. */
  start(): void {
    this.#started = true
    if (!this.#on) {
      return this.#forget()
    }
    const journal = this.#read()
    if (journal === null) {
      this.#keepAnswer("no")
      return
    }
    const day = Math.floor(this.#minute / 1440)
    const version = usageVersion(this.#facts().app)
    if (journal.day < day) {
      this.#add("app opened", {})
      this.#change((kept) => ({ ...kept, day }))
    }
    if (journal.version !== version) {
      if (journal.version !== "" && version !== "unknown") {
        this.record("update installed", { from: journal.version, to: version })
      }
      this.#change((kept) => ({ ...kept, version }))
    }
    this.#later(limits.firstDelay)
  }

  /** Keeps the answer. A yes makes a new number; a no stops everything first. */
  answer(yes: boolean, where: UsageFields<"usage data turned on">["where"]): boolean {
    if (this.service === null) {
      return false
    }
    if (!yes) {
      this.#pendingSteps = []
    }
    if (yes === this.#on && (!yes || this.#read() !== null)) {
      return this.#keepAnswer(yes ? "yes" : "no")
    }
    if (!yes) {
      this.#forget()
      return this.#keepAnswer("no")
    }
    const fresh = {
      visitor: crypto.randomUUID(),
      day: 0,
      version: usageVersion(this.#facts().app),
      game: null,
      events: [],
    }
    if (!this.#write(fresh)) {
      return false
    }
    if (!this.#keepAnswer("yes")) {
      this.#forget()
      return false
    }
    this.#add("usage data turned on", { where })
    if (where === "setup" && this.#held) {
      for (const step of this.#pendingSteps) {
        this.#add(step.name, step.fields)
      }
    }
    this.#pendingSteps = []
    return true
  }

  resetNumber(): boolean {
    const journal = this.#read()
    if (!this.#on || journal === null) {
      return false
    }
    this.#stop()
    const done = this.#write({ ...journal, visitor: crypto.randomUUID(), game: null, events: [] })
    this.#show()
    return done
  }

  record<Name extends Exclude<UsageName, "app opened" | "usage data turned on" | "game ended">>(
    name: Name,
    fields: UsageFields<Name>
  ): void {
    if (
      this.#held &&
      this.service !== null &&
      this.#settings.page.usageData === "" &&
      (name === "setup step reached" || name === "setup step skipped") &&
      isUsageEvent(name, fields)
    ) {
      this.#pendingSteps.push({ name, fields: { ...fields } })
      if (this.#pendingSteps.length >= limits.waiting) {
        this.#pendingSteps.shift()
      }
      return
    }
    this.#add(name, fields)
    if (name === "game started") {
      this.#change((journal) => ({ ...journal, game: this.#minute }))
    }
  }

  /** How the game that this browser started last ended. Counted only under the number it was started with. */
  gameEnded(how: UsageFields<"game ended">["how"], ended: number): void {
    const started = this.#read()?.game ?? null
    if (started === null) {
      return
    }
    this.#add("game ended", { how, minutes: Math.max(0, Math.floor(ended / 60_000) - started) })
    this.#change((journal) => ({ ...journal, game: null }))
  }

  /** Nothing leaves during setup: what a yes given there started waits until setup is over. */
  hold(held: boolean): void {
    if (this.#held === held) {
      return
    }
    this.#held = held
    if (!held) {
      this.#pendingSteps = []
    }
    if (held) {
      this.#stop()
    } else {
      this.#later(limits.firstDelay)
    }
  }

  /** One real event as it would leave this browser. Before a yes its number is all zeros. */
  example(): string {
    const visitor = this.state.visitor ?? "00000000-0000-0000-0000-000000000000"
    return JSON.stringify(
      usageCapture(
        {
          id: crypto.randomUUID(),
          minute: this.#minute,
          name: "server joined",
          fields: { how: "from the list", game: "CoD2x" },
          facts: this.#facts(),
        },
        visitor
      ),
      null,
      2
    )
  }

  get #minute(): number {
    return Math.floor(this.#now() / 60_000)
  }

  #keepAnswer(usageData: "yes" | "no"): boolean {
    try {
      this.#settings.save(this.#settings.preferences, undefined, { ...this.#settings.page, usageData })
      return true
    } catch {
      return false
    } finally {
      this.#show()
    }
  }

  /** The settings changed here or in another tab. */
  #follow(): void {
    if (this.#settings.page.usageData === "no") {
      this.#pendingSteps = []
    }
    if (!this.#on) {
      this.#stop()
    }
    this.#show()
    if (this.#on) {
      this.#later(limits.firstDelay)
    }
  }

  #show(): void {
    const visitor = this.#on ? (this.#read()?.visitor ?? null) : null
    if (visitor === this.state.visitor) {
      return
    }
    this.state = { visitor }
    for (const listener of this.#listeners) {
      listener()
    }
  }

  #read(): Journal | null {
    try {
      const value = parseJson(this.#env.localStorage.getItem(this.#key) ?? "null")
      if (!isObject(value)) {
        return null
      }
      const { visitor, day, version, game, events } = value
      if (typeof visitor !== "string" || !uuid.test(visitor)) {
        return null
      }

      return {
        visitor,
        day: count(day),
        version: typeof version === "string" && usageVersion(version) !== "unknown" ? version : "",
        game: typeof game === "number" ? count(game) : null,
        events: (Array.isArray(events) ? events : []).filter((event) => this.#current(event)),
      }
    } catch {
      return null
    }
  }

  /** An event that may still go out: one of ours, not too old and not from the future. */
  #current(event: unknown): event is UsageOccurrence {
    if (typeof event !== "object" || event === null) {
      return false
    }
    const { id, minute, name, fields, facts }: Partial<UsageOccurrence> = event
    const now = this.#minute
    return (
      typeof id === "string" &&
      uuid.test(id) &&
      typeof minute === "number" &&
      minute <= now &&
      minute >= now - limits.minutes &&
      isUsageEvent(name, fields) &&
      typeof facts === "object" &&
      facts !== null
    )
  }

  #write(journal: Journal): boolean {
    try {
      this.#env.localStorage.setItem(this.#key, JSON.stringify(journal))
      return true
    } catch {
      return false
    }
  }

  #change(edit: (journal: Journal) => Journal): void {
    const journal = this.#read()
    if (this.#on && journal !== null) {
      this.#write(edit(journal))
    }
  }

  #add(name: UsageName, fields: UsageOccurrence["fields"]): void {
    if (!this.#on || !isUsageEvent(name, fields)) {
      return
    }
    const event: UsageOccurrence = {
      id: crypto.randomUUID(),
      minute: this.#minute,
      name,
      fields: { ...fields },
      facts: usageFacts(this.#facts()),
    }
    this.#change((journal) => ({ ...journal, events: [...journal.events, event].slice(-limits.waiting) }))
    this.#later(limits.firstDelay)
  }

  /** Deletes the number and what waits, and stops what is on its way. */
  #forget(): void {
    this.#stop()
    try {
      this.#env.localStorage.removeItem(this.#key)
    } catch {
      /* Without storage there is nothing to forget. */
    }
    this.#show()
  }

  #stop(): void {
    this.#sending?.abort()
    this.#sending = null
    if (this.#timer !== null) {
      this.#env.clearTimeout(this.#timer)
    }
    this.#timer = null
    this.#retry = limits.firstRetry
  }

  #later(delay: number): void {
    if (!this.#started || this.#held || !this.#on || this.#timer !== null || this.#sending !== null) {
      return
    }
    this.#timer = this.#env.setTimeout(() => {
      this.#timer = null
      void this.#send()
    }, delay)
  }

  /** One tab sends at a time. */
  async #send(): Promise<void> {
    if (this.#sending !== null) {
      return
    }
    const sending = (this.#sending = new AbortController())
    const post = (): Promise<boolean | null> => this.#post(sending.signal)
    const { locks } = this.#env.navigator
    const sent = await (
      locks
        ? locks.request(`${this.#key}-sending`, { ifAvailable: true }, (lock) => (lock ? post() : null))
        : post()
    ).catch(() => false)
    if (sending.signal.aborted) {
      return
    }
    this.#sending = null
    // Null when there was nothing to send, or another tab is at it.
    if (sent === null) {
      return
    }
    this.#retry = sent ? limits.firstRetry : Math.min(limits.lastRetry, this.#retry * 2)
    this.#later(sent ? limits.firstDelay : this.#retry / 2)
  }

  async #post(signal: AbortSignal): Promise<boolean | null> {
    // The answer as it is stored now, which another tab may have changed a moment ago.
    this.#settings.reload()
    const { service } = this
    const journal = this.#read()
    if (signal.aborted || service === null || !this.#on || journal === null || journal.events.length === 0) {
      return null
    }
    const batch = journal.events.slice(0, limits.batch)
    try {
      const response = await this.#env.fetch(service.endpoint, {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({
          api_key: service.key,
          batch: batch.map((event) => usageCapture(event, journal.visitor)),
        }),
        signal: AbortSignal.any([signal, AbortSignal.timeout(limits.patience)]),
        cache: "no-store",
        credentials: "omit",
        redirect: "error",
        referrerPolicy: "no-referrer",
      })
      if (!response.ok) {
        return false
      }
    } catch {
      return false
    }
    const gone = new Set(batch.map(({ id }) => id))
    this.#change((kept) => ({ ...kept, events: kept.events.filter(({ id }) => !gone.has(id)) }))
    return true
  }
}
