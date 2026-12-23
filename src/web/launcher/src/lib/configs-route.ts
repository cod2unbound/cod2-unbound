import { isProfileId } from "../core/profile.ts"

// Where in Configs the page is, as the part of the address after "#configs", so Back works and a reload stays.

export const configsTabs = ["settings", "binds", "history"] as const
export type ConfigsTab = (typeof configsTabs)[number]

export type ConfigsRoute =
  | { readonly place: "loadout"; readonly id: string | null; readonly tab: ConfigsTab }
  | { readonly place: "checker" }

const start = "#configs"

export const isConfigsHash = (hash: string): boolean => hash === start || hash.startsWith(`${start}/`)

export function configsRoute(hash: string): ConfigsRoute {
  const [place, id, tab] = hash.slice(start.length + 1).split("/")
  if (place === "checker") return { place }
  return {
    place: "loadout",
    id: place === "loadout" && id !== undefined && isProfileId(id) ? id : null,
    tab: configsTabs.find(known => known === tab) ?? "settings",
  }
}

export const checkerHash = `${start}/checker`
export const loadoutHash = (id: string, tab: ConfigsTab = "settings"): string => `${start}/loadout/${id}/${tab}`
