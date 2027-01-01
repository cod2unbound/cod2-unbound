import type { ConfigDialect } from "../core/config-document.ts"
import type { ConfigRuleset } from "../core/config-rules.ts"
import { displaySetting, formatNumber, settingSpec } from "../core/config-values.ts"
import type { ConfigSettingSpec } from "../core/config-values.ts"
import { ConfigProfileStore } from "../core/profile-store.ts"
import type { ConfigProfileRead } from "../core/profile.ts"
import { ServerConnection, checkReady } from "../core/ready-check.ts"
import type { ConfigReadyReport } from "../core/ready-check.ts"
import type { ConfigsData } from "./configs-data.ts"
import type { ConfigsFiles } from "./configs.ts"
import type { JoinChoice } from "./join-choice.ts"
import type { ServerClaims } from "./server-state.ts"
import { wordsOf } from "./storage-words.ts"

// The ready check beside a server: whether the loadout in use fits the rules the server says it runs, and what can be
// changed for that server alone. A server's word is a claim, so anything odd in it ends in "unknown", never in "ready".

export interface ReadyTarget {
  readonly address: string
  readonly name: string
  readonly claims: ServerClaims
  readonly dialect: ConfigDialect
}

export interface ReadyLoadout {
  readonly id: string
  readonly name: string
}

export type ReadyFinding =
  | { readonly kind: "ready"; readonly note: string | null }
  | {
      readonly kind: "needs"
      readonly title: string
      readonly lines: ReadonlyArray<string>
      readonly canFix: boolean
      readonly fixes: string
    }
  | {
      readonly kind: "unknown"
      readonly title: string
      readonly text: string
      /** Whether asking the server once more can help. */ readonly again: boolean
    }

export interface ReadyState {
  /** The server this is about. Null until its check is done. */
  readonly address: string | null
  /** The loadout the next game uses anyway. */
  readonly own: ReadyLoadout | null
  /** Another one, chosen for this server only. */
  readonly using: ReadyLoadout | null
  /** The values chosen for this server only, in words. */
  readonly fixed: string | null
  readonly finding: ReadyFinding | null
  /** Another loadout that fits this server as it is. */
  readonly fitting: ReadyLoadout | null
  readonly running: boolean
  readonly problem: string | null
}

const nothing: ReadyState = {
  address: null,
  own: null,
  using: null,
  fixed: null,
  finding: null,
  fitting: null,
  running: false,
  problem: null,
}

type ReadinessMessage = { title: string; text: string; again: boolean }

export class ReadyWords {
  readonly #data: ConfigsData
  readonly #dialect: ConfigDialect

  constructor(data: ConfigsData, dialect: ConfigDialect) {
    this.#data = data
    this.#dialect = dialect
  }

  #spec(name: string): ConfigSettingSpec | null {
    const setting = this.#data.catalog.setting(name)
    return setting && settingSpec(setting, this.#dialect)
  }

