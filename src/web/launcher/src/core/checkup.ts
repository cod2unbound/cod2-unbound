import { isEditable } from "./config-catalog.ts"
import type { ConfigCatalog } from "./config-catalog.ts"
import type { ConfigDialect, ConfigDocument } from "./config-document.ts"
import { ruleNumber, sameValues } from "./config-rules.ts"
import type { ConfigRuleEvaluation, ConfigRuleSource, ConfigRules } from "./config-rules.ts"
import { acceptsNumber, settingSpec, turnDistance } from "./config-values.ts"
import { ConfigProfileError, isLocked, sameVersion } from "./profile.ts"
import type { ConfigProfileRead, ConfigProfileVersion } from "./profile.ts"
import { reviewScripts } from "./script-review.ts"

// Check-up: how a loadout stands against the rules the player picked, and the few changes
// that have a cited reason (ConfigOptimizer.json). It never guesses at what it did not measure.

export type ConfigTuneFor = "competitive" | "balanced" | "bestLooking"
export type ConfigCheckupArea = "movement" | "aim" | "connection" | "visibility"

export interface ConfigOptimizerRule {
  readonly id: string
  readonly area: ConfigCheckupArea
  readonly when: "outsideCompetitiveBand" | "different" | "greaterThan"
  readonly setting: string
  readonly suggest: Readonly<Partial<Record<ConfigDialect, string>>>
  readonly additionalChanges?: ReadonlyArray<{
    readonly setting: string
    readonly suggest: Readonly<Partial<Record<ConfigDialect, string>>>
  }> | null
  readonly title: string
  readonly why: string
  readonly notice: string
  readonly evidence: string
  readonly sources: ReadonlyArray<ConfigRuleSource>
  readonly tuneFor: ReadonlyArray<ConfigTuneFor>
}

export interface ConfigOptimizerData {
  readonly schemaVersion: number
  readonly version: string
  readonly rules: ReadonlyArray<ConfigOptimizerRule>
}

export interface ConfigCheckupMeasurements {
  readonly frameTimeP99?: number | null
  readonly mousePollingHz?: number | null
  readonly ping?: number | null
  readonly packetLossPercent?: number | null
  /** What was measured, such as a match. Figures without it are not shown. */
  readonly source?: string | null
}

export interface ConfigCheckupDial {
  readonly area: ConfigCheckupArea
  readonly value: number | null
  readonly unit: string | null
  readonly source: string | null
}

export interface ConfigCheckupChange {
  readonly setting: string
  readonly oldValue: string | null
  readonly newValue: string
}

export interface ConfigCheckupSuggestion {
  readonly id: string
  readonly area: ConfigCheckupArea
  readonly title: string
  readonly why: string
  readonly notice: string
  readonly changes: ReadonlyArray<ConfigCheckupChange>
  readonly evidence: ReadonlyArray<{
    readonly kind: "configuration" | "policy" | "inference"
    readonly detail: string
  }>
  readonly sources: ReadonlyArray<ConfigRuleSource>
}

export interface ConfigCheckupReport {
  readonly profileId: string
  readonly expectedVersion: ConfigProfileVersion
  readonly rulesetIds: ReadonlyArray<string>
  readonly tuneFor: ConfigTuneFor
  readonly dialect: ConfigDialect
  readonly suggestions: ReadonlyArray<ConfigCheckupSuggestion>
  readonly dials: ReadonlyArray<ConfigCheckupDial>
  readonly policy: ReadonlyArray<ConfigRuleEvaluation>
  readonly limitations: ReadonlyArray<string>
  readonly unresolvedScripts: boolean
}

export interface ConfigCheckupEdit {
  readonly document: ConfigDocument
  readonly changes: ReadonlyArray<ConfigCheckupChange>
  readonly summary: string
}

export interface ConfigCheckupOptions {
  /** The edition to check for, when it is not the loadout's own. */
  readonly dialect?: ConfigDialect
  readonly measurements?: ConfigCheckupMeasurements
  readonly dismissed?: ReadonlySet<string>
}

export class ConfigCheckup {
  readonly #catalog: ConfigCatalog
  readonly #rules: ConfigRules
  readonly #optimizer: ConfigOptimizerData

  constructor(catalog: ConfigCatalog, rules: ConfigRules, optimizer: ConfigOptimizerData) {
    if (optimizer.schemaVersion !== 1) {
      throw Error(`Unsupported optimizer schema ${optimizer.schemaVersion}.`)
    }
    this.#catalog = catalog
    this.#rules = rules
    this.#optimizer = optimizer
  }

