import type { CrashNote } from "../game-record.ts"
import { ReportBlanker } from "../core/problem-report-blanker.ts"
import { crashReason, redactReport } from "../core/log-filter.ts"
import { utf8Bytes } from "../core/bytes.ts"
import { pageEnv } from "./env.ts"
import { crashReports } from "./game-logs.ts"
import type { CrashService } from "./services.ts"
import type { LauncherSettings } from "./settings.ts"
import { crashFiles } from "./session-log.ts"

// Sends the report of a game that stopped by itself, only when the player had said yes before it stopped and still says
// so. One try for each report. A no at any moment stops what is on its way.

export interface CrashFacts {
  readonly release: string
  readonly browser: string
  readonly system: string
}

/** Who kept a report from leaving: Brave, something else in this browser, or no connection at all. */
export type Stopper = "brave" | "browser" | "offline"
type Refusal = "unreadable" | "unchecked" | "tooLarge" | "key" | "silent" | "refused"
const refusals: Readonly<Record<Refusal, string>> = {
  unreadable: "it couldn’t be read.",
  unchecked: "it couldn’t be checked for private details, so it stayed in this browser.",
  tooLarge: "it was too large.",
  key: "it might contain your CD key, so it stayed in this browser.",
  silent: "the report service didn’t answer.",
  refused: "the report service didn’t accept it.",
}
const stoppers: Readonly<Record<Stopper, string>> = {
  brave: "Brave blocked the crash report, so it wasn’t sent.",
  browser: "The crash report wasn’t sent. Most likely something in this browser blocked it.",
  offline: "The crash report wasn’t sent: this page is offline.",
}
const isStopper = (outcome: string): outcome is Stopper => Object.hasOwn(stoppers, outcome)
const largest = 1 << 20
const patience = 15_000
/** How long this site may take to answer when it is asked whether the connection works. */
const sitePatience = 8000

interface CrashEnvironment {
  readonly GameLaunch: Pick<typeof GameLaunch, "scope">
  readonly Cod2Fs: Pick<typeof Cod2Fs, "opfsHomeDir">
  readonly localStorage: Pick<Storage, "getItem" | "removeItem">
  readonly fetch: typeof fetch
}

/** What a report may not say: the player's own names in the game and the passwords that the configs hold. */
export interface PrivateWords {
  readonly names: ReadonlyArray<string>
  readonly passwords: ReadonlyArray<string>
}

/** The report as it may leave this browser, or null when something in it looks like a CD key. */
export function sendable(text: string, { names, passwords }: PrivateWords): string | null {
  const redacted = redactReport(text)
  return redacted === null ? null : redactReport(new ReportBlanker(passwords, names).log(redacted))
}

const size = (part: string): number => utf8Bytes(part).length

/** One envelope: the event, and the blanked report as its attachment. It names no user, and asks the service never to
 *  keep the address it came from. */
export function envelope(
  {
    name,
    text,
    occurred,
    sent,
    extended,
    id,
  }: {
    readonly name: string
    readonly text: string
    readonly occurred: number
    readonly sent: number
    readonly extended: boolean
    readonly id: string
  },
  { release, browser, system }: CrashFacts,
  dsn: string
): string {
  const [browserName = "", version = ""] = browser.split(" ")
  const event = JSON.stringify({
    event_id: id,
    timestamp: Math.floor(occurred / 1000),
    platform: "native",
    level: "fatal",
    logentry: { formatted: crashReason(text, name) },
    release,
    tags: { engine: extended ? "cod2x" : "original", browser, system },
    contexts: { os: { type: "os", name: system }, browser: { type: "browser", name: browserName, version } },
    sdk: { name: "cod2-unbound.browser", version: release, settings: { infer_ip: "never" } },
  })

  return [
    JSON.stringify({ event_id: id, dsn, sent_at: new Date(sent).toISOString() }),
    JSON.stringify({ type: "event", length: size(event) }),
    event,
    JSON.stringify({ type: "attachment", length: size(text), filename: name, content_type: "text/plain" }),
    text,
    "",
  ].join("\n")
}

type CrashReportState = { readonly status: string; readonly stopper: Stopper | null }

export class CrashSender {
  readonly service: CrashService | null
  readonly #env: CrashEnvironment
  readonly #settings: Pick<LauncherSettings, "page" | "reload" | "subscribe">
  readonly #facts: () => CrashFacts
  readonly #privateWords: () => Promise<PrivateWords>
  readonly #listeners = new Set<() => void>()
  #sending: AbortController | null = null
  /** What Home says about the report of the last game, or nothing, and what stopped it when something did. */
  state: CrashReportState = { status: "", stopper: null }

