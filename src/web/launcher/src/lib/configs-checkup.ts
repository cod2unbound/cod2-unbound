import { ConfigCheckup } from "../core/checkup.ts"
import type {
  ConfigCheckupArea,
  ConfigCheckupChange,
  ConfigCheckupMeasurements,
  ConfigCheckupReport,
  ConfigCheckupSuggestion,
  ConfigTuneFor,
} from "../core/checkup.ts"
import type { ConfigCatalog } from "../core/config-catalog.ts"
import type { ConfigRuleStatus } from "../core/config-rules.ts"
import { displaySetting, formatNumber, settingSpec, turnDistance } from "../core/config-values.ts"
import { mapName, modeName } from "../core/maps.ts"
import { matchDay } from "../core/matches.ts"
import type { MatchSummary } from "../core/matches.ts"
import { sameVersion } from "../core/profile.ts"
import type { ConfigProfileRead, ConfigProfileVersion } from "../core/profile.ts"
import { rulesetTitle } from "./configs-settings.ts"
import type { Configs } from "./configs.ts"
import type { ConfigsData } from "./configs-data.ts"
import { matchSummaries } from "./last-match.ts"

// Check-up: what the last match measured, how a loadout stands against the rules, and the changes with a cited reason.
// It says what was measured and nothing else. A suggestion comes from the settings and the rules, never from a match.

export const tunes: ReadonlyArray<{ readonly value: ConfigTuneFor; readonly label: string }> = [
  { value: "competitive", label: "Competitive" },
  { value: "balanced", label: "Balanced" },
  { value: "bestLooking", label: "Best Looking" },
]

export type Tone = "ok" | "warn" | "bad" | "none"

export interface Dial {
  readonly area: ConfigCheckupArea
  readonly label: string
  readonly value: string
  readonly status: string
  readonly tone: Tone
  readonly text: string
  /** A share that was counted, in percent, for the bar. Null leaves the bar empty. */
  readonly share: number | null
}

interface Applied {
  readonly suggestion: ConfigCheckupSuggestion
  readonly before: ConfigProfileRead
  readonly after: ConfigProfileVersion
  readonly rulesetIds: ReadonlyArray<string>
}

export interface CheckupState {
  readonly tune: ConfigTuneFor
  /** Newest first. Null until they are read. */
  readonly matches: ReadonlyArray<MatchSummary> | null
  readonly unread: boolean
  readonly applied: ReadonlyArray<Applied>
  /** What was set aside, by loadout, rules and purpose. */
  readonly hidden: ReadonlyMap<string, ReadonlySet<string>>
}

export class Checkup {
  readonly #data: ConfigsData
  readonly #configs: Configs
  readonly #engine: ConfigCheckup
  readonly #read: () => Promise<ReadonlyArray<MatchSummary>>
  readonly #listeners = new Set<() => void>()
  state: CheckupState = { tune: "competitive", matches: null, unread: false, applied: [], hidden: new Map() }

