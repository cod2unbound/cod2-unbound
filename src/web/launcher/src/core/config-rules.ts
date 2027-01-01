import { compareText } from "./bytes.ts"
import type { ConfigDialect } from "./config-document.ts"

// What a league, a mod or an edition allows, each rule with the place it is taken from
// (ConfigRulesets.json), and how a value stands against the rules the player picked.

export type ConfigRuleStatus = "ok" | "warning" | "violation" | "unknown" | "conflict"
export type ConfigConstraintKind = "range" | "exact" | "forbiddenValues" | "disabledCommand" | "ownership"

export interface ConfigRuleSource {
  readonly sourceURL: string
  readonly sourceDate: string
  readonly quoteReference: string
  readonly quote: string
  readonly enforcedBy: "code" | "modScript" | "paper"
  readonly archiveTimestamp?: string | null
}

export interface ConfigRuleConstraint {
  readonly kind: ConfigConstraintKind
  readonly minimum?: number | null
  readonly maximum?: number | null
  readonly value?: string | null
  readonly forbiddenValues?: ReadonlyArray<string> | null
  readonly resetValue?: string | null
  readonly integer?: boolean | null
}

export interface ConfigSettingRule {
  readonly id: string
  readonly setting: string
  readonly constraint: ConfigRuleConstraint
  readonly serverOwned: boolean
  readonly advisory: boolean
  readonly reason: string
  readonly sources: ReadonlyArray<ConfigRuleSource>
}

export interface ConfigRuleset {
  readonly id: string
  readonly title: string
  readonly version: string
  /** Later versions whose rules were compared and are the same. */
  readonly alsoVersions?: ReadonlyArray<string> | null
  readonly mode: ConfigDialect
  readonly baseID?: string | null
  readonly scope: string
  readonly rules: ReadonlyArray<ConfigSettingRule>
  readonly sources: ReadonlyArray<ConfigRuleSource>
}

export interface ConfigRulesData {
  readonly schemaVersion: number
  readonly version: string
  readonly researchedOn: string
  readonly rulesets: ReadonlyArray<ConfigRuleset>
  readonly conflicts: ReadonlyArray<{
    readonly id: string
    readonly setting: string
    readonly rulesetIDs: ReadonlyArray<string>
    readonly reason: string
    readonly sources: ReadonlyArray<ConfigRuleSource>
  }>
}

export interface ConfigRuleEvaluation {
  readonly setting: string
  readonly value: string | null
  readonly status: ConfigRuleStatus
  readonly reason: string
  readonly serverOwned: boolean
  readonly sources: ReadonlyArray<ConfigRuleSource>
}

/** A plain decimal number, as the rules compare them. No exponent, no words after it. */
export function ruleNumber(text: string): number | null {
  const plain = text.replaceAll(/^[\t\p{Zs}]+|[\t\p{Zs}]+$/gu, "")
  if (!/^[+-]?(\d+(\.\d*)?|\.\d+)$/.test(plain)) {
    return null
  }
  const value = Number(plain)
  return Number.isFinite(value) ? value : null
}

/** Whether two values are the same text or the same row of numbers. */
export function sameValues(left: string, right: string): boolean {
  if (left === right) {
    return true
  }
  const a = left.trim().split(/\s+/)
  const b = right.trim().split(/\s+/)
  return (
    a.length === b.length &&
    a.every((word, index) => {
      const number = ruleNumber(word)
      return number !== null && number === ruleNumber(b[index])
    })
  )
}

function accepts(value: string, constraint: ConfigRuleConstraint): boolean {
  if (constraint.kind === "range") {
    const number = ruleNumber(value)
    return (
      number !== null &&
      number >= (constraint.minimum ?? Number.NaN) &&
      number <= (constraint.maximum ?? Number.NaN) &&
      (constraint.integer !== true || Number.isInteger(number))
    )
  }
  if (constraint.kind === "exact") {
    return typeof constraint.value === "string" && sameValues(value, constraint.value)
  }
  if (constraint.kind === "forbiddenValues") {
    return !(constraint.forbiddenValues ?? []).some((other) => sameValues(value, other))
  }
  return constraint.kind === "ownership"
}

export class ConfigRules {
  readonly data: ConfigRulesData
  readonly #rulesets: ReadonlyMap<string, ConfigRuleset>
  readonly #resolved = new Map<string, ReadonlyArray<ConfigSettingRule>>()

  // The file is part of the launcher and the desktop tests read every rule of it. A page
  // checks what it would otherwise trip over: the version and the chain of base rulesets.
  constructor(data: ConfigRulesData) {
    if (data.schemaVersion !== 1) {
      throw Error(`Unsupported ruleset schema ${data.schemaVersion}.`)
    }
    this.data = data
    this.#rulesets = new Map(data.rulesets.map((ruleset) => [ruleset.id, ruleset]))
    for (const ruleset of data.rulesets) {
      this.#resolved.set(ruleset.id, this.#resolve(ruleset, []))
    }
  }

