import { sameDocument } from "./configs-text.ts"
import { lookup } from "../core/lookup.ts"
import { checkConfig } from "../core/checker.ts"
import type { ConfigCatalog } from "../core/config-catalog.ts"
import { encodeConfigText } from "../core/config-document.ts"
import type { ConfigDialect, ConfigDocument } from "../core/config-document.ts"
import type { ConfigRuleEvaluation, ConfigRules } from "../core/config-rules.ts"
import {
  displaySetting,
  formatNumber,
  leadingInteger,
  sameSetting,
  turnDistance,
  typedNumber,
} from "../core/config-values.ts"
import type { ConfigSettingSpec } from "../core/config-values.ts"
import { isCredentialName } from "../core/credentials.ts"
import { ConfigProfileError, isLocked } from "../core/profile.ts"
import type { ConfigMetadata, ConfigProfileRead } from "../core/profile.ts"
import { isChanged } from "../core/settings-list.ts"
import type { ConfigEditor } from "./configs.ts"

// What a row of the settings pages shows, and the changes its controls make.

export interface SettingState {
  /** What the loadout says, or null when it leaves the setting to the game. */
  readonly raw: string | null
  /** What the game will use, as far as the engine's own list says. */
  readonly value: string
  readonly changed: boolean
  readonly locked: boolean
  readonly note: string | null
}

export interface Change {
  readonly summary: string
  readonly editor: ConfigEditor
}

const sameName = (left: string, right: string): boolean => left.toLowerCase() === right.toLowerCase()

// The switch for the raw mouse is in_rawmouse. Two more settings have a say: m_rawinput, the Windows spelling, which the
// game takes over its own when a file has it, and m_rinput, without which CoD2x never uses the raw mouse.
const rawSwitch = "in_rawmouse"
const windowsRaw = "m_rawinput"
const cod2xRaw = "m_rinput"

const saysOff = (document: ConfigDocument, name: string): boolean =>
  !isOn(document.effectiveSetting(name) ?? "1")

function rawMouseIn(document: ConfigDocument): string | null {
  if (document.dialect === "cod2x" && saysOff(document, cod2xRaw)) {
    return "0"
  }
  return document.effectiveSetting(windowsRaw) ?? document.effectiveSetting(rawSwitch)
}

function withRawMouse(document: ConfigDocument, value: string): ConfigDocument {
  const own = document.setSetting(rawSwitch, value)
  const both = own.effectiveSetting(windowsRaw) === null ? own : own.setSetting(windowsRaw, value)
  return isOn(value) && saysOff(both, cod2xRaw) ? both.setSetting(cod2xRaw, "1") : both
}

export function settingState(
  spec: ConfigSettingSpec,
  { document, metadata }: Pick<ConfigProfileRead, "document" | "metadata">
): SettingState {
  const raw = document.effectiveSetting(spec.setting.name)
  return {
    raw,
    value: (spec.setting.name === rawSwitch ? rawMouseIn(document) : raw) ?? spec.defaultText ?? "",
    changed: isChanged(spec, document),
    locked: isLocked(metadata, spec.setting.name),
    note: [...metadata.notes].find(([name]) => sameName(name, spec.setting.name))?.[1] ?? null,
  }
}

export const isOn = (value: string): boolean => (leadingInteger(value) ?? 0) !== 0
export const isSecret = (spec: ConfigSettingSpec): boolean =>
  isCredentialName(spec.setting.name.toLowerCase())
export const numberOf = (spec: ConfigSettingSpec, value: string): number | null =>
  typedNumber(value, spec.type)

/** A value beside its slider: the number with its unit, without the name a menu would give it. */
export function readout(spec: ConfigSettingSpec, value: string): string {
  const number = numberOf(spec, value)
  const { labels, unit } = spec.setting.control
  return number === null || !labels
    ? displaySetting(spec, value)
    : [formatNumber(number, spec.type === "int"), unit].filter(Boolean).join(" ")
}