  constructor(
    {
      service,
      settings,
      facts,
      privateWords,
    }: {
      readonly service: CrashService | null
      readonly settings: Pick<LauncherSettings, "page" | "reload" | "subscribe">
      readonly facts: () => CrashFacts
      readonly privateWords: () => Promise<PrivateWords>
    },
    env: CrashEnvironment = pageEnv
  ) {
    this.service = service
    this.#settings = settings
    this.#facts = facts
    this.#privateWords = privateWords
    this.#env = env
    settings.subscribe(() => {
      if (!this.#on) {
        this.#stop()
      }
    })
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  get #on(): boolean {
    return this.service !== null && this.#settings.page.crashReports === "yes"
  }

  /** Sends the report that the last game left, if it left one that may be sent. */
  async send(): Promise<void> {
    const note = this.#take()
    if (note === null || this.service === null || !this.#on) {
      return
    }
    const sending = (this.#sending = new AbortController())
    this.#say("Sending report…")
    const outcome = await this.#post(note, this.service, sending.signal)
    if (sending.signal.aborted) {
      return
    }
    this.#sending = null
    if (outcome === null) {
      this.#say("Report sent.")
    } else if (isStopper(outcome)) {
      this.#say(stoppers[outcome], outcome)
    } else {
      this.#say(`Report not sent: ${refusals[outcome]}`)
    }
  }

  /** The note is taken away before anything is sent, so no other tab and no later visit sends the same report. */
  #take(): CrashNote | null {
    const key = `${this.#env.GameLaunch.scope}crash`
    try {
      const note: unknown = JSON.parse(this.#env.localStorage.getItem(key) ?? "null")
      this.#env.localStorage.removeItem(key)
      if (typeof note !== "object" || note === null) {
        return null
      }
      const { name, at, extended }: Partial<Record<keyof CrashNote, unknown>> = note
      return typeof name === "string" && crashFiles.test(name) && typeof at === "number"
        ? { name, at, extended: extended === true }
        : null
    } catch {
      return null
    }
  }

  async #post(
    { name, at, extended }: CrashNote,
    service: CrashService,
    signal: AbortSignal
  ): Promise<Refusal | Stopper | null> {
    let text: string | null
    try {
      const file = (await crashReports(this.#env)).find((report) => report.name === name)
      if (!file) {
        return "unreadable"
      }
      if (file.size > largest) {
        return "tooLarge"
      }
      text = await file.text()
    } catch {
      return "unreadable"
    }
    try {
      text = sendable(text, await this.#privateWords())
    } catch {
      return "unchecked"
    }
    if (text === null) {
      return "key"
    }
    // The answer as it is stored now, which another tab may have changed a moment ago.
    this.#settings.reload()
    if (signal.aborted || !this.#on) {
      return null
    }
    const id = crypto.randomUUID().replaceAll("-", "")
    try {
      const response = await this.#env.fetch(service.endpoint, {
        method: "POST",
        body: envelope(
          { name, text, occurred: at, sent: Date.now(), extended, id },
          this.#facts(),
          service.dsn
        ),
        signal: AbortSignal.any([signal, AbortSignal.timeout(patience)]),
        cache: "no-store",
        credentials: "omit",
        redirect: "error",
        referrerPolicy: "no-referrer",
      })
      return response.ok ? null : "refused"
    } catch (error) {
      if (signal.aborted) {
        return null
      }
      return error instanceof DOMException && error.name === "TimeoutError" ? "silent" : this.#stopper(signal)
    }
  }

  /** A page isn't told why a request failed. When this site still answers, the connection is fine. */
  async #stopper(signal: AbortSignal): Promise<Stopper> {
    const answers = await this.#env
      .fetch("launcher-revision.txt", {
        method: "HEAD",
        signal: AbortSignal.any([signal, AbortSignal.timeout(sitePatience)]),
        cache: "no-store",
        credentials: "omit",
        redirect: "error",
      })
      .then(
        ({ ok }) => ok,
        () => false
      )
    if (!answers) {
      return "offline"
    }
    return this.#facts().browser.startsWith("Brave ") ? "brave" : "browser"
  }

  #stop(): void {
    this.#sending?.abort()
    this.#sending = null
    this.#say("")
  }

  #say(status: string, stopper: Stopper | null = null): void {
    if (this.state.status === status) {
      return
    }
    this.state = { status, stopper }
    for (const listener of this.#listeners) {
      listener()
    }
  }
}
