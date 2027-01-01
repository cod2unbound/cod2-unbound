import { isObject, member, parseJson } from "./json.ts"
import type { JsonValue } from "./json.ts"

// The desktop launchers' settings file and the small rules around it: mouse distance,
// display sizes and which edition can join a server.

export type GameEdition = "cod2x" | "original"

export interface GameSettings {
  readonly resolution: string
  readonly fullscreen: string
  readonly fps: number
  readonly vsync: boolean
  readonly rawMouse: boolean
  readonly sensitivity: number
  readonly dpi: number
  readonly volume: number
  readonly anisotropy: number
  readonly advanced: string
  readonly matchSummariesEnabled: boolean
  readonly engine: GameEdition
  readonly renderer: "metal" | "openGL"
  readonly renderScale: number
  readonly sendCrashReports: boolean
  readonly sendCoD2xReports: boolean
  readonly usageConsent: "yes" | "no" | "notAsked"
  readonly crashReportsAsked: boolean
  readonly hideWhilePlaying: boolean
  readonly appearance: "system" | "light" | "dark"
  readonly refreshServersOnOpen: boolean
  readonly checkUpdatesAutomatically: boolean
  readonly dismissedWarnings: ReadonlyArray<string>
  readonly introFilmsPlayed: boolean
}

export const defaultGameSettings: GameSettings = {
  resolution: "1920x1080",
  fullscreen: "borderless",
  fps: 250,
  vsync: false,
  rawMouse: true,
  sensitivity: 5,
  dpi: 800,
  volume: 0.8,
  anisotropy: 8,
  advanced: "",
  matchSummariesEnabled: true,
  engine: "cod2x",
  renderer: "metal",
  renderScale: 100,
  sendCrashReports: false,
  sendCoD2xReports: false,
  usageConsent: "notAsked",
  crashReportsAsked: false,
  hideWhilePlaying: true,
  appearance: "system",
  refreshServersOnOpen: false,
  checkUpdatesAutomatically: true,
  dismissedWarnings: [],
  introFilmsPlayed: false,
}

const isText = (value: JsonValue): value is string => typeof value === "string"
const isFlag = (value: JsonValue): value is boolean => typeof value === "boolean"
const isNumber = (value: JsonValue): value is number => typeof value === "number" && Number.isFinite(value)
const isInteger = (value: JsonValue): value is number => Number.isInteger(value)
const isOneOf =
  <Value extends string | number>(...values: ReadonlyArray<Value>) =>
  (value: JsonValue): value is Value =>
    values.some((known) => known === value)
const isTextList = (value: JsonValue): value is ReadonlyArray<string> =>
  Array.isArray(value) && value.every(isText)

/** Reads a launcher settings file. Throws when it is damaged. A value from a newer version keeps the default. */
export function decodeGameSettings(input: Uint8Array | string): GameSettings {
  const root = parseJson(input)
  if (!isObject(root)) {
    throw Error("Expected an object for launcher settings.")
  }
  const read = <Value>(
    key: string,
    fallback: Value,
    valid: (value: JsonValue) => value is JsonValue & Value,
    strict: boolean
  ): Value => {
    const value = member(root, key)
    if (value === undefined || value === null) {
      return fallback
    }
    if (valid(value)) {
      return value
    }
    if (strict) {
      throw Error(`Invalid launcher setting ${key}.`)
    }
    return fallback
  }
  const flag = (key: string, fallback: boolean, strict = false) => read(key, fallback, isFlag, strict)
  const defaults = defaultGameSettings
  return {
    resolution: read("resolution", defaults.resolution, isText, true),
    fullscreen: read("fullscreen", defaults.fullscreen, isText, true),
    fps: read("fps", defaults.fps, isInteger, true),
    vsync: flag("vsync", defaults.vsync, true),
    rawMouse: flag("rawMouse", defaults.rawMouse, true),
    sensitivity: read("sensitivity", defaults.sensitivity, isNumber, true),
    dpi: read("dpi", defaults.dpi, isNumber, true),
    volume: read("volume", defaults.volume, isNumber, true),
    anisotropy: read("anisotropy", defaults.anisotropy, isInteger, true),
    advanced: read("advanced", defaults.advanced, isText, true),
    matchSummariesEnabled: flag("matchSummariesEnabled", defaults.matchSummariesEnabled, true),
    engine: read("engine", defaults.engine, isOneOf("cod2x", "original"), false),
    renderer: read("renderer", defaults.renderer, isOneOf("metal", "openGL"), false),
    renderScale: read("renderScale", defaults.renderScale, isOneOf(100, 85, 75, 67, 50), false),
    sendCrashReports: flag("sendCrashReports", defaults.sendCrashReports),
    sendCoD2xReports: flag("sendCoD2xReports", defaults.sendCoD2xReports),
    usageConsent: read("usageConsent", defaults.usageConsent, isOneOf("yes", "no", "notAsked"), false),
    crashReportsAsked: flag("crashReportsAsked", defaults.crashReportsAsked),
    hideWhilePlaying: flag("hideWhilePlaying", defaults.hideWhilePlaying),
    appearance: read("appearance", defaults.appearance, isOneOf("system", "light", "dark"), false),
    refreshServersOnOpen: flag("refreshServersOnOpen", defaults.refreshServersOnOpen),
    checkUpdatesAutomatically: flag("checkUpdatesAutomatically", defaults.checkUpdatesAutomatically),
    dismissedWarnings: [...new Set(read("dismissedWarnings", defaults.dismissedWarnings, isTextList, false))],
    // A file without the key was saved by a launcher that always skipped the films: an existing player.
    introFilmsPlayed: flag("introFilmsPlayed", true),
  }
}

