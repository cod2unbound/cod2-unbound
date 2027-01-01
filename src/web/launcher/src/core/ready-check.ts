import { compareText } from "./bytes.ts"
import { isEditable } from "./config-catalog.ts"
import type { ConfigCatalog } from "./config-catalog.ts"
import type { ConfigDialect } from "./config-document.ts"
import { ruleNumber } from "./config-rules.ts"
import type { ConfigRuleEvaluation, ConfigRules, ConfigSettingRule } from "./config-rules.ts"
import { acceptsNumber } from "./config-values.ts"
import { isLocked, sameVersion } from "./profile.ts"
import type { ConfigProfileRead, ConfigProfileVersion } from "./profile.ts"
import { reviewScripts } from "./script-review.ts"
import { canonicalAddress } from "./server-address.ts"

// Whether a loadout fits the rules a server says it runs, and which settings can be set for
// that server alone. What a server says is a claim: anything odd in it ends in "unknown".

export type ConfigReadyStatus = "matchesKnownRules" | "needsChanges" | "unknown"

export interface ReadyServer {
  readonly address: string
  readonly fields: Readonly<Record<string, string>>
  /** When the server answered, in milliseconds since 1970. */
  readonly observedAt: number | null
  /** Fields on which its two replies disagree. */
  readonly conflicts?: ReadonlyArray<string>
}

export interface ConfigReadyReport {
  readonly address: string | null
  readonly profileId: string
  readonly expectedVersion: ConfigProfileVersion
  readonly dialect: ConfigDialect
  readonly rulesetIds: ReadonlyArray<string>
  readonly status: ConfigReadyStatus
  readonly summary: string
  readonly details: ReadonlyArray<ConfigRuleEvaluation>
  readonly facts: ReadonlyMap<string, string>
  /** Settings to use on this server only. Empty when anything is unknown. */
  readonly fixes: ReadonlyMap<string, string>
  readonly limitations: ReadonlyArray<string>
}

const observedKeys: ReadonlySet<string> = new Set([
  "protocol",
  "shortversion",
  "fs_game",
  "mod",
  "_zpam",
  "g_competitive",
  "sv_fps",
  "sv_minrate",
  "sv_maxrate",
  "sv_ruleset",
  "sv_maxfps",
  "g_maxfps",
  "com_maxfps_limit",
])
/** The settings the game takes for one connection. */
export const connectionSettings: ReadonlySet<string> = new Set([
  "com_maxfps",
  "rate",
  "snaps",
  "cl_maxpackets",
  "m_filter",
  "cl_mouseaccel",
  "r_picmip",
  "r_picmip_manual",
])
const summaries: Readonly<Record<ConfigReadyStatus, string>> = {
  unknown: "We cannot verify this server's rules against this loadout.",
  needsChanges: "Review the listed differences before joining.",
  matchesKnownRules: "The directly saved values match the listed, cited rules.",
}