  constructor(
    data: ConfigsData,
    configs: Configs,
    read: () => Promise<ReadonlyArray<MatchSummary>> = matchSummaries
  ) {
    this.#data = data
    this.#configs = configs
    this.#engine = new ConfigCheckup(data.catalog, data.rules, data.optimizer)
    this.#read = read
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  /** Reads what the game wrote about its matches. */
  async readMatches(): Promise<void> {
    try {
      this.#set({ matches: await this.#read(), unread: false })
    } catch {
      this.#set({ matches: [], unread: true })
    }
  }

  tuneFor(tune: ConfigTuneFor): void {
    this.#set({ tune })
  }

  report(
    current: ConfigProfileRead,
    ruleset: string | null,
    match: MatchSummary | null
  ): ConfigCheckupReport {
    return this.#engine.evaluate(current, ruleset === null ? [] : [ruleset], this.state.tune, {
      measurements: measured(match),
      dismissed: this.hiddenIn(current, ruleset),
    })
  }

  hiddenIn(current: ConfigProfileRead, ruleset: string | null): ReadonlySet<string> {
    return this.state.hidden.get(this.#scope(current, ruleset)) ?? new Set()
  }

  hide(id: string, current: ConfigProfileRead, ruleset: string | null): void {
    this.#set({
      hidden: new Map(this.state.hidden).set(
        this.#scope(current, ruleset),
        new Set([...this.hiddenIn(current, ruleset), id])
      ),
    })
  }

  showAgain(current: ConfigProfileRead, ruleset: string | null): void {
    this.#set({
      hidden: new Map([...this.state.hidden].filter(([scope]) => scope !== this.#scope(current, ruleset))),
    })
  }

  /** Writes one suggestion as one step of History, after checking it against the loadout as it is then. */
  async apply(report: ConfigCheckupReport, suggestion: ConfigCheckupSuggestion): Promise<void> {
    let before = null as ConfigProfileRead | null
    await this.#configs.edit(
      suggestion.title,
      (read) => {
        const { document } = this.#engine.prepare(report, new Set([suggestion.id]), read)
        before = read
        return { document }
      },
      "checkup"
    )
    const { current, failure } = this.#configs.state
    if (failure || before === null || current?.profile.id !== report.profileId) {
      return
    }
    this.#set({
      applied: [
        { suggestion, before, after: current.version, rulesetIds: report.rulesetIds },
        ...this.state.applied.filter((other) => other.suggestion.id !== suggestion.id),
      ],
    })
  }

  /** What was applied to this loadout here, and whether it can still be taken back in one step. */
  appliedTo(
    current: ConfigProfileRead
  ): ReadonlyArray<{ readonly suggestion: ConfigCheckupSuggestion; readonly canUndo: boolean }> {
    return this.state.applied
      .filter(({ before }) => before.profile.id === current.profile.id)
      .map(({ suggestion, after }) => ({ suggestion, canUndo: sameVersion(after, current.version) }))
  }

  async undo(id: string): Promise<void> {
    const applied = this.state.applied.find(({ suggestion }) => suggestion.id === id)
    if (!applied) {
      return
    }
    const { suggestion, before, after, rulesetIds } = applied
    await this.#configs.edit(
      `Took back: ${suggestion.title}`,
      (read) => {
        this.#engine.checkUndo(suggestion.changes, after, read, rulesetIds)
        return { document: before.document }
      },
      "checkup"
    )
    if (!this.#configs.state.failure) {
      this.#set({ applied: this.state.applied.filter((other) => other !== applied) })
    }
  }

  #scope({ document, profile }: ConfigProfileRead, ruleset: string | null): string {
    return JSON.stringify([document.dialect, profile.id, ruleset, this.state.tune])
  }

  #set(patch: Partial<CheckupState>): void {
    this.state = { ...this.state, ...patch }
    for (const listener of this.#listeners) {
      listener()
    }
  }

  dials(
    report: ConfigCheckupReport,
    current: ConfigProfileRead,
    match: MatchSummary | null,
    summariesOn: boolean
  ): ReadonlyArray<Dial> {
    const { catalog, rules } = this.#data
    const titles = report.rulesetIds
      .flatMap((id) => rules.ruleset(id)?.title ?? [])
      .map(rulesetTitle)
      .join(" and ")
    return [
      { area: "movement", label: "Movement", ...movement(match, summariesOn) },
      { area: "aim", label: "Aim", ...aim(current, catalog) },
      { area: "connection", label: "Connection", ...connection(match, summariesOn) },
      { area: "visibility", label: "Visibility", ...visibility(report, catalog, titles) },
    ]
  }
}

// Matches

/** A match by the time it ended, which is how an address names it. */
export const matchName = ({ endedAt }: MatchSummary): string => endedAt

type MatchSelection = { readonly match: MatchSummary | null; readonly missing: boolean }

/** The match asked for, or the last one when it is gone or none was. */
export function chosenMatch(
  matches: ReadonlyArray<MatchSummary> | null,
  name: string | null
): MatchSelection {
  const [last = null] = matches ?? []
  const asked = name === null ? null : (matches?.find((match) => matchName(match) === name) ?? null)
  return { match: asked ?? last, missing: matches !== null && name !== null && asked === null }
}

/** "today", "yesterday" or "on 20 Dec" */
export function matchWhen({ endedAt }: MatchSummary, now = new Date()): string {
  const day = matchDay(endedAt, now)
  return /^\d/.test(day)
    ? `on ${day.replace(/[A-Z]+$/, (month) => month.charAt(0) + month.slice(1).toLowerCase())}`
    : day.toLowerCase()
}

export const matchTitle = ({ map, mode }: MatchSummary): string => `${mapName(map)}, ${modeName(mode)}`

/** A figure past the range that was counted exactly is only a bound, so it isn't passed on as measured. */
const isExact = ({ frameTimeP99MS: slowest, frameTimeHistogramLimitMS: limit }: MatchSummary): boolean =>
  slowest !== null && (limit === null || slowest < limit)

function measured(match: MatchSummary | null): ConfigCheckupMeasurements {
  if (!match) {
    return {}
  }
  return {
    frameTimeP99: isExact(match) ? match.frameTimeP99MS : null,
    ping: match.pingAverageMS,
    packetLossPercent: match.packetLossPercent,
    source: matchTitle(match),
  }
}

// The four dials

type Reading = Omit<Dial, "area" | "label">
const nothing = (text: string, status = "Not measured"): Reading => ({
  value: "—",
  status,
  tone: "none",
  text,
  share: null,
})
const wait = (summariesOn: boolean, what: string): Reading =>
  nothing(summariesOn ? `Play a match to see ${what}.` : "Needs match summaries")
