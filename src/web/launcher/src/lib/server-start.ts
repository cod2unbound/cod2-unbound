import { mapName } from "../core/maps.ts"

/** A saved server whose game never ran it. `map` is the one the game didn't find, and `name` what its own files call it. */
export type ServerStart = { map?: string; name?: string }

/** On the starting card and in Hosting, as on the desktop. */
export const serverStartTitle = "The server couldn’t start"
export const serverStartWords = ({ map, name }: ServerStart): string => map
  ? `The game couldn’t find the map “${name || mapName(map)}”. Check the server’s map list and its custom files, then start it again.`
  : "The server stopped while starting. Its log says why."
