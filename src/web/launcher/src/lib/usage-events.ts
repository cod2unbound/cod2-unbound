// Everything the browser version can say about how it is used. Each event has a fixed name and fixed fields, and each
// field a set list of values, so nothing a player types, and no server, can be in one. The desktop launchers send the
// same events under the same names; what a page doesn't have isn't here.

import { renderScales } from "./render-scale.ts"

const games = ["CoD2x", "Original 1.3"] as const
const renderers = ["Direct3D 9", "DirectX 7"] as const
const displayModes = ["full screen", "in the tab"] as const
const number = /^\d{1,5}\.\d{1,5}\.\d{1,5}$/
const setup = /^[a-z0-9][a-z0-9-]{0,63}$/

const vocabulary = {
  "app opened": {},
  "screen opened": {
    screen: [
      "Home",
      "Servers",
      "Library",
      "Configs",
      "Servers › Hosting",
      "Configs › Player Setups",
      "Configs › Saved",
      "Configs › Player Setup",
      "Configs › Check a Config",
      "Configs › Loadout settings",
      "Configs › Binds",
      "Configs › Check-up",
      "Configs › History",
      "Settings › General",
      "Settings › Display",
      "Settings › Game Data",
      "Settings › Privacy",
      "Settings › Updates",
      "Settings › Advanced",
      "Settings › About",
    ],
  },
  "setup step reached": {
    step: ["Welcome", "Game data", "CD key", "Make it yours", "Crash reports", "Usage data", "Ready"],
  },
  "setup step skipped": { step: ["CD key", "Make it yours", "Crash reports"] },
  "game started": { game: games, renderer: renderers, display_mode: displayModes },
  "game ended": { how: ["closed normally", "crashed"], minutes: "count" },
  "server list refreshed": { list: ["all", "favorites", "recent"] },
  "server joined": {
    how: ["from the list", "from a favourite", "from a link", "from a typed address"],
    game: games,
  },
  "player setup viewed": { setup_id: setup },
  "player setup tried": { setup_id: setup },
  "player setup imported": { setup_id: setup },
  "loadout made": {},
  "check run": {},
  "setup shared": {},
  "setup withdrawn": {},
  "hosting started": { reach: ["people with the address", "the internet"], game: games },
  "update installed": { from: number, to: number },
  "setting changed": { setting: "setting", value: "value" },
  "error shown": {
    kind: [
      "the game couldn’t start",
      "the game closed unexpectedly",
      "game data could not be used",
      "invalid server address",
      "the server list could not be refreshed",
      "the server could not be joined",
      "a hosted server could not run",
      "the player catalogue could not be loaded",
      "a config could not be imported",
      "a config could not be checked",
      "a loadout could not be saved",
      "a setup could not be shared",
      "sharing could not be stopped",
      "update check failed",
      "settings could not be saved",
      "setup could not be saved",
    ],
  },
  "usage data turned on": { where: ["setup", "sheet", "settings"] },
} as const

/** What the pages of Configs can say. */
export type ConfigsEvent =
  | "player setup viewed"
  | "player setup tried"
  | "player setup imported"
  | "loadout made"
  | "check run"
  | "setup shared"
  | "setup withdrawn"
  | "error shown"
export type CountConfigs = <Name extends ConfigsEvent>(name: Name, fields: UsageFields<Name>) => void

/** The settings by the names of their rows. One without values is only named: its value is the player's own. */
const settingValues = {
  "Game version": games,
  Appearance: ["system", "light", "dark"],
  "Open the game": displayModes,
  Graphics: renderers,
  "Render scale": renderScales,
  "Refresh the server list when Servers opens": "switch",
  "Tell me when a newer version is ready": "switch",
  "Send crash reports to CoD2 Unbound": "switch",
  "Match summaries": "switch",
  "Extra launch options": null,
  "CoD2x menus and icons": null,
  "CD key": null,
} as const satisfies Readonly<Record<string, ReadonlyArray<string | number> | "switch" | null>>

type Vocabulary = typeof vocabulary
export type UsageName = keyof Vocabulary
export type UsageSetting = keyof typeof settingValues
export type UsageValue = string | number | boolean
type ValueOf<Rule> =
  Rule extends ReadonlyArray<infer Choice>
    ? Choice
    : Rule extends RegExp
      ? string
      : Rule extends "count"
        ? number
        : Rule extends "setting"
          ? UsageSetting
          : UsageValue