  #title(name: string): string {
    return this.#data.catalog.setting(name)?.title ?? name
  }

  /** The number alone when the setting's name says what it counts. */
  #shown(name: string, value: string | null): string {
    const spec = this.#spec(name)
    if (value === null) {
      return "not set"
    }
    if (!spec) {
      return value
    }
    const number = Number(value)
    return spec.setting.control.labels || spec.type === "bool" || !Number.isFinite(number)
      ? displaySetting(spec, value)
      : formatNumber(number, spec.type === "int")
  }

  #allowed(name: string, { rulesetIds }: ConfigReadyReport): string {
    for (const { constraint, advisory } of this.#data.rules.bySetting(rulesetIds).get(name.toLowerCase()) ??
      []) {
      if (advisory) {
        continue
      }
      const { kind, minimum, maximum, value, forbiddenValues } = constraint
      if (kind === "range" && typeof minimum === "number" && typeof maximum === "number") {
        return ` This server allows ${formatNumber(minimum)} to ${formatNumber(maximum)}.`
      }
      if (kind === "exact" && typeof value === "string") {
        return ` This server uses ${this.#shown(name, value)}.`
      }
      if (kind === "forbiddenValues" && forbiddenValues?.length) {
        return ` This server doesn’t allow ${forbiddenValues.map((item) => this.#shown(name, item)).join(" or ")}.`
      }
    }
    return ""
  }

  values(values: ReadonlyMap<string, string>): string {
    return [...values].map(([name, value]) => `${this.#title(name)} ${this.#shown(name, value)}`).join(", ")
  }

  finding(report: ConfigReadyReport, loadout: string, now: number, observedAt: number): ReadyFinding {
    if (report.status === "unknown") {
      return { kind: "unknown", ...this.#doubt(report, loadout, now - observedAt) }
    }
    const lines: Array<string> = []
    let serverSets = false
    for (const { setting, status, value, serverOwned } of report.details) {
      const name = this.#title(setting)
      const its = `Its ${name.charAt(0).toLowerCase()}${name.slice(1)}`
      if (setting.toLowerCase() === "wait") {
        lines.push("Binds that pause between commands won’t work here, because this server turns pauses off.")
      } else if (serverOwned) {
        serverSets ||= status !== "ok"
      } else if (status === "violation") {
        lines.push(`${its} is ${this.#shown(setting, value)}.${this.#allowed(setting, report)}`)
      } else if (status === "conflict") {
        lines.push(`${its} is ${this.#shown(setting, value)}, and the rules here disagree about it.`)
      } else if (status === "warning") {
        lines.push(`${its} is ${this.#shown(setting, value)}. The rules here advise against it.`)
      }
    }
    if (lines.length === 0) {
      return {
        kind: "ready",
        note: serverSets
          ? "This server sets some of your settings when you join. Some of them can stay that way after you leave."
          : null,
      }
    }
    return {
      kind: "needs",
      lines,
      canFix: report.fixes.size > 0,
      fixes: this.values(report.fixes),
      title: `Your ${loadout} loadout needs ${lines.length === 1 ? "one change" : `${lines.length} changes`} here`,
    }
  }

  /** Why nothing can be said, from the first cause that applies. */
  #doubt(
    { rulesetIds, details, dialect }: ConfigReadyReport,
    loadout: string,
    age: number
  ): ReadinessMessage {
    if (age > 60_000 || age < 0) {
      return {
        title: "Not checked",
        text: "This server answered a while ago. Check again to compare your loadout with its rules now.",
        again: true,
      }
    }
    if (rulesetIds.length === 0) {
      return {
        title: "Rules unknown",
        text: "This server doesn’t say what its rules are, so your loadout can’t be checked against them. You can still join.",
        again: true,
      }
    }
    const { rules } = this.#data
    const [ruleset] = rulesetIds.flatMap((id): Array<ConfigRuleset> => {
      const found = rules.ruleset(id)
      return found ? [found] : []
    })
    if (ruleset && ruleset.mode !== dialect) {
      return {
        title: "Rules not checked",
        text: `This server runs ${ruleset.title}, and you join it with ${dialect === "cod2x" ? "CoD2x" : "Original 1.3"}. Its rules are written for the other version, so your loadout can’t be checked against them. You can still join.`,
        again: false,
      }
    }
    const open = details.filter(
      ({ status, value, serverOwned }) => status === "unknown" && value === null && !serverOwned
    )
    if (open.length > 0) {
      const [first, second, ...rest] = open.map(({ setting }) => this.#title(setting))
      const named = [first, second, rest.length > 0 ? `${rest.length} more` : undefined]
        .filter((name) => name !== undefined)
        .join(rest.length > 0 ? ", " : " and ")
      return {
        title: "Not fully checked",
        text: `Your ${loadout} loadout leaves settings to the game that this server has rules for: ${named}. You can still join.`,
        again: false,
      }
    }
    return {
      title: "Not fully checked",
      text: `Something in your ${loadout} loadout or in this server’s answer can’t be read for sure, so nothing is promised. You can still join.`,
      again: true,
    }
  }
}

export class ReadyCheck {
  readonly #files: ConfigsFiles
  readonly #data: ConfigsData
  readonly #choose: (choice: JoinChoice | null) => void
  readonly #now: () => number
  readonly #connection = new ServerConnection()
  readonly #listeners = new Set<() => void>()
  #target: ReadyTarget | null = null
  #report: ConfigReadyReport | null = null
  #turn = 0
  state: ReadyState = nothing

