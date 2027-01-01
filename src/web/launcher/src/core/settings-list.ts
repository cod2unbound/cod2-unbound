import type { ConfigCatalog } from "./config-catalog.ts"
import { settingSpec, sameSetting } from "./config-values.ts"
import type { ConfigSettingSpec } from "./config-values.ts"
import type { ConfigDialect, ConfigDocument } from "./config-document.ts"
import { isLocked } from "./profile.ts"
import type { ConfigMetadata } from "./profile.ts"

// Which settings the Configs pages list, and in which order.

export type ConfigExpertFilter = "group" | "changed" | "locked"

/** What players change most comes first. */
const importance: ReadonlyArray<string> = [
  "com_maxfps",
  "cg_drawfps",
  "sensitivity",
  "in_rawmouse",
  "cl_mouseaccel",
  "m_filter",
  "m_pitch",
  "rate",
  "snaps",
  "cl_maxpackets",
  "cg_drawlagometer",
  "r_gamma",
  "r_picmip",
  "cg_drawcrosshair",
  "cg_drawcrosshairnames",
  "cg_chatheight",
  "snd_volume",
  "r_anisotropy",
  "cg_brass",
  "cg_marks",
  "name",
  "cl_allowdownload",
]

function rank({ setting: { name, guided } }: ConfigSettingSpec): number {
  const index = importance.indexOf(name.toLowerCase())
  return !guided ? importance.length + 1 : index < 0 ? importance.length : index
}

const byRank = (specs: ReadonlyArray<ConfigSettingSpec>): Array<ConfigSettingSpec> =>
  [...specs].sort((left, right) => rank(left) - rank(right))
const includes = (text: string, search: string): boolean => text.toLocaleLowerCase().includes(search)

/** Whether a loadout sets something else than the game would. */
export function isChanged(spec: ConfigSettingSpec, document: ConfigDocument): boolean {
  const value = document.effectiveSetting(spec.setting.name)
  return value !== null && (spec.defaultText === null || !sameSetting(spec, value, spec.defaultText))
}

export class ConfigSettingsList {
  readonly specs: ReadonlyArray<ConfigSettingSpec>
  readonly #catalog: ConfigCatalog

  constructor(catalog: ConfigCatalog, dialect: ConfigDialect) {
    const order = new Intl.Collator(undefined, { numeric: true, sensitivity: "accent" })
    this.#catalog = catalog
    this.specs = catalog.data.settings
      .flatMap((setting) => settingSpec(setting, dialect) ?? [])
      .sort((left, right) => order.compare(left.setting.title, right.setting.title))
  }

  guided(group: string): Array<ConfigSettingSpec> {
    return byRank(
      this.specs.filter(
        ({ setting, launcherOwned }) => setting.group === group && setting.guided && !launcherOwned
      )
    )
  }

  /** Every setting that fits, by group. A search looks through all of them, whatever the filter. */
  expert(
    group: string,
    filter: ConfigExpertFilter,
    query: string,
    document: ConfigDocument,
    metadata: ConfigMetadata
  ): Array<{ readonly group: string; readonly specs: ReadonlyArray<ConfigSettingSpec> }> {
    const search = query.trim().toLocaleLowerCase()
    const fits = (spec: ConfigSettingSpec): boolean => {
      const { setting } = spec
      if (search !== "") {
        return [setting.title, setting.summary, setting.name].some((text) => includes(text, search))
      }
      if (filter === "changed") {
        return !spec.launcherOwned && isChanged(spec, document)
      }
      return filter === "locked" ? isLocked(metadata, setting.name) : setting.group === group
    }
    const chosen = this.specs.filter(fits)
    return this.#catalog.data.groups
      .map(({ id }) => ({ group: id, specs: byRank(chosen.filter(({ setting }) => setting.group === id)) }))
      .filter(({ specs }) => specs.length > 0)
  }

  /** For the search field: names first, then descriptions. */
  search(query: string): Array<ConfigSettingSpec> {
    const search = query.trim().toLocaleLowerCase()
    if (search === "") {
      return this.specs.filter(({ setting }) => setting.guided).slice(0, 8)
    }
    const named = this.specs.filter(
      ({ setting }) => includes(setting.title, search) || includes(setting.name, search)
    )
    return [
      ...named,
      ...this.specs.filter((spec) => !named.includes(spec) && includes(spec.setting.summary, search)),
    ].slice(0, 30)
  }
}
