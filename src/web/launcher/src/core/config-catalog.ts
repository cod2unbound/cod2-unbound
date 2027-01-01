import type { ConfigDialect } from "./config-document.ts"
import type { JsonValue } from "./json.ts"
import { sameJson } from "./json.ts"

// What the engine registers: every setting and command with its place in the engine source,
// as the desktop launchers ship it in ConfigCatalog.json. Load the file only for Configs.
// A fact the generator could not state is null there, or left out.

export interface ConfigCatalogFact {
  readonly status: "literal" | "dynamic" | "ambiguous"
  readonly value?: JsonValue
  readonly expression?: string | null
}

export interface ConfigSettingSite {
  readonly name: string
  readonly path: string
  readonly line: number
  readonly mechanism: string
  readonly type: string
  readonly default: ConfigCatalogFact
  readonly minimum?: ConfigCatalogFact | null
  readonly maximum?: ConfigCatalogFact | null
  readonly enumValues?: ConfigCatalogFact | null
  readonly flags?: number | null
  readonly flagCandidates?: ReadonlyArray<number> | null
  readonly flagsExpression?: string | null
}

export interface ConfigSettingVariant {
  readonly sites: ReadonlyArray<ConfigSettingSite>
  readonly flags: number
  readonly flagNames: ReadonlyArray<string>
  readonly flagsDynamic: boolean
  readonly serverControlled: boolean
  /** The generator's hint. Ask `isEditable`, which also looks at the protection flags. */
  readonly editable: boolean
}

export interface ConfigCatalogControl {
  readonly kind: "segmented" | "slider" | "menu" | "colour" | "text" | "number" | "vector" | "switch"
  readonly step?: number | null
  readonly unit?: string | null
  readonly labels?: Readonly<Record<string, string>> | null
  readonly practicalRange?: { readonly min: number; readonly max: number } | null
}

interface CatalogEntry<Variant> {
  readonly name: string
  readonly title: string
  readonly summary: string
  readonly details: string
  readonly group: string
  readonly availability: "registered" | "dispatchOnly" | "referenceOnly" | "scriptOrMod" | "unavailable"
  readonly variants: Readonly<Partial<Record<ConfigDialect, Variant>>>
  readonly origins: ReadonlyArray<string>
  readonly cod2x: "unchanged" | "changed" | "added"
  readonly sources: ReadonlyArray<string>
  readonly effectSources?: ReadonlyArray<string> | null
}

export interface ConfigCatalogSetting extends CatalogEntry<ConfigSettingVariant> {
  readonly control: ConfigCatalogControl
  readonly guided: boolean
  readonly menuExposed?: boolean | null
  readonly runtimeNotes?: ReadonlyArray<string> | null
}

export interface ConfigCommandVariant {
  readonly sites: ReadonlyArray<{
    readonly name: string
    readonly path: string
    readonly line: number
    readonly mechanism: string
  }>
}

export interface ConfigCatalogCommand extends CatalogEntry<ConfigCommandVariant> {
  readonly bindable: boolean
  readonly menuLabel?: string | null
}

export interface ConfigCatalogData {
  readonly schemaVersion: number
  readonly sourceRevision: string
  readonly groups: ReadonlyArray<{ readonly id: string; readonly title: string }>
  readonly settings: ReadonlyArray<ConfigCatalogSetting>
  readonly commands: ReadonlyArray<ConfigCatalogCommand>
}

const groupIds = ["aim", "net", "vis", "hud", "audio", "gfx", "frame", "other"]
const protectedFlags = 0xd0
const ambiguous: ConfigCatalogFact = { status: "ambiguous" }

