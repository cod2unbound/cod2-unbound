import { mapName } from "../core/maps.ts"

/** A saved server whose game never ran it (`start`), or stopped at a later map. `map` is the one the game didn't find,
 * or could not load when it is `damaged`, and `name` what its own files call it. */
export type ServerStart = { map?: string; name?: string; damaged?: boolean }

/** On the starting card and in Hosting, as on the desktop. */
export const serverStartTitle = "The server couldn’t start"
export const serverEndTitle = "The server stopped with an error"
export function serverStartWords({ map, name, damaged }: ServerStart): string {
  if (!map) {
    return "The server stopped while starting. Its log says why."
  }
  return damaged
    ? `The game couldn’t load the map “${name || mapName(map)}”. The server’s log says why.`
    : `The game couldn’t find the map “${name || mapName(map)}”. Check the server’s map list and its custom files, then start it again.`
}