/** The named values of a setting whose every value has a name, as the game's own menus list them. */
export function namedValues({
  setting,
  type,
  minimum,
  maximum,
}: ConfigSettingSpec): Array<{ value: string; label: string }> | null {
  const labels = setting.control.labels ?? {}
  const named = Object.entries(labels).map(([value, label]) => ({ value, label }))
  const every =
    type === "bool"
      ? ["0", "1"]
      : type === "int" && minimum !== null && maximum !== null && maximum - minimum < 64
        ? Array.from({ length: maximum - minimum + 1 }, (_, index) => String(minimum + index))
        : []
  return every.length > 0 && every.every((value) => value in labels) ? named : null
}

export const frameCaps = ["125", "250", "333"] as const

/** The steps of texture filtering the graphics card has, within what the game takes. */
export const filterSteps = ({ minimum, maximum }: ConfigSettingSpec): Array<string> =>
  [1, 2, 4, 8, 16, 32, 64].flatMap((step) =>
    step >= (minimum ?? 1) && step <= (maximum ?? 16) ? [String(step)] : []
  )

/** The picture sizes the game offers in a browser. It builds this list itself, so the engine's list of settings has none. */
export const pictureSizes = [
  "Native",
  "640x480",
  "800x600",
  "1024x768",
  "1280x720",
  "1280x800",
  "1280x960",
  "1280x1024",
  "1366x768",
  "1440x900",
  "1600x900",
  "1680x1050",
  "1920x1080",
  "1920x1200",
  "2560x1080",
  "2560x1440",
  "2560x1600",
  "3440x1440",
  "3840x2160",
] as const

export function pictureSizeName(size: string): string {
  return size === "Native" ? "Same as the page" : size.replace(/^(\d+)x(\d+)$/, "$1 × $2")
}

/** "20.0 cm per full turn", or null while the mouse's DPI is not known. */
export function turnText(
  document: ConfigDocument,
  dpi: number | null,
  sensitivity: ConfigSettingSpec,
  moved: number | null = null
): string | null {
  const shown = moved === null ? document : document.setSetting(sensitivity.setting.name, formatNumber(moved))
  const distance = turnDistance(shown, dpi, sensitivity.defaultText)
  return distance === null ? null : `${distance.toFixed(1)} cm per full turn`
}

// Changes

const effects = ["r_glow", "r_distortion", "r_zFeather"]

export function pictureEffects({ document, metadata }: ConfigProfileRead) {
  const count = effects.filter((name) => document.effectiveSetting(name) !== "0").length
  return {
    on: count > 0,
    mixed: count > 0 && count < effects.length,
    locked: effects.some((name) => isLocked(metadata, name)),
  }
}

// Recheck locks in the editing queue so the group changes in one saved version or not at all.
export const setPictureEffects = (on: boolean): Change => ({
  summary: on ? "Turned on picture effects" : "Turned off picture effects",
  editor: (current) => {
    const state = pictureEffects(current)
    if (state.locked || state.on === on) {
      return null
    }
    const value = on ? "1" : "0"
    let { document } = current
    for (const name of effects) {
      if (document.effectiveSetting(name) !== value) {
        document = document.setSetting(name, value)
      }
    }
    return { document }
  },
})

export const setSetting = (
  { setting: { name, title } }: ConfigSettingSpec,
  value: string,
  summary = `Changed ${title}`
): Change => ({
  summary,
  editor: ({ document }) => {
    if (name !== rawSwitch) {
      return document.effectiveSetting(name) === value ? null : { document: document.setSetting(name, value) }
    }
    return document.effectiveSetting(name) !== null && rawMouseIn(document) === value
      ? null
      : { document: withRawMouse(document, value) }
  },
})

export const resetSetting = (spec: ConfigSettingSpec): Change | null =>
  spec.defaultText === null ? null : setSetting(spec, spec.defaultText, `Reset ${spec.setting.title}`)

export const setLock = ({ setting: { name, title } }: ConfigSettingSpec, locked: boolean): Change => ({
  summary: `${locked ? "Locked" : "Unlocked"} ${title}`,
  editor: ({ metadata }) => {
    if (isLocked(metadata, name) === locked) {
      return null
    }
    const others = metadata.locks.filter((lock) => !sameName(lock, name))
    return { metadata: { ...metadata, locks: locked ? [...others, name] : others } }
  },
})

