import {
  isEditable,
  settingDefault,
  settingEnumValues,
  settingMaximum,
  settingMinimum,
  settingType,
} from "./config-catalog.ts"
import type { ConfigCatalogFact, ConfigCatalogSetting, ConfigSettingVariant } from "./config-catalog.ts"
import { ruleNumber } from "./config-rules.ts"
import type { ConfigDialect, ConfigDocument } from "./config-document.ts"
import { centimetresPer360, machineSettings } from "./game-settings.ts"
import type { JsonValue } from "./json.ts"

// What a setting may hold and how its value reads on screen.

export interface ConfigSettingSpec {
  readonly setting: ConfigCatalogSetting
  readonly type: string
  readonly minimum: number | null
  readonly maximum: number | null
  readonly choices: ReadonlyArray<string>
  readonly defaultText: string | null
  readonly step: number
  /** Set by the launcher at each start, so a loadout cannot change it. */
  readonly launcherOwned: boolean
}

export const literalNumber = (fact: ConfigCatalogFact | null): number | null =>
  fact?.status === "literal" && typeof fact.value === "number" ? fact.value : null

export function settingSpec(setting: ConfigCatalogSetting, dialect: ConfigDialect): ConfigSettingSpec | null {
  const variant = setting.variants[dialect]
  const type = variant && settingType(variant)
  if (!variant || !type || !isEditable(setting, dialect)) {
    return null
  }
  const values = settingEnumValues(variant)
  const choices =
    values?.status === "literal" && Array.isArray(values.value)
      ? values.value.filter((value: JsonValue): value is string => typeof value === "string")
      : []
  const standard = settingDefault(variant)
  const { step } = setting.control
  return {
    setting,
    type,
    choices,
    minimum: literalNumber(settingMinimum(variant)),
    maximum: literalNumber(settingMaximum(variant)),
    defaultText: standard?.status === "literal" ? defaultText(standard.value, type, choices) : null,
    step: step && step > 0 ? step : type === "int" ? 1 : 0,
    launcherOwned: machineSettings.has(setting.name.toLowerCase()),
  }
}

/** The span a slider covers, or null when the setting needs a field instead. */
export function sliderRange({
  setting,
  minimum,
  maximum,
  step,
}: ConfigSettingSpec): { min: number; max: number } | null {
  const range = setting.control.practicalRange
  if (range) {
    const min = Math.max(range.min, minimum ?? range.min)
    const max = Math.min(range.max, maximum ?? range.max)
    if (min < max) {
      return { min, max }
    }
  }
  if (minimum === null || maximum === null || maximum <= minimum) {
    return null
  }
  return step <= 0 || (maximum - minimum) / step <= 200 ? { min: minimum, max: maximum } : null
}

