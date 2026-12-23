import { isProfileId } from "../core/profile.ts"
import { configsHash } from "./configs-door.ts"

// Where in Configs the page is, as the part of the address after "#configs", so Back works and a reload stays.

export const configsTabs = ["settings", "binds", "history"] as const
export type ConfigsTab = (typeof configsTabs)[number]

export type ConfigsRoute =
  | { readonly place: "loadout"; readonly id: string | null; readonly tab: ConfigsTab }
  | { readonly place: "checker" }

export function configsRoute(hash: string): ConfigsRoute {
  const [place, id, tab] = hash.slice(configsHash.length + 1).split("/")
  if (place === "checker") return { place }
  return {
    place: "loadout",
    id: place === "loadout" && id !== undefined && isProfileId(id) ? id : null,
    tab: configsTabs.find(known => known === tab) ?? "settings",
  }
}

export const checkerHash = `${configsHash}/checker`
export const loadoutHash = (id: string, tab: ConfigsTab = "settings"): string => `${configsHash}/loadout/${id}/${tab}`