  evaluate(
    profile: ConfigProfileRead,
    rulesetIds: ReadonlyArray<string>,
    tuneFor: ConfigTuneFor,
    {
      dialect = profile.document.dialect,
      measurements = {},
      dismissed = new Set(),
    }: ConfigCheckupOptions = {}
  ): ConfigCheckupReport {
    const catalog = this.#catalog
    const rules = this.#rules
    const { document } = profile
    const known = rules.knowsSelection(rulesetIds, dialect)
    const script = reviewScripts(profile, catalog)
    const limitations = [
      "Advice uses direct config values and cited code. Performance and compatibility beyond the listed rules are not assessed.",
    ]
    if (!known) {
      limitations.push("Unknown rules or a client-mode mismatch: compatibility is not assessed.")
    }
    if (script.unresolved) {
      limitations.push(
        "Scripts, external configs or parser diagnostics prevent a complete static review. Resolve them before applying advice."
      )
    }
    if (script.changedSettings.size > 0) {
      limitations.push(
        "Config commands or binds can change the listed settings; their runtime values are not assessed."
      )
    }
    if (typeof measurements.packetLossPercent !== "number") {
      limitations.push("Packet loss: Not measured.")
    }

    const covered = rules.bySetting(rulesetIds)
    const canChange = (name: string, value: string): boolean => {
      const setting = catalog.setting(name)
      const variant = setting?.variants[dialect]
      return (
        !isLocked(profile.metadata, name) &&
        !script.changedSettings.has(name.toLowerCase()) &&
        !rules.isServerOwned(name, rulesetIds) &&
        !!setting &&
        !!variant &&
        isEditable(setting, dialect) &&
        !variant.serverControlled &&
        acceptsNumber(value, variant) &&
        rules.evaluate(name, value, rulesetIds, dialect).status === "ok"
      )
    }
    const suggestion = (rule: ConfigOptimizerRule): ConfigCheckupSuggestion | null => {
      const current = document.effectiveSetting(rule.setting)
      const proposed = rule.suggest[dialect]
      const number = current === null ? null : ruleNumber(current)
      if (
        !rule.tuneFor.includes(tuneFor) ||
        dismissed.has(rule.id) ||
        proposed === undefined ||
        !canChange(rule.setting, proposed) ||
        current === null ||
        number === null ||
        sameValues(current, proposed)
      ) {
        return null
      }
      if (rule.when === "greaterThan") {
        const threshold = ruleNumber(proposed)
        if (threshold === null || number <= threshold) {
          return null
        }
      }
      if (rule.when === "outsideCompetitiveBand") {
        const minimum =
          covered
            .get(rule.setting.toLowerCase())
            ?.find(({ constraint }) => constraint.kind === "range" && constraint.maximum === 250)?.constraint
            .minimum ?? null
        if (minimum === null || (number >= minimum && number <= 250 && Number.isInteger(number))) {
          return null
        }
      }
      const changes: Array<ConfigCheckupChange> = [
        { setting: rule.setting, oldValue: current, newValue: proposed },
      ]
      for (const extra of rule.additionalChanges ?? []) {
        const oldValue = document.effectiveSetting(extra.setting)
        const newValue = extra.suggest[dialect]
        if (newValue === undefined || script.changedSettings.has(extra.setting.toLowerCase())) {
          return null
        }
        if (oldValue !== null && sameValues(oldValue, newValue)) {
          continue
        }
        if (!canChange(extra.setting, newValue)) {
          return null
        }
        changes.push({ setting: extra.setting, oldValue, newValue })
      }
      const { id, area, title, why, notice, sources } = rule
      return {
        id,
        area,
        title,
        why,
        notice,
        sources,
        changes,
        evidence: [
          ...changes.map(
            (change) =>
              ({
                kind: "configuration",
                detail: `${change.setting} = ${change.oldValue ?? "not present"}`,
              }) as const
          ),
          { kind: "policy", detail: rulesetIds.join(", ") },
          { kind: "inference", detail: rule.evidence },
        ],
      }
    }

    const policy = [...covered].map(([name, matched]): ConfigRuleEvaluation => {
      const disabled = matched.some(({ constraint }) => constraint.kind === "disabledCommand")
      const value = disabled ? (script.commands.has(name) ? "used" : null) : document.effectiveSetting(name)
      const result = rules.evaluate(name, value, rulesetIds, dialect)
      if (!disabled && script.changedSettings.has(name)) {
        return {
          ...result,
          status: "unknown",
          reason: "A config or bind command can change this setting; its runtime value is not assessed.",
        }
      }
      if (script.unresolved && result.status !== "violation" && result.status !== "conflict") {
        return {
          ...result,
          status: "unknown",
          reason:
            "Only direct assignments are visible; unresolved scripts or parser diagnostics prevent a policy judgment.",
        }
      }
      return result
    })
    const sensitivity = catalog.setting("sensitivity")
    const distance = turnDistance(
      document,
      profile.metadata.dpi,
      sensitivity && (settingSpec(sensitivity, dialect)?.defaultText ?? null)
    )
    return {
      profileId: profile.profile.id,
      expectedVersion: profile.version,
      rulesetIds,
      tuneFor,
      dialect,
      suggestions:
        known && !script.unresolved ? this.#optimizer.rules.flatMap((rule) => suggestion(rule) ?? []) : [],
      dials: dials(
        measurements,
        distance === null ? null : `${distance.toFixed(1)} cm per full turn from this loadout’s DPI`
      ),
      policy,
      limitations,
      unresolvedScripts: script.unresolved,
    }
  }

