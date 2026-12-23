import { dayOf, editionName, mapPlace, modeName } from "./names.ts"
import { recentInfo } from "./servers.ts"
import type { ServerBrowser } from "./servers.ts"

// Jump back in: the recent servers and the favorites as Home and Jump to show them, from what the page already knows.

export interface SavedServer {
  readonly address: string
  /** With the game's colour codes. Empty when the server never answered here. */
  readonly name: string
  readonly map: string
  /** "Toujane · Team Deathmatch · CoD2x", or why there is nothing to say. */
  readonly meta: string
  /** The day it was joined, or how full a favorite is. */
  readonly when: string
  readonly favorite: boolean
  readonly silent: boolean
}

type Saved = Pick<ServerBrowser, "recent" | "favorites" | "list" | "env">

export function savedServers({ recent, favorites, list, env }: Saved, which: "recent" | "favorites"): SavedServer[] {
  const info = recentInfo(env)
  return (which === "recent" ? recent : [...favorites]).map(address => {
    const live = list.servers.get(address)
    const known = live && !live.pending ? live : info[address]
    const silent = list.unanswered.has(address)
    const facts = known ? [mapPlace(known.map), modeName(known.mode), known.extended === null ? "" : editionName(known.extended)] : []
    const seats = live && !live.pending && live.players !== null && live.capacity ? `${live.players} / ${live.capacity}` : ""
    return {
      address, name: known?.name ?? "", map: known?.map ?? "", silent, favorite: favorites.has(address),
      meta: silent ? "Didn’t answer" : facts.filter(Boolean).join(" · ") || (known ? address : "Not checked yet"),
      when: which === "favorites" ? seats : dayOf(info[address]?.when) ?? "",
    }
  })
}
