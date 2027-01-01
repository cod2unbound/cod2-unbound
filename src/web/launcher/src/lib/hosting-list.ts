import { activeMod, mapArchivesOf } from "../core/hosted-content.ts"
import type { HostedContent } from "../core/hosted-content.ts"
import type { HostedServer } from "../core/hosted-server.ts"

/* The original game tells everybody who joins which archives a server has, with a checksum for each, in one text of at
   most 1023 characters. What doesn't fit is left out without a word, and then nobody can join. CoD2x has room for 8192. */
const limit = 1023
/* What the game's own archives and settings take of it on any map: 476 characters as measured with nine archives, and 492
   with a setting that some hosts have and a map number of three digits. Three settings that come last may be left
   out, because players have the same values. */
const game = 492
/** A checksum with its sign, and the space after it. */
const sum = 12

/** How many archives this server has, and how many of them the original game has room for beside zPAM's. */
export function archiveRoom(
  server: HostedServer,
  content: HostedContent,
  zpam: ReadonlyArray<string> = []
): { files: number; fit: number } {
  const mod = activeMod(server, content)
  // Named twice, the second time with its folder.
  const size = (name: string, folder: string) =>
    2 * (name.replace(/\.iwd$/i, "").length + 1 + sum) + folder.length + 1
  let left = limit - game - (mod ? `\\fs_game\\${mod.name}`.length : 0)
  if (server.rules === "zpam") {
    // The host's own file takes the place of one of zPAM's with the same name.
    const own = new Set(
      mapArchivesOf(content)
        .flatMap((file) => file.archives)
        .map((name) => name.toLowerCase())
    )
    for (const name of zpam) {
      if (!own.has(name.toLowerCase())) {
        left -= size(name, "main")
      }
    }
  }
  const sizes = [
    ...mapArchivesOf(content).flatMap((file) => file.archives.map((name) => size(name, "main"))),
    ...(mod?.archives ?? []).map((name) => size(name, mod!.name)),
  ]
  const fit = sizes.findIndex((size) => (left -= size) < 0)
  return { files: sizes.length, fit: fit < 0 ? sizes.length : fit }
}

/** What one player gets from a server in a browser, in bytes a second: measured with a full match on a line that sends
 *  5 Mbit a second. The files go through the site and not with the game's packets. */
export const browserRate = 400_000