export function checkReady(
  server: ReadyServer | null,
  profile: ConfigProfileRead,
  dialect: ConfigDialect,
  catalog: ConfigCatalog,
  rules: ConfigRules,
  now: number,
  { requireFresh = true } = {}
): ConfigReadyReport {
  const facts = new Map<string, string>()
  let ambiguous = false
  for (const [key, value] of Object.entries(server?.fields ?? {}).sort(([left], [right]) =>
    compareText(left, right)
  )) {
    const name = key.toLowerCase()
    if (facts.has(name) && facts.get(name) !== value) {
      ambiguous = true
    }
    facts.set(name, value)
  }
  const address = server && canonicalAddress(server.address)
  const observedAt = server?.observedAt ?? null
  const age = observedAt === null ? null : (now - observedAt) / 1000
  const fresh = age !== null && (!requireFresh || (age >= 0 && age <= 60))
  const { ids, reason } = identifyRules(facts, rules)
  const known = rules.knowsSelection(ids, dialect)
  let unknown = !fresh || address === null || ambiguous || reason !== null || !known
  const limitations = [
    "Only the cited, listed config rules are checked; full match, league and live compatibility are not certified.",
    "Frame pacing, mouse polling and packet loss: Not measured. Server status ping is a query round trip.",
  ]
  const doubt = (limitation: string) => {
    unknown = true
    limitations.push(limitation)
  }
  if (!fresh) {
    limitations.push("No fresh status observation is available. Refresh before reviewing a connection fix.")
  }
  const conflicts = (server?.conflicts ?? []).map((name) => name.toLowerCase())
  if (conflicts.some((name) => observedKeys.has(name))) {
    doubt("Status and info replies advertise conflicting rule facts.")
  }
  if (reason !== null) {
    limitations.push(reason)
  }
  if (ambiguous) {
    limitations.push("Conflicting case variants of advertised fields prevent a verified review.")
  }
  if (ids.length > 0 && !known) {
    limitations.push("The advertised rules do not match this client mode.")
  }

  const script = reviewScripts(profile, catalog)
  if (script.unresolved) {
    doubt("External configs, dynamic commands or parser diagnostics prevent a complete static review.")
  }
  for (const key of ["sv_fps", "sv_minrate", "sv_maxrate"]) {
    const text = facts.get(key)
    if (text === undefined) {
      continue
    }
    const number = ruleNumber(text)
    if (number === null || number < 0 || !Number.isInteger(number)) {
      doubt(`The advertised ${key} value is not a valid nonnegative integer.`)
    }
  }
  const minimumRate = ruleNumber(facts.get("sv_minrate") ?? "")
  const maximumRate = ruleNumber(facts.get("sv_maxrate") ?? "")
  if (minimumRate !== null && maximumRate !== null && maximumRate > 0 && minimumRate > maximumRate) {
    doubt("The advertised rate bounds contradict each other.")
  }
  if (facts.has("sv_maxfps") || facts.has("g_maxfps")) {
    doubt("The advertised custom FPS limit has no verified rule mapping.")
  }
  if ((facts.get("com_maxfps_limit") ?? "0") !== "0") {
    doubt("The legacy FPS-limit flag has no verified advertised policy mapping.")
  }

  const details: Array<ConfigRuleEvaluation> = []
  const fixes = new Map<string, string>()
  const covered = rules.bySetting(ids)
  if (conflicts.some((name) => covered.has(name))) {
    unknown = true
  }
  for (const [name, matched] of covered) {
    if (matched.some(({ constraint }) => constraint.kind === "disabledCommand")) {
      if (script.commands.has(name)) {
        details.push({
          setting: name,
          value: null,
          status: "violation",
          serverOwned: false,
          sources: matched.flatMap((rule) => rule.sources),
          reason: `This server disables ${name}. Binds that pause with wait will not work here; review the bind before joining.`,
        })
      }
      continue
    }
    const value = profile.document.effectiveSetting(name)
    const result = rules.evaluate(name, value, ids, dialect)
    if (script.changedSettings.has(name)) {
      unknown = true
      details.push({
        ...result,
        status: "unknown",
        reason: "A config or bind command can change this setting; its runtime value is not assessed.",
      })
      continue
    }
    const advertised = facts.get(name)
    if (
      advertised !== undefined &&
      matched.some(({ constraint }) => constraint.kind !== "ownership") &&
      rules.evaluate(name, advertised, ids, dialect).status !== "ok"
    ) {
      doubt(`The advertised ${name} value contradicts or cannot verify the cited rule.`)
    }
    const unavailable =
      name === "com_maxfps" &&
      value !== null &&
      ruleNumber(value) === 333 &&
      matched.some(({ constraint }) => (constraint.maximum ?? 1000) <= 250)
    details.push({
      ...result,
      reason:
        (unavailable ? "333 fps is unavailable here. " : "") +
        result.reason +
        (result.serverOwned ? " The server controls this value; no temporary override is offered." : ""),
    })
    if (result.serverOwned) {
      continue
    }
    if (result.status === "unknown") {
      unknown = true
    }
    if (result.status !== "violation" || isLocked(profile.metadata, name) || !connectionSettings.has(name)) {
      continue
    }
    const setting = catalog.setting(name)
    const variant = setting?.variants[dialect]
    const proposed = replacement(value, matched)
    if (
      setting &&
      variant &&
      isEditable(setting, dialect) &&
      !variant.serverControlled &&
      proposed !== null &&
      acceptsNumber(proposed, variant, { strictSwitch: true }) &&
      rules.evaluate(name, proposed, ids, dialect).status === "ok"
    ) {
      fixes.set(name, proposed)
    }
  }

  const rate = profile.document.effectiveSetting("rate")
  const current = rate === null ? null : ruleNumber(rate)
  if (
    current !== null &&
    ((minimumRate !== null && minimumRate > 0 && current < minimumRate) ||
      (maximumRate !== null && maximumRate > 0 && current > maximumRate))
  ) {
    details.push({
      setting: "rate",
      value: rate,
      status: "warning",
      serverOwned: true,
      sources: [],
      reason:
        "Your saved rate is outside the server's advertised bounds. These bounds are claims; their runtime effect is not measured.",
    })
  }

  const status = unknown
    ? "unknown"
    : details.some(
          (item) => item.status === "violation" || item.status === "warning" || item.status === "conflict"
        )
      ? "needsChanges"
      : "matchesKnownRules"
  return {
    address,
    profileId: profile.profile.id,
    expectedVersion: profile.version,
    dialect,
    rulesetIds: ids,
    status,
    summary: summaries[status],
    details,
    facts: new Map([...facts].filter(([name]) => observedKeys.has(name) || covered.has(name))),
    fixes: unknown ? new Map() : fixes,
    limitations,
  }
}