export function setNote({ setting: { name, title } }: ConfigSettingSpec, text: string): Change {
  const note = text.trim()
  return {
    summary: note === "" ? `Removed the note on ${title}` : `Noted ${title}`,
    editor: ({ metadata }) => {
      const others = [...metadata.notes].filter(([key]) => !sameName(key, name))
      const before = [...metadata.notes].find(([key]) => sameName(key, name))?.[1] ?? ""
      return before === note
        ? null
        : { metadata: { ...metadata, notes: new Map(note === "" ? others : [...others, [name, note]]) } }
    },
  }
}

export const setDpi = (dpi: number | null): Change => ({
  summary: "Set mouse DPI",
  editor: ({ metadata }) => (metadata.dpi === dpi ? null : { metadata: { ...metadata, dpi } }),
})

// This edit replaces the entire file. Check again in the queue, where a refresh
// or a profile switch can have run since the editor last rendered.
export const setText = (document: ConfigDocument, base: ConfigDocument, id: string): Change => ({
  summary: "Edited as text",
  editor: (saved) => {
    if (saved.profile.id !== id || !sameDocument(base, saved.document)) {
      throw new ConfigProfileError("conflict")
    }
    return sameDocument(saved.document, document) ? null : { document }
  },
})

// Rules

export interface RuleView {
  readonly badge: string
  readonly tone: "default" | "positive" | "negative" | "accent"
  readonly evaluation: ConfigRuleEvaluation
  /** Why the setting breaks the rules, with its everyday name. */
  readonly issue: string | null
}

export class RuleBook {
  readonly #rules: ConfigRules
  readonly #catalog: ConfigCatalog
  readonly #dialect: ConfigDialect
  readonly id: string
  readonly title: string

  constructor(rules: ConfigRules, catalog: ConfigCatalog, dialect: ConfigDialect, id: string) {
    this.#rules = rules
    this.#catalog = catalog
    this.#dialect = dialect
    this.id = id
    this.title = rulesetTitle(rules.ruleset(id)?.title ?? id)
  }

  isServerOwned(spec: ConfigSettingSpec): boolean {
    return this.#rules.isServerOwned(spec.setting.name, [this.id])
  }

  /** How a setting stands, or null when the rules do not mention it. */
  view(spec: ConfigSettingSpec, raw: string | null): RuleView | null {
    const name = spec.setting.name
    const mentioned = this.#rules.rulesOf(this.id).filter((rule) => sameName(rule.setting, name))
    if (mentioned.length === 0) {
      return null
    }
    const evaluation = this.#rules.evaluate(name, raw, [this.id], this.#dialect)
    if (evaluation.serverOwned) {
      return { badge: "Set by the server", tone: "default", evaluation, issue: null }
    }
    const constraint = mentioned.find((rule) => rule.constraint.kind !== "ownership")?.constraint
    if (!constraint) {
      return null
    }
    const show = (value: string | number): string =>
      displaySetting(spec, typeof value === "number" ? formatNumber(value) : value)
    const { kind, minimum, maximum, value, forbiddenValues } = constraint
    const badge =
      kind === "range"
        ? typeof minimum !== "number" || typeof maximum !== "number"
          ? null
          : minimum === maximum
            ? `Must be ${show(minimum)}`
            : `${show(minimum)}–${show(maximum)}`
        : kind === "exact"
          ? `Must be ${show(value ?? "")}`
          : kind === "forbiddenValues"
            ? `Not ${(forbiddenValues ?? []).map(show).join(" or ")}`
            : "Not allowed"
    if (badge === null) {
      return null
    }
    const broken = evaluation.status === "violation"
    // A rule that allows whatever the game itself allows is nothing to tell.
    const [low, high] = spec.type === "bool" ? [0, 1] : [spec.minimum, spec.maximum]
    if (
      kind === "range" &&
      !broken &&
      low !== null &&
      high !== null &&
      typeof minimum === "number" &&
      typeof maximum === "number" &&
      minimum <= low &&
      maximum >= high
    ) {
      return null
    }
    return {
      badge,
      evaluation,
      tone: broken
        ? "negative"
        : evaluation.status === "ok"
          ? "positive"
          : evaluation.status === "warning"
            ? "accent"
            : "default",
      issue: broken ? plainReason(evaluation.reason, spec) : null,
    }
  }