  /** `choose` hears what a join of the server shown would play with. */
  constructor(
    files: ConfigsFiles,
    data: ConfigsData,
    choose: (choice: JoinChoice | null) => void,
    now: () => number = Date.now
  ) {
    this.#files = files
    this.#data = data
    this.#choose = choose
    this.#now = now
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  /** Looks at a server, or at nothing. What was chosen for another server is forgotten. */
  async look(target: ReadyTarget | null): Promise<void> {
    this.#connection.select(target?.address ?? null)
    this.#target = target
    const turn = ++this.#turn
    if (!target) {
      return this.#show(nothing)
    }
    if (this.state.address !== null && this.state.address !== target.address) {
      this.#show(nothing)
    }
    try {
      const next = await this.#check(target)
      if (turn === this.#turn) {
        this.#show(next)
      }
    } catch (error) {
      if (turn === this.#turn) {
        this.#show({
          ...nothing,
          address: target.address,
          problem: wordsOf(error, "Your loadout can’t be read."),
        })
      }
    }
  }

  /** Uses the server's values while the player is on it, and leaves the loadout alone. */
  fix(): Promise<void> {
    return this.#change(() => {
      if (this.#report) {
        this.#connection.fix(this.#report)
      }
    })
  }

  /** Plays with another loadout on this server only. */
  use(id: string): Promise<void> {
    return this.#change(() => this.#connection.useProfile(id))
  }

  undo(): Promise<void> {
    return this.#change(() => this.#connection.clear())
  }

  async #change(apply: () => void): Promise<void> {
    try {
      apply()
    } catch (error) {
      return this.#show({ ...this.state, problem: wordsOf(error, "That didn’t work. Try again.") })
    }
    await this.look(this.#target)
  }

  #store({ dialect }: ReadyTarget): ConfigProfileStore {
    return new ConfigProfileStore(this.#files, dialect, { gameIsRunning: () => this.#files.gameIsRunning })
  }

  #reviewed(
    { address, claims, dialect }: ReadyTarget,
    read: ConfigProfileRead,
    requireFresh = true
  ): ConfigReadyReport {
    return checkReady(
      { address, ...claims },
      read,
      dialect,
      this.#data.catalog,
      this.#data.rules,
      this.#now(),
      { requireFresh }
    )
  }

  async #check(target: ReadyTarget): Promise<ReadyState> {
    const store = this.#store(target)
    const listed = (await store.list()).filter(({ problem }) => problem === null)
    const named = (id: string | null | undefined): ReadyLoadout | null => {
      const found = listed.find((loadout) => loadout.id === id)
      return found ? { id: found.id, name: found.displayName } : null
    }
    const own = named(listed.find(({ isActive }) => isActive)?.id)
    const using = named(this.#connection.profileId)
    const played = using ?? own
    const running = this.#files.gameIsRunning
    if (!played) {
      return { ...nothing, address: target.address, running }
    }
    const words = new ReadyWords(this.#data, target.dialect)
    const { overrides } = this.#connection
    // What was confirmed for this server stands until it is taken back; the start checks it once more.
    const report = this.#reviewed(target, await store.read(played.id), overrides.size === 0)
    this.#report = report
    const finding = words.finding(report, played.name, this.#now(), target.claims.observedAt)
    let fitting: ReadyLoadout | null = null
    if (finding.kind === "needs" && overrides.size === 0) {
      for (const { id } of listed) {
        if (id === played.id) {
          continue
        }
        const other = this.#reviewed(target, await store.read(id))
        if (words.finding(other, "", this.#now(), target.claims.observedAt).kind !== "ready") {
          continue
        }
        fitting = named(id)
        break
      }
    }
    return {
      address: target.address,
      own,
      using,
      fixed: overrides.size > 0 ? words.values(overrides) : null,
      finding,
      fitting,
      running,
      problem: null,
    }
  }

  #show(state: ReadyState): void {
    this.state = state
    const { address, using, fixed, finding } = state
    const target = this.#target
    this.#choose(
      address === null || !target
        ? null
        : {
            address,
            label: using
              ? `Join with ${using.name}`
              : fixed === null && finding?.kind === "needs"
                ? "Join Anyway"
                : null,
            begin: using || fixed !== null ? () => this.#begin(target) : null,
          }
    )
    for (const listener of this.#listeners) {
      listener()
    }
  }

  async #begin(target: ReadyTarget): Promise<{ id: string; settings: ReadonlyArray<string> }> {
    const store = this.#store(target)
    const id = this.#connection.profileId ?? (await store.list()).find(({ isActive }) => isActive)?.id
    if (id === undefined) {
      throw Error("The loadout for this server is gone. Choose again.")
    }
    const read = await store.read(id)
    const values =
      this.#connection.launch(target.address, read, this.#reviewed(target, read, false)) ??
      new Map<string, string>()
    return { id: await store.stageConnection(id, read.version, values), settings: [...values.keys()] }
  }
}