const none = (reason: string) => ({ ids: [], reason })

type RuleSelection = { ids: ReadonlyArray<string>; reason: string | null }

/** The rulesets a server's own words point to, or why they point to none. */
function identifyRules(facts: ReadonlyMap<string, string>, rules: ConfigRules): RuleSelection {
  const protocol = facts.get("protocol")
  if (protocol !== "118" && protocol !== "120") {
    return none("No supported protocol was advertised.")
  }
  const cod2x = protocol === "120" || (facts.get("shortversion") ?? "").startsWith("1.4.")
  const mod = facts.get("fs_game")?.toLowerCase()
  const version = facts.get("_zpam")
  if (mod === undefined && facts.get("mod") !== "0" && version === undefined) {
    return none("The server didn’t say which mod it runs, or that it runs Original 1.3.")
  }
  const competitive = facts.get("g_competitive")
  if (competitive !== undefined && competitive !== "0" && competitive !== "1") {
    return none("The competitive flag is unknown.")
  }
  if (facts.has("zpam_version") || facts.has("_pam")) {
    return none("An unverified mod identity key was advertised.")
  }
  const folderVersion = mod === undefined ? undefined : rules.zpam({ folder: mod })?.version
  if (version !== undefined && folderVersion !== undefined && version !== folderVersion) {
    return none("The zPAM identities contradict each other.")
  }

  let basis: string
  const zpam = version ?? folderVersion
  if (zpam !== undefined) {
    if (mod !== undefined && mod !== "" && mod !== "zpam" && folderVersion === undefined) {
      return none("The zPAM version does not identify this mod folder.")
    }
    const policy = rules.zpam({ version: zpam })?.ruleset
    if (!policy) {
      return none("This zPAM version has no cited policy.")
    }
    if (policy.mode === "stock") {
      if (cod2x || competitive === "1") {
        return none(`The zPAM ${zpam} rules are checked only for Original 1.3 players.`)
      }
    } else if (!cod2x || competitive === "0") {
      return none(`zPAM ${zpam} requires CoD2x competitive rules, including pub.`)
    }
    basis = policy.id
  } else {
    if (mod) {
      return none("This mod has no verified policy mapping.")
    }
    if (cod2x && competitive === undefined) {
      return none("CoD2x status does not advertise whether competitive rules apply.")
    }
    if (!cod2x && competitive === "1") {
      return none("The server says it runs Original 1.3 but also turns on CoD2x competitive rules.")
    }
    basis = !cod2x ? "stock-1.3" : competitive === "1" ? "cod2x-competitive" : "public-cod2x"
  }
  const extra = facts.get("sv_ruleset")
  if (extra === undefined || extra === basis) {
    return { ids: [basis], reason: null }
  }
  const selected = rules.ruleset(extra)
  return selected && selected.mode === rules.ruleset(basis)?.mode
    ? { ids: [basis, extra], reason: null }
    : none("The advertised extra ruleset has no compatible cited policy.")
}