/** The number at the start of a text, as the game's atof reads it. */
export function leadingNumber(text: string): number | null {
  const match = /^[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?/.exec(text.trim())
  const value = match ? Number(match[0]) : Number.NaN
  return Number.isFinite(value) ? value : null
}

/** The whole number at the start of a text, 0 without one, null when the game's 32 bits cannot hold it. */
export function leadingInteger(text: string): number | null {
  const match = /^[ \t\r\n\v\f]*([+-]?)(\d*)/.exec(text)
  const value = Number(match?.[2] || 0) * (match?.[1] === "-" ? -1 : 1)
  return value >= -(2 ** 31) && value < 2 ** 31 ? value + 0 : null
}

export function typedNumber(text: string, type: string): number | null {
  if (type === "bool" || type === "int") {
    return leadingInteger(text)
  }
  const value = leadingNumber(text)
  if (type !== "float" || value === null) {
    return value
  }
  const single = Math.fround(value)
  return Number.isFinite(single) ? single : null
}

/** Whether a suggested value is a plain number the game takes for this setting. */
export function acceptsNumber(
  value: string,
  variant: ConfigSettingVariant,
  { strictSwitch = false } = {}
): boolean {
  const number = ruleNumber(value)
  const type = settingType(variant)
  if (number === null) {
    return false
  }
  if (type === "bool") {
    if (number !== 0 && number !== 1) {
      return false
    }
    if (!strictSwitch) {
      return true
    }
  } else if (type !== "float" && !(type === "int" && Number.isInteger(number))) {
    return false
  }
  const minimum = literalNumber(settingMinimum(variant))
  const maximum = literalNumber(settingMaximum(variant))
  return minimum !== null && maximum !== null && number >= minimum && number <= maximum
}

/** Centimetres of mouse movement for a full turn, or null without a mouse DPI or a sensitivity. */
export function turnDistance(
  document: ConfigDocument,
  dpi: number | null,
  defaultSensitivity: string | null
): number | null {
  const sensitivity = leadingNumber(document.effectiveSetting("sensitivity") ?? defaultSensitivity ?? "")
  const yaw = document.effectiveSetting("m_yaw")
  if (dpi === null || sensitivity === null) {
    return null
  }
  return yaw === null
    ? centimetresPer360(dpi, sensitivity)
    : centimetresPer360(dpi, sensitivity, Math.abs(leadingNumber(yaw) ?? 0))
}

const isVector = (type: string): boolean =>
  type === "vec2" || type === "vec3" || type === "vec4" || type === "color"
const vector = (text: string): Array<number> => text.split(" ").flatMap((word) => leadingNumber(word) ?? [])

function choiceIndex(text: string, choices: ReadonlyArray<string>): number | null {
  const named = choices.findIndex((choice) => choice.toLowerCase() === text.toLowerCase())
  if (named >= 0) {
    return named
  }
  const number = /^\s*\+?\d+\s*$/.test(text) ? Number(text) : -1
  return number >= 0 && number < choices.length ? number : null
}

/** Whether the game would hold the same value for both texts. */
export function sameSetting({ type, choices }: ConfigSettingSpec, left: string, right: string): boolean {
  if (isVector(type)) {
    const a = vector(left)
    const b = vector(right)
    return a.length === b.length && a.every((value, index) => value === b[index])
  }
  if (type === "bool") {
    const a = leadingInteger(left)
    const b = leadingInteger(right)
    return a !== null && b !== null ? (a !== 0) === (b !== 0) : left === right
  }
  const read =
    type === "enum"
      ? (text: string) => choiceIndex(text, choices)
      : type === "int" || type === "float"
        ? (text: string) => typedNumber(text, type)
        : null
  const value = read?.(left) ?? null
  return value === null || !read ? left === right : value === read(right)
}

/** A number as text: at most six decimals, no exponent. */
export function formatNumber(value: number, integer = false): string {
  if (!Number.isFinite(value)) {
    return "0"
  }
  const text = integer
    ? (Math.sign(value) * Math.round(Math.abs(value))).toFixed(0)
    : value.toFixed(6).replace(/\.?0+$/, "")
  return text === "-0" ? "0" : text
}

const trim = (text: string): string => (text.includes(".") ? text.replace(/\.?0+$/, "") : text)

/** A number with six digits, as the game's %g writes it. */
export function formatDigits(value: number, digits = 6): string {
  if (value === 0) {
    return "0"
  }
  const [mantissa = "", exponent = "0"] = value.toExponential(digits - 1).split("e")
  const power = Number(exponent)

  if (power >= -4 && power < digits) {
    return trim(value.toFixed(digits - 1 - power))
  }
  return `${trim(mantissa)}e${power < 0 ? "-" : "+"}${String(Math.abs(power)).padStart(2, "0")}`
}

export function clampedSetting(value: number, { type, minimum, maximum }: ConfigSettingSpec): string {
  return formatNumber(
    Math.min(Math.max(value, minimum ?? value), maximum ?? Number.POSITIVE_INFINITY),
    type === "int"
  )
}

export function displaySetting(spec: ConfigSettingSpec, value: string | null): string {
  if (value === null) {
    return "Not set"
  }
  const { setting, type, choices } = spec
  const { labels, unit } = setting.control
  const number = type === "int" || type === "float" ? typedNumber(value, type) : null
  const label = Object.keys(labels ?? {})
    .sort(
      (left, right) => (leadingNumber(left) ?? 0) - (leadingNumber(right) ?? 0) || (left < right ? -1 : 1)
    )
    .find((key) => sameSetting(spec, key, value))
  if (labels && label !== undefined) {
    const title = labels[label]
    return number !== null && unit ? `${title} (${formatNumber(number, type === "int")} ${unit})` : title
  }
  if (type === "bool") {
    const flag = leadingInteger(value)
    return flag === null ? value : flag !== 0 ? "On" : "Off"
  }
  if (type === "enum") {
    return choices[choiceIndex(value, choices) ?? -1] ?? value
  }
  if (type === "string") {
    if (setting.name.toLowerCase().includes("password")) {
      return value === "" ? "None" : "Hidden"
    }
    return value === "" ? "Empty" : value
  }
  if (isVector(type)) {
    return vector(value)
      .map((item) => formatNumber(item))
      .join(" ")
  }
  if (number === null) {
    return value
  }
  if (setting.name.toLowerCase() === "snd_volume") {
    return `${formatNumber(number * 100, true)}%`
  }
  const text = formatNumber(number, type === "int")
  return unit ? `${text} ${unit}` : text
}

/** The m_pitch value for normal or inverted aim that keeps the player's own speed. */
export function mousePitch(value: string | null, inverted: boolean): string {
  const text = value?.trim() ?? ""
  const number = typedNumber(text, "float")
  if (number === 0) {
    return "0"
  }
  const magnitude = (number === null ? null : /^[+-]?([\d.]+(?:[eE][+-]?\d+)?)/.exec(text)?.[1]) ?? "0.022"
  return inverted ? `-${magnitude}` : magnitude
}

function defaultText(
  value: JsonValue | undefined,
  type: string,
  choices: ReadonlyArray<string>
): string | null {
  if (typeof value === "boolean") {
    return type === "bool" ? (value ? "1" : "0") : null
  }
  if (typeof value === "number") {
    return (type === "enum" ? choices[value] : undefined) ?? formatNumber(value, type === "int")
  }
  if (typeof value === "string") {
    return value
  }
  const numbers = Array.isArray(value)
    ? value.filter((item: JsonValue): item is number => typeof item === "number")
    : []
  return Array.isArray(value) && numbers.length === value.length
    ? numbers.map((item) => formatNumber(item)).join(" ")
    : null
}