  ruleset(id: string): ConfigRuleset | null {
    return this.#rulesets.get(id) ?? null
  }

  /** A ruleset's own rules after those of its base that it does not replace. */
  rulesOf(id: string): ReadonlyArray<ConfigSettingRule> {
    return this.#resolved.get(id) ?? []
  }

  /** The rules for a zPAM version, or for the folder named after one (zpam413). */
  zpam(
    match: { readonly version: string } | { readonly folder: string }
  ): { readonly ruleset: ConfigRuleset; readonly version: string } | null {
    for (const ruleset of this.#rulesets.values()) {
      if (!ruleset.id.startsWith("zpam-")) {
        continue
      }
      for (const version of [ruleset.version, ...(ruleset.alsoVersions ?? [])]) {
        if (
          "version" in match
            ? version === match.version
            : `zpam${version.replaceAll(".", "")}` === match.folder
        ) {
          return { ruleset, version }
        }
      }
    }
    return null
  }

  /** The rules of several rulesets together, by setting name in lower case and in the order of those names. */
  bySetting(ids: ReadonlyArray<string>): ReadonlyMap<string, ReadonlyArray<ConfigSettingRule>> {
    const result = new Map<string, Array<ConfigSettingRule>>()
    for (const rule of ids.flatMap((id) => this.rulesOf(id))) {
      const name = rule.setting.toLowerCase()
      const matched = result.get(name)
      if (matched) {
        matched.push(rule)
      } else {
        result.set(name, [rule])
      }
    }
    return new Map([...result].sort(([left], [right]) => compareText(left, right)))
  }

  knowsSelection(ids: ReadonlyArray<string>, dialect: ConfigDialect): boolean {
    return ids.length > 0 && ids.every((id) => this.ruleset(id)?.mode === dialect)
  }

  isServerOwned(setting: string, ids: ReadonlyArray<string>): boolean {
    return this.#matching(setting, ids).some((rule) => rule.serverOwned)
  }

  evaluate(
    setting: string,
    value: string | null,
    ids: ReadonlyArray<string>,
    dialect: ConfigDialect
  ): ConfigRuleEvaluation {
    const matched = this.#matching(setting, ids)
    const result = (status: ConfigRuleStatus, reason: string): ConfigRuleEvaluation => ({
      setting,
      value,
      status,
      reason,
      serverOwned: matched.some((rule) => rule.serverOwned),
      sources: matched.flatMap((rule) => rule.sources),
    })
    if (!this.knowsSelection(ids, dialect) || matched.length === 0) {
      return result("unknown", "No verified rule for this setting and target. Compatibility is not assessed.")
    }
    const conflict = this.data.conflicts.find(
      (item) =>
        item.setting.toLowerCase() === setting.toLowerCase() &&
        item.rulesetIDs.every((id) => ids.includes(id))
    )
    if (conflict) {
      return result("conflict", conflict.reason)
    }
    if (value === null) {
      return result("unknown", "No direct value is available. Runtime or script state is not assessed.")
    }
    const constraints = matched.filter((rule) => rule.constraint.kind !== "ownership")
    if (constraints.length === 0) {
      return result("unknown", "This setting is controlled by the server; its runtime value is not assessed.")
    }
    const violated = constraints.find((rule) => !rule.advisory && !accepts(value, rule.constraint))
    if (violated) {
      return result("violation", violated.reason)
    }
    const advice = constraints.find((rule) => rule.advisory)
    if (advice) {
      return result("warning", advice.reason)
    }
    return result(
      "ok",
      `Matches the cited setting rules. ${constraints.map((rule) => rule.reason).join(" ")}`
    )
  }

  #matching(setting: string, ids: ReadonlyArray<string>): Array<ConfigSettingRule> {
    const name = setting.toLowerCase()
    return ids.flatMap((id) => this.rulesOf(id)).filter((rule) => rule.setting.toLowerCase() === name)
  }

  #resolve(ruleset: ConfigRuleset, seen: ReadonlyArray<string>): ReadonlyArray<ConfigSettingRule> {
    if (seen.includes(ruleset.id)) {
      throw Error(`Ruleset ${ruleset.id} is based on itself.`)
    }
    if (typeof ruleset.baseID !== "string") {
      return ruleset.rules
    }
    const base = this.#rulesets.get(ruleset.baseID)
    if (!base || base.mode !== ruleset.mode) {
      throw Error(`Ruleset ${ruleset.id} has an unknown base.`)
    }
    const own = new Set(ruleset.rules.map((rule) => rule.setting.toLowerCase()))
    return [
      ...this.#resolve(base, [...seen, ruleset.id]).filter((rule) => !own.has(rule.setting.toLowerCase())),
      ...ruleset.rules,
    ]
  }
}