/** Reset keeps what the player has already seen or answered. */
export const resetGameSettings = (settings: GameSettings): GameSettings => ({
  ...defaultGameSettings,
  introFilmsPlayed: settings.introFilmsPlayed,
  crashReportsAsked: settings.crashReportsAsked,
  usageConsent: settings.usageConsent,
})

/** How far the mouse moves for a full turn, or null when a value makes no sense. */
export const centimetresPer360 = (dpi: number, sensitivity: number, yaw = 0.022): number | null =>
  [dpi, sensitivity, yaw].every((value) => Number.isFinite(value) && value > 0)
    ? (360 / (yaw * sensitivity) / dpi) * 2.54
    : null

export interface DisplaySize {
  readonly width: number
  readonly height: number
}

const standardSizes: ReadonlyArray<DisplaySize> = [
  [640, 480],
  [800, 600],
  [1024, 768],
  [1280, 720],
  [1920, 1080],
  [2560, 1440],
  [3008, 1692],
  [3840, 2160],
  [5120, 2880],
  [6016, 3384],
].map(([width, height]) => ({ width: width, height: height }))

const fits = (size: DisplaySize, within: DisplaySize): boolean =>
  size.width <= within.width && size.height <= within.height

export const displaySizeText = ({ width, height }: DisplaySize): string => `${width}x${height}`

export function parseDisplaySize(text: string): DisplaySize | null {
  const match = /^([1-9]\d{2,4})x([1-9]\d{2,4})$/.exec(text)
  if (!match) {
    return null
  }
  const width = Number(match[1])
  const height = Number(match[2])
  return width >= 640 && width <= 32_768 && height >= 480 && height <= 32_768 ? { width, height } : null
}

export function offeredDisplaySizes(
  native: DisplaySize,
  modes: ReadonlyArray<DisplaySize>
): Array<DisplaySize> {
  const sizes = [...standardSizes, ...modes, native].filter(
    (size) => size.width >= 640 && size.height >= 480 && fits(size, native)
  )
  return [...new Map(sizes.map((size) => [displaySizeText(size), size])).values()].sort(
    (left, right) => left.width - right.width || left.height - right.height
  )
}

/** The largest offered size within the saved one. */
export function fittingDisplaySize(saved: string, sizes: ReadonlyArray<DisplaySize>): DisplaySize {
  const fallback = sizes[0] ?? standardSizes[0]
  const requested = parseDisplaySize(saved)
  return requested ? (sizes.findLast((size) => fits(size, requested)) ?? fallback) : fallback
}

export const initialDisplaySize = (native: DisplaySize): DisplaySize =>
  fits(native, { width: 3840, height: 2160 })
    ? native
    : { width: Math.floor(native.width / 2), height: Math.floor(native.height / 2) }

export type JoinCheck = "go" | "needsCoD2x" | "lookUp"

/** Whether an edition can join. `serverIsCod2x` is null for a server that is not in the list. */
export function checkJoin(edition: GameEdition, serverIsCod2x: boolean | null, lookedUp: boolean): JoinCheck {
  if (edition === "cod2x") {
    return "go"
  }
  if (serverIsCod2x !== null) {
    return serverIsCod2x ? "needsCoD2x" : "go"
  }
  return lookedUp ? "go" : "lookUp"
}

/** Settings that belong to the computer or the launcher, never to a loadout. */
export const machineSettings: ReadonlySet<string> = new Set([
  "r_fullscreen",
  "r_borderless",
  "r_renderer",
  "r_renderscale",
  "r_metalfx",
  "r_hdr",
  "com_introplayed",
  "logfile",
  "developer",
  "fs_basepath",
  "fs_homepath",
  "fs_game",
  "fs_cdpath",
  "fs_copyfiles",
  "fs_restrict",
  "loc_language",
  "dedicated",
  "com_hunkmegs",
  "net_port",
  "cl_matchsummaries",
])