const inHundred = (percent: number): string => `about ${Math.max(1, Math.round(percent))} in every 100`

/** How often the game kept up with its frame rate cap. The cap can change during a match, so no number is tied to one. */
function movement(match: MatchSummary | null, summariesOn: boolean): Reading {
  if (!match || match.frameCount === 0 || match.frameTimeP99MS === null) {
    return wait(summariesOn, "how smoothly the game runs here")
  }
  const { framesUnderCap: kept, capSampleFrames: counted, frameTimeHistogramLimitMS: limit } = match
  const share = kept !== null && counted > 0 ? (100 * kept) / counted : null
  if (!isExact(match)) {
    return {
      value: "Pauses",
      status: "Long pauses",
      tone: "warn",
      share,
      text: `Some pictures took ${limit === null ? "a long time" : `${formatNumber(limit)} ms`} or more, long enough to feel like a freeze.`,
    }
  }
  if (share === null) {
    return nothing("No frame rate cap was on, so there was no cap to keep up with.", "No cap")
  }
  if (share >= 99) {
    return {
      value: "Steady",
      status: "Smooth",
      tone: "ok",
      share,
      text: `Your computer kept up with your frame rate cap ${share === 100 ? "the whole match" : "for almost the whole match"}.`,
    }
  }
  if (share >= 95) {
    return {
      value: "Some dips",
      status: "Watch",
      tone: "warn",
      share,
      text: `Now and then your computer fell below your frame rate cap, ${inHundred(100 - share)} frames. Jumps can feel different when it does.`,
    }
  }
  return {
    value: "Uneven",
    status: "Could be better",
    tone: "warn",
    share,
    text: `Your computer often fell below your frame rate cap, ${inHundred(100 - share)} frames, so jumps and aim felt less even.`,
  }
}

function aim({ document, metadata: { dpi } }: ConfigProfileRead, catalog: ConfigCatalog): Reading {
  const setting = catalog.setting("sensitivity")
  const distance = turnDistance(
    document,
    dpi,
    setting && (settingSpec(setting, document.dialect)?.defaultText ?? null)
  )
  if (distance === null || dpi === null) {
    return nothing(
      "Enter your mouse’s DPI in Binds, under Visual, to see how far you move it for a full turn."
    )
  }
  return {
    value: `${distance.toFixed(1)} cm`,
    status: "From your settings",
    tone: "none",
    share: null,
    text: `How far you move the mouse for a full turn, at ${formatNumber(dpi)} DPI.`,
  }
}

function connection(match: MatchSummary | null, summariesOn: boolean): Reading {
  if (!match) {
    return wait(summariesOn, "your ping and how steady your connection was")
  }
  const { pingAverageMS: average, pingMaximumMS: highest, packetLossPercent: lost, packetsReceived } = match
  const value = average === null ? "—" : `${Math.round(average)} ms`
  const said = highest === null ? "" : ` Your highest ping was ${Math.round(highest)} ms.`
  if (lost === null || packetsReceived === 0) {
    return {
      ...nothing(
        average === null
          ? "Your ping and how steady your connection was weren’t recorded in this match."
          : `How steady your connection was wasn’t recorded.${said}`
      ),
      value,
    }
  }
  const share = 100 - lost
  if (lost < 1) {
    return {
      value,
      status: "Steady",
      tone: "ok",
      share,
      text: `Almost every update from the server arrived.${said}`,
    }
  }
  const gone = `${inHundred(lost).replace(/^a/, "A")} updates from the server never arrived, so other players`
  return lost < 5
    ? { value, status: "Watch", tone: "warn", share, text: `${gone} may have skipped now and then.${said}` }
    : { value, status: "Could be better", tone: "warn", share, text: `${gone} often skipped.${said}` }
}

const ranks: ReadonlyArray<ConfigRuleStatus> = ["ok", "unknown", "warning", "conflict", "violation"]