  /** The value the checker would write instead, or null when it has none. */
  fix(spec: ConfigSettingSpec, raw: string): string | null {
    if (/["\r\n]/.test(raw)) {
      return null
    }
    const line = encodeConfigText(`seta ${spec.setting.name} "${raw}"`)
    const label =
      checkConfig(line, this.#dialect, this.id, this.#catalog, this.#rules).findings.find(
        (finding) => finding.fix
      )?.fix?.label ?? ""
    return label.startsWith("Set to ") ? label.slice("Set to ".length) : null
  }

  broken(specs: ReadonlyArray<ConfigSettingSpec>, document: ConfigDocument): Array<ConfigSettingSpec> {
    return specs.filter((spec) => {
      const issue = this.view(spec, document.effectiveSetting(spec.setting.name))?.issue
      return issue !== undefined && issue !== null
    })
  }
}

/** "CoD2x / zPAM 4.08" is a list of what the rules build on; the last part is what players call them. */
export const rulesetTitle = (title: string): string => title.split(" / ").at(-1) ?? title

/** Rule texts use console names. A page for everybody says the setting's own title instead. */
export function plainReason(reason: string, { setting: { name, title } }: ConfigSettingSpec): string {
  const inner = /^.[a-z]/.test(title) ? title.charAt(0).toLowerCase() + title.slice(1) : title
  const text = reason.replaceAll(new RegExp(`\\b${name}\\b`, "gi"), () => inner)
  return text.startsWith(inner) ? title + text.slice(inner.length) : text
}

// Comparing with another loadout, or with a player's setup

export interface Comparison {
  readonly id: string
  readonly name: string
  readonly document: ConfigDocument
  /** A setup is not a whole loadout: what it leaves out is no value of theirs. */
  readonly partial?: boolean
}

/** The other loadout's value, or null when both would play the same. */
export function theirs(
  spec: ConfigSettingSpec,
  mine: SettingState,
  { document, partial = false }: Comparison
): string | null {
  const value = document.effectiveSetting(spec.setting.name) ?? (partial ? null : spec.defaultText)
  return value === null || spec.launcherOwned || isSecret(spec) || sameSetting(spec, mine.value, value)
    ? null
    : value
}

/** Why their value cannot be taken, or null when it can. */
export function keptValue(
  spec: ConfigSettingSpec,
  metadata: ConfigMetadata,
  dialect: ConfigDialect,
  rules: RuleBook | null
): string | null {
  if (isLocked(metadata, spec.setting.name)) {
    return "Locked, so it stays yours"
  }
  if (spec.setting.variants[dialect]?.serverControlled) {
    return "The server sets this when you join, so it stays yours"
  }
  return rules?.isServerOwned(spec) ? `Set by the server under ${rules.title}, so it stays yours` : null
}

// Typing a value

/** The text a number field saves, or null when the game would refuse it. */
export function numberText(spec: ConfigSettingSpec, typed: string): string | null {
  const text = typed.trim().replace(",", ".")
  if (!/^[+-]?(\d+(\.\d*)?|\.\d+)$/.test(text)) {
    return null
  }
  const value = Number(text)
  if (spec.type === "int" && !Number.isInteger(value)) {
    return null
  }
  if ((spec.minimum !== null && value < spec.minimum) || (spec.maximum !== null && value > spec.maximum)) {
    return null
  }
  return formatNumber(value, spec.type === "int")
}

const parts = { vec2: 2, vec3: 3, vec4: 4, color: 4 } as const satisfies Readonly<Record<string, number>>

/** The same for a colour or a position, which is a row of numbers. */
export function vectorText({ type }: ConfigSettingSpec, typed: string): string | null {
  const words = typed.trim().split(/[\s,]+/)
  return words.length === lookup(parts, type) &&
    words.every((word) => /^[+-]?(\d+(\.\d*)?|\.\d+)$/.test(word))
    ? words.map((word) => formatNumber(Number(word))).join(" ")
    : null
}

/** Text the game can hold: single bytes, no quote and no line break. */
export const wordText = (typed: string): string | null =>
  /^[^"\r\n\0]*$/.test(typed) && !/[^\0-\u00ff]/.test(typed) ? typed : null