  /** The edit for the chosen suggestions, checked again against the loadout as it is now. */
  prepare(
    report: ConfigCheckupReport,
    ids: ReadonlySet<string>,
    current: ConfigProfileRead
  ): ConfigCheckupEdit {
    if (ids.size === 0) {
      throw Error("Choose at least one suggestion.")
    }
    if (!this.#rules.knowsSelection(report.rulesetIds, report.dialect)) {
      throw Error("The selected rules are unknown.")
    }
    if (current.profile.id !== report.profileId || !sameVersion(current.version, report.expectedVersion)) {
      throw new ConfigProfileError("conflict")
    }
    const reviewed = this.evaluate(current, report.rulesetIds, report.tuneFor, { dialect: report.dialect })
    const chosen = reviewed.suggestions.filter((item) => ids.has(item.id))
    const seen = new Set(report.suggestions.map((item) => JSON.stringify(item)))
    const changes = chosen.flatMap((item) => item.changes)
    if (
      chosen.length !== ids.size ||
      !chosen.every((item) => seen.has(JSON.stringify(item))) ||
      new Set(changes.map((change) => change.setting.toLowerCase())).size !== changes.length
    ) {
      throw new ConfigProfileError("conflict")
    }
    const document = changes.reduce(
      (edited, change) => edited.setSetting(change.setting, change.newValue),
      current.document
    )
    return { document, changes, summary: chosen.map((item) => item.title).join("; ") }
  }

  /** Throws unless the version from before these changes may come back. */
  checkUndo(
    changes: ReadonlyArray<ConfigCheckupChange>,
    after: ConfigProfileVersion,
    current: ConfigProfileRead,
    rulesetIds: ReadonlyArray<string>,
    dialect: ConfigDialect = current.document.dialect
  ): void {
    if (!sameVersion(current.version, after)) {
      throw new ConfigProfileError("conflict")
    }
    if (!this.#rules.knowsSelection(rulesetIds, dialect)) {
      throw Error("The selected rules are unknown.")
    }
    for (const { setting: name } of changes) {
      const setting = this.#catalog.setting(name)
      if (
        isLocked(current.metadata, name) ||
        this.#rules.isServerOwned(name, rulesetIds) ||
        !setting ||
        !isEditable(setting, dialect)
      ) {
        throw Error(`Unlock ${name} before changing this setting.`)
      }
    }
  }
}

function dials(data: ConfigCheckupMeasurements, aim: string | null): Array<ConfigCheckupDial> {
  const source = data.source?.trim() ? data.source : null
  const measured = (value: number | null | undefined, zero: boolean): number | null =>
    source !== null && typeof value === "number" && Number.isFinite(value) && (zero ? value >= 0 : value > 0)
      ? value
      : null
  return [
    { area: "movement", value: measured(data.frameTimeP99, false), unit: "ms (p99)", source },
    {
      area: "aim",
      value: measured(data.mousePollingHz, false),
      unit: "Hz",
      source: [source, aim].filter(Boolean).join(" · ") || null,
    },
    { area: "connection", value: measured(data.ping, true), unit: "ms (ping)", source },
    { area: "visibility", value: null, unit: null, source: null },
  ]
}