function visibility(
  { policy, unresolvedScripts }: ConfigCheckupReport,
  catalog: ConfigCatalog,
  titles: string
): Reading {
  const relevant = policy.filter(({ setting }) => catalog.setting(setting)?.group === "vis")
  if (relevant.length === 0) {
    return nothing("The chosen rules say nothing about brightness or texture detail.", "Not assessed")
  }
  const worst = ranks[Math.max(...relevant.map(({ status }) => ranks.indexOf(status)))]
  const share = (100 * relevant.filter(({ status }) => status === "ok").length) / relevant.length
  switch (worst) {
    case "ok":
      return {
        value: "Within rules",
        status: "Good",
        tone: "ok",
        share,
        text: `Brightness and texture detail follow ${titles}.`,
      }
    case "violation":
      return {
        value: "Outside rules",
        status: "Needs a change",
        tone: "bad",
        share,
        text: `Brightness or texture detail breaks ${titles}.`,
      }
    case "conflict":
      return {
        value: "—",
        status: "Rules disagree",
        tone: "warn",
        share: null,
        text: "The chosen rules disagree about these settings.",
      }
    case "warning":
      return {
        value: "Advisory",
        status: "Watch",
        tone: "warn",
        share,
        text: `${titles} recommends a different value.`,
      }
    default: {
      const open = relevant.filter(({ status }) => status === "unknown")
      return nothing(
        unresolvedScripts
          ? "Advanced binds or scripts prevent a judgement."
          : open.some(({ value }) => value === null)
            ? "These rules check values this loadout doesn’t set."
            : open.some(({ serverOwned }) => serverOwned)
              ? "The server sets these values when you join."
              : "No verified rule covers these settings in this version.",
        "Not assessed"
      )
    }
  }
}

// Words

/** The advice is written for every launcher, and this one runs on any computer. */
export const plain = (text: string): string => text.replaceAll(/\b(Y|y)our Mac\b/g, "$1our computer")

export const evidenceOf = ({ evidence }: ConfigCheckupSuggestion): string =>
  plain(evidence.find(({ kind }) => kind === "inference")?.detail ?? "Based on your settings.").replace(
    /\.$/,
    ""
  )

/** "Frame rate cap: 333 fps → 250 fps" */
export function changeText(
  { setting: name, oldValue, newValue }: ConfigCheckupChange,
  { catalog }: ConfigsData,
  { document }: ConfigProfileRead
): string {
  const setting = catalog.setting(name)
  const spec = setting && settingSpec(setting, document.dialect)
  const shown = (value: string) => (spec ? displaySetting(spec, value) : value)
  return `${setting?.title ?? name}: ${oldValue === null ? "Not set" : shown(oldValue)} → ${shown(newValue)}`
}

export interface Standing {
  /** How the loadout stands against the rules. */
  readonly status: { readonly title: string; readonly tone: Tone } | null
  /** Whether the rules' own list says more. */
  readonly more: boolean
  readonly empty: { readonly title: string; readonly text: string }
}

/** One row within the rules never speaks for rows that weren't assessed. */
export function standing({ policy, rulesetIds, tuneFor }: ConfigCheckupReport, title: string): Standing {
  if (rulesetIds.length === 0) {
    return {
      status: null,
      more: false,
      empty: {
        title: "No rules chosen",
        text: "Choose the rules you play under in Settings, Expert, to get advice for them.",
      },
    }
  }
  const count = (status: ConfigRuleStatus) => policy.filter((row) => row.status === status).length
  const [broken, disagreeing, open, advised, fine] = [
    count("violation"),
    count("conflict"),
    count("unknown"),
    count("warning"),
    count("ok"),
  ]
  const all = `${policy.length} setting${policy.length === 1 ? "" : "s"}`
  const status: Standing["status"] =
    broken > 0
      ? {
          title: broken === 1 ? "1 setting breaks these rules" : `${broken} settings break these rules`,
          tone: "bad",
        }
      : disagreeing > 0
        ? { title: "The chosen rules disagree", tone: "warn" }
        : fine === 0 && advised === 0
          ? { title: "Not assessed", tone: "none" }
          : open > 0
            ? { title: `${open} of ${all} not assessed`, tone: "none" }
            : advised > 0
              ? { title: `Within the limits, ${advised} advisory`, tone: "warn" }
              : { title: `Follows ${title}`, tone: "ok" }
  const play = (tunes.find(({ value }) => value === tuneFor)?.label ?? "").toLowerCase()
  const none = "No suggestions"
  const empty =
    broken > 0 || disagreeing > 0
      ? {
          title: none,
          text: `Check-up has no change to suggest for ${play} play, but some settings break these rules or the rules disagree.`,
        }
      : open > 0
        ? {
            title: none,
            text: `Check-up couldn’t assess ${open} of ${all} these rules cover, so it doesn’t claim they all match.`,
          }
        : advised > 0
          ? {
              title: none,
              text: `No change to suggest for ${play} play, but the rules mark ${advised === 1 ? "1 setting" : `${advised} settings`} as advisory.`,
            }
          : policy.length === 0
            ? {
                title: none,
                text: `No change to suggest for ${play} play. These rules don’t cover any setting Check-up can assess here, so it doesn’t claim this loadout matches them.`,
              }
            : {
                title: "Nothing to suggest",
                text: `These settings already match every suggestion for ${play} play under these rules.`,
              }
  return { status, more: broken + disagreeing + open + advised > 0, empty }
}