function replacement(value: string | null, matched: ReadonlyArray<ConfigSettingRule>): string | null {
  for (const { constraint, advisory } of matched) {
    if (advisory) {
      continue
    }
    if (constraint.kind === "exact") {
      return constraint.value ?? null
    }
    if (constraint.kind !== "range") {
      continue
    }
    if (typeof constraint.resetValue === "string") {
      return constraint.resetValue
    }
    const number = value === null ? null : ruleNumber(value)
    const { minimum, maximum } = constraint
    if (number === null || typeof minimum !== "number" || typeof maximum !== "number") {
      continue
    }
    const bounded = Math.min(Math.max(number, minimum), maximum)
    const text = String(constraint.integer === true ? Math.floor(bounded) : bounded)
    return /[.e]/.test(text) ? text : `${text}.0`
  }
  return null
}

const staleReview = "The server rules or loadout changed. Review this connection again."
const sameMap = (left: ReadonlyMap<string, string>, right: ReadonlyMap<string, string>): boolean =>
  left.size === right.size && [...left].every(([name, value]) => right.get(name) === value)

/** The loadout and temporary settings the player chose for one server. Another server starts afresh. */
export class ServerConnection {
  #address: string | null = null
  #profileId: string | null = null
  #review: ConfigReadyReport | null = null

  get address(): string | null {
    return this.#address
  }

  get profileId(): string | null {
    return this.#profileId
  }

  get overrides(): ReadonlyMap<string, string> {
    return this.#review?.fixes ?? new Map()
  }

  select(address: string | null): void {
    const canonical = address === null ? null : canonicalAddress(address)
    if (canonical === this.#address) {
      return
    }
    this.#address = canonical
    this.clear()
  }

  clear(): void {
    this.#profileId = null
    this.#review = null
  }

  useProfile(id: string): void {
    if (this.#address === null) {
      throw Error(staleReview)
    }
    this.clear()
    this.#profileId = id
  }

  fix(report: ConfigReadyReport): void {
    if (report.status === "unknown" || report.fixes.size === 0) {
      throw Error("There is no verified temporary fix for this server and loadout.")
    }
    if (
      this.#address === null ||
      this.#address !== report.address ||
      (this.#profileId !== null && this.#profileId !== report.profileId)
    ) {
      throw Error(staleReview)
    }
    this.#review = report
  }

  /** The settings to start with, or null for none. Throws when the server or the loadout is not as it was reviewed. */
  launch(
    address: string,
    profile: ConfigProfileRead,
    report: ConfigReadyReport
  ): ReadonlyMap<string, string> | null {
    const review = this.#review
    if (!review || canonicalAddress(address) !== this.#address) {
      return null
    }
    if (
      report.status === "unknown" ||
      report.address !== this.#address ||
      report.dialect !== review.dialect ||
      review.profileId !== profile.profile.id ||
      report.profileId !== profile.profile.id ||
      !sameVersion(review.expectedVersion, profile.version) ||
      !sameVersion(report.expectedVersion, profile.version) ||
      report.rulesetIds.join("\n") !== review.rulesetIds.join("\n") ||
      !sameMap(report.facts, review.facts) ||
      !sameMap(report.fixes, review.fixes)
    ) {
      throw Error(staleReview)
    }
    return review.fixes
  }
}
