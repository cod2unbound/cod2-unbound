import {activeMod, mapArchivesOf} from '../core/hosted-content.ts';
import type {HostedContent} from '../core/hosted-content.ts';
import type {HostedServer} from '../core/hosted-server.ts';

/* The original game tells everybody who joins which archives a server has, with a checksum for each, in one text of at
   most 1024 characters. What doesn't fit is left out without a word, and then nobody can join. CoD2x has room for 8192. */
const limit = 1024;
/** A checksum with its sign, and the space after it. */
const sum = 12;
/* The other settings in that text and the names of the four lists, each at its longest. */
const settings = 261;
/* The game's sixteen archives by name, and every one that a server can need: thirteen of them and one of the language's. */
const game = 95 + 16 * sum + 13 * 'main/iw_00 '.length + 'main/localized_english_iw10 '.length + 14 * sum;

/** How many archives this server has, and how many of them the original game has room for beside zPAM's. */
export function archiveRoom(server: HostedServer, content: HostedContent, zpam: readonly string[] = []): {files: number; fit: number} {
  const mod = activeMod(server, content);
  // Named twice, the second time with its folder.
  const size = (name: string, folder: string) => 2 * (name.replace(/\.iwd$/i, '').length + 1 + sum) + folder.length + 1;
  let left = limit - settings - game - (mod ? `\\fs_game\\${mod.name}`.length : 0);
  if (server.rules === 'zpam') {
    // The host's own file takes the place of one of zPAM's with the same name.
    const own = new Set(mapArchivesOf(content).flatMap(file => file.archives).map(name => name.toLowerCase()));
    for (const name of zpam) if (!own.has(name.toLowerCase())) left -= size(name, 'main');
  }
  const sizes = [
    ...mapArchivesOf(content).flatMap(file => file.archives.map(name => size(name, 'main'))),
    ...(mod?.archives ?? []).map(name => size(name, mod!.name)),
  ];
  const fit = sizes.findIndex(size => (left -= size) < 0);
  return {files: sizes.length, fit: fit < 0 ? sizes.length : fit};
}

/** What a server in a browser sends one player, in bytes a second, as measured. */
export const browserRate = 18_000;
