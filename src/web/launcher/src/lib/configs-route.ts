import { isDirectoryId } from "../core/directory-index.ts"
import { isProfileId } from "../core/profile.ts"
import type { ConfigSetupFilter } from "../core/setup-lists.ts"
import { configsHash } from "./configs-door.ts"

// Where in Configs the page is, as the part of the address after "#configs", so Back works and a reload stays.

export const configsTabs = ["settings", "binds", "history"] as const
export type ConfigsTab = (typeof configsTabs)[number]

const filters: readonly ConfigSetupFilter[] = ["featured", "classic", "cod2x", "modern", "all"]

export type ConfigsRoute =
  | { readonly place: "loadout"; readonly id: string | null; readonly tab: ConfigsTab }
  /** Player Setups: its front page, or one group of it. */
  | { readonly place: "setups"; readonly filter: ConfigSetupFilter | null }
  | { readonly place: "setup"; readonly id: string }
  | { readonly place: "saved" | "checker" }
export type ConfigsPlace = ConfigsRoute["place"]

export function configsRoute(hash: string): ConfigsRoute {
  const [place, id, tab] = hash.slice(configsHash.length + 1).split("/")
  if (place === "checker" || place === "saved") return { place }
  if (place === "setup" && id !== undefined && isDirectoryId(id)) return { place, id }
  if (place !== "loadout") return { place: "setups", filter: filters.find(known => known === id) ?? null }
  return {
    place, id: id !== undefined && isProfileId(id) ? id : null,
    tab: configsTabs.find(known => known === tab) ?? "settings",
  }
}

export const checkerHash = `${configsHash}/checker`
export const savedHash = `${configsHash}/saved`
export const setupHash = (id: string): string => `${configsHash}/setup/${id}`
export const setupsHash = (filter: ConfigSetupFilter | null = null): string => filter === null ? configsHash : `${configsHash}/setups/${filter}`
/** The loadout in use, whichever that is. */
export const loadoutsHash = `${configsHash}/loadout`
export const loadoutHash = (id: string, tab: ConfigsTab = "settings"): string => `${loadoutsHash}/${id}/${tab}`