/** The fact all places in the engine agree on. Null when none of them states one. */
function consensus(facts: ReadonlyArray<ConfigCatalogFact | null | undefined>): ConfigCatalogFact | null {
  if (facts.length === 0) {
    return ambiguous
  }
  const [first, ...rest] = facts
  const agree = rest.every(
    (next) =>
      next?.status === first?.status &&
      (next?.expression ?? null) === (first?.expression ?? null) &&
      sameJson(next?.value ?? null, first?.value ?? null)
  )
  return agree ? (first ?? null) : ambiguous
}

export const settingType = ({ sites }: ConfigSettingVariant): string | null =>
  sites.length > 0 && sites.every((site) => site.type === sites[0].type) ? sites[0].type : null
export const settingDefault = ({ sites }: ConfigSettingVariant): ConfigCatalogFact | null =>
  consensus(sites.map((site) => site.default))
export const settingMinimum = ({ sites }: ConfigSettingVariant): ConfigCatalogFact | null =>
  consensus(sites.map((site) => site.minimum))
export const settingMaximum = ({ sites }: ConfigSettingVariant): ConfigCatalogFact | null =>
  consensus(sites.map((site) => site.maximum))
export const settingEnumValues = ({ sites }: ConfigSettingVariant): ConfigCatalogFact | null =>
  consensus(sites.map((site) => site.enumValues))

/** Whether the engine source says which protection the setting has. */
export const protectionKnown = (site: ConfigSettingSite): boolean =>
  typeof site.flags === "number" || (site.flagCandidates?.length ?? 0) > 0
/** Every flag the setting may carry. */
export const conservativeFlags = (site: ConfigSettingSite): number =>
  (site.flagCandidates ?? []).reduce((flags, candidate) => flags | candidate, site.flags ?? 0)

export function isEditable(setting: ConfigCatalogSetting, dialect: ConfigDialect): boolean {
  const variant = setting.variants[dialect]
  return (
    setting.availability === "registered" &&
    variant !== undefined &&
    variant.editable &&
    settingType(variant) !== null &&
    (variant.flags & protectedFlags) === 0 &&
    variant.sites.every((site) => protectionKnown(site) && (conservativeFlags(site) & protectedFlags) === 0)
  )
}

function index<Entry extends { readonly name: string }>(
  entries: ReadonlyArray<Entry>
): ReadonlyMap<string, Entry> {
  const result = new Map(entries.map((entry) => [entry.name.toLowerCase(), entry]))
  if (result.size !== entries.length) {
    throw Error("The config catalogue has the same entry twice.")
  }
  return result
}

export class ConfigCatalog {
  readonly data: ConfigCatalogData
  readonly #settings: ReadonlyMap<string, ConfigCatalogSetting>
  readonly #commands: ReadonlyMap<string, ConfigCatalogCommand>

  // The file is part of the launcher. The desktop tests read every entry of it, so the page
  // only makes sure that it has the right file.
  constructor(data: ConfigCatalogData) {
    if (data.schemaVersion !== 1) {
      throw Error(`Unsupported config catalogue schema ${data.schemaVersion}.`)
    }
    if (
      data.groups.length !== groupIds.length ||
      !groupIds.every((id) => data.groups.some((group) => group.id === id))
    ) {
      throw Error("Invalid config catalogue groups.")
    }
    this.data = data
    this.#settings = index(data.settings)
    this.#commands = index(data.commands)
  }

  setting(name: string): ConfigCatalogSetting | null {
    return this.#settings.get(name.toLowerCase()) ?? null
  }

  command(name: string): ConfigCatalogCommand | null {
    return this.#commands.get(name.toLowerCase()) ?? null
  }

  settingsIn(group: string): Array<ConfigCatalogSetting> {
    return this.data.settings.filter((setting) => setting.group === group)
  }

  commandsIn(group: string): Array<ConfigCatalogCommand> {
    return this.data.commands.filter((command) => command.group === group)
  }

  guidedSettings(group: string, dialect: ConfigDialect): Array<ConfigCatalogSetting> {
    return this.settingsIn(group).filter((setting) => setting.guided && isEditable(setting, dialect))
  }
}