/** A server's game version and a setting's value can be unknown. */
type Optional = "value" | (string & {})
export type UsageFields<Name extends UsageName> = Name extends "server joined" | "setting changed"
  ? { readonly [Field in keyof Vocabulary[Name]]?: ValueOf<Vocabulary[Name][Field]> }
  : { readonly [Field in keyof Vocabulary[Name]]: ValueOf<Vocabulary[Name][Field]> }
export type ErrorShown = UsageFields<"error shown">["kind"]
export type JoinSource = NonNullable<UsageFields<"server joined">["how"]>
export type ScreenName = UsageFields<"screen opened">["screen"]

const has = (list: ReadonlyArray<string | number>, value: unknown): boolean =>
  (typeof value === "string" || typeof value === "number") && list.includes(value)

function fits(rule: unknown, value: unknown, fields: Readonly<Record<string, unknown>>): boolean {
  if (Array.isArray(rule)) {
    return has(rule, value)
  }
  if (rule instanceof RegExp) {
    return typeof value === "string" && rule.test(value)
  }
  if (rule === "count") {
    return typeof value === "number" && Number.isSafeInteger(value) && value >= 0
  }
  const settings: Readonly<Record<string, ReadonlyArray<string | number> | "switch" | null>> = settingValues
  if (rule === "setting") {
    return typeof value === "string" && Object.hasOwn(settings, value)
  }
  const choices =
    typeof fields.setting === "string" && Object.hasOwn(settings, fields.setting)
      ? settings[fields.setting]
      : null
  return choices === "switch" ? typeof value === "boolean" : Array.isArray(choices) && has(choices, value)
}

const needed: Readonly<Partial<Record<UsageName, ReadonlyArray<string>>>> = {
  "server joined": ["how"],
  "setting changed": ["setting"],
}

/** Whether this is one of the events above with nothing in it but what is listed. Asked again before anything is sent. */
export function isUsageEvent(name: unknown, fields: unknown): boolean {
  if (
    typeof name !== "string" ||
    !Object.hasOwn(vocabulary, name) ||
    typeof fields !== "object" ||
    fields === null
  ) {
    return false
  }
  const rules: Readonly<Record<string, unknown>> = vocabulary[name as UsageName]
  const given = Object.entries(fields)
  return (
    (needed[name as UsageName] ?? Object.keys(rules)).every((field) => Object.hasOwn(fields, field)) &&
    given.every(([field, value]) => Object.hasOwn(rules, field) && fits(rules[field], value, { ...fields }))
  )
}

/** What goes with each event: this version, the browser, the system, the display and the language. */
export interface UsageFacts {
  readonly app: string
  readonly browser: string
  readonly system: string
  readonly display_width: number
  readonly display_height: number
  readonly language: string
}

const size = (value: number): number =>
  Number.isFinite(value) ? Math.min(32_768, Math.max(0, Math.round(value))) : 0
/** "0.6.0+12.g9b86c940", a build between releases, counts as the release it follows. */
export const usageVersion = (version: string): string =>
  /^v?(\d{1,5}\.\d{1,5}\.\d{1,5})(?:\+.*)?$/.exec(version)?.[1] ?? "unknown"

/** The facts as they may be sent: whatever doesn't look as it should is "unknown". */
export const usageFacts = (facts: Partial<Record<keyof UsageFacts, unknown>>): UsageFacts => ({
  app: usageVersion(String(facts.app)),
  browser:
    /^(?:Edge|Opera|Firefox|Brave|Chrome|Safari) \d{1,4}(?:\.\d{1,4})?$/.exec(String(facts.browser))?.[0] ??
    "unknown",
  system: /^(?:Windows|macOS|ChromeOS|Linux)$/.exec(String(facts.system))?.[0] ?? "unknown",
  display_width: size(Number(facts.display_width)),
  display_height: size(Number(facts.display_height)),
  language: /^[a-z]{2,3}$/.exec(String(facts.language))?.[0] ?? "unknown",
})

export interface UsageOccurrence {
  readonly id: string
  readonly minute: number
  readonly name: UsageName
  readonly fields: Readonly<Record<string, UsageValue>>
  readonly facts: UsageFacts
}

/** One event as the service gets it. */
export const usageCapture = ({ id, minute, name, fields, facts }: UsageOccurrence, visitor: string) => ({
  event: name,
  distinct_id: visitor,
  uuid: id,
  timestamp: new Date(minute * 60_000).toISOString().replace(".000Z", "Z"),
  properties: {
    ...usageFacts(facts),
    ...fields,
    $process_person_profile: false,
    $lib: "cod2unbound-browser",
  },
})
