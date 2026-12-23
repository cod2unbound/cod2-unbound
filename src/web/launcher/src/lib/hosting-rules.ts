/* A small stand-in for the hosting rules of src/core (server record, stock lists, names), under the names the desktop
 * uses. It goes as soon as src/core has them. The config text, the custom file rules and the export are not here. */

export type HostedEngine = 'cod2x' | 'original';
export type HostedReach = 'network' | 'listed';
export type HostedRules = 'public' | 'zpam';

export interface HostedServer {
  id: string;
  name: string;
  engine: HostedEngine;
  reach: HostedReach;
  players: number;
  joinPassword: string;
  adminPassword: string;
  rules: HostedRules;
  gameType: string;
  friendlyFire: boolean;
  /** zPAM's own name for the format, with the game type it belongs to ("sd:comp"). */
  matchMode: string;
  maps: string[];
  port: number;
  /** The mod folder the server starts with; empty for none. */
  mod: string;
  allowDownload: boolean;
  downloadAddress: string;
}

export interface HostedFile {
  kind: 'map' | 'mod';
  name: string;
  copied: string[];
  maps: string[];
  gameTypes: string[];
  title: string;
  names: Record<string, string>;
  archives: string[];
  bytes: number;
  archiveBytes: number;
}
export interface HostedContent { files: HostedFile[] }

export const gameTypes: readonly {id: string; title: string}[] = [
  {id: 'tdm', title: 'Team Deathmatch'}, {id: 'dm', title: 'Deathmatch'}, {id: 'sd', title: 'Search & Destroy'},
  {id: 'ctf', title: 'Capture the Flag'}, {id: 'hq', title: 'Headquarters'},
];
export const matchModes: readonly {id: string; title: string}[] = [
  {id: 'sd:comp', title: 'Search & Destroy · match'}, {id: 'sd:comp_mr15', title: 'Search & Destroy · first to 16'},
  {id: 'sd:comp_mr10', title: 'Search & Destroy · first to 11'}, {id: 'sd:comp_2v2', title: 'Search & Destroy · 2 v 2'},
  {id: 'sd:comp_rifle', title: 'Search & Destroy · rifles only'}, {id: 'sd:comp_lan', title: 'Search & Destroy · LAN'},
  {id: 'tdm:comp', title: 'Team Deathmatch · match'}, {id: 'dm:comp', title: 'Deathmatch · match'},
  {id: 'ctf:comp', title: 'Capture the Flag · match'}, {id: 'hq:comp', title: 'Headquarters · match'},
  {id: 'sd:pub', title: 'Search & Destroy · public rules'},
];
export const maps: readonly string[] = [
  'mp_breakout', 'mp_brecourt', 'mp_burgundy', 'mp_carentan', 'mp_dawnville', 'mp_decoy', 'mp_downtown', 'mp_farmhouse',
  'mp_harbor', 'mp_leningrad', 'mp_matmata', 'mp_railyard', 'mp_rhine', 'mp_toujane', 'mp_trainstation',
];

const alphabet = 'abcdefghjkmnpqrstuvwxyz23456789';
/** Sixteen letters and digits, without the ones that read alike. */
export function newPassword() {
  let password = '';
  while (password.length < 16) {
    // The bytes past the last whole round of the alphabet would favour its first letters.
    for (const byte of crypto.getRandomValues(new Uint8Array(24))) {
      if (byte < 248 && password.length < 16) password += alphabet[byte % alphabet.length];
    }
  }
  return password;
}
export const newServer = (id: string, name: string, engine: HostedEngine): HostedServer => ({
  id, name, engine, reach: 'network', players: 12, joinPassword: '', adminPassword: newPassword(), rules: 'public',
  gameType: 'tdm', friendlyFire: false, matchMode: 'sd:comp', maps: ['mp_toujane', 'mp_carentan', 'mp_burgundy'],
  port: 28960, mod: '', allowDownload: true, downloadAddress: '',
});

/** A value as it can stand between quotes in a config. */
export const safe = (value: string, limit = 128) => value.replace(/[^\x20-\x7e\x80-\xff]|[";]/g, '')
  .replace(/\/{2,}/g, '/').trim().slice(0, limit);
/** The longest password a server's config holds. */
export const hostPasswordLength = 32;
/** Whether a server's config can hold this password as it is: one word the game doesn't cut or change. */
export const passwordFits = (password: string) => /^[!#-:<-[\]-~]{0,32}$/.test(password);
export const validMap = (name: string) => /^[a-z0-9_]{1,64}$/i.test(name);
export const stockMap = (name: string) => name.replace(/_fix$/, '');
export const tidy = (name: string) => {
  const plain = name.replace(/\.iwd$/, '');
  if (plain.length <= 4 && !plain.includes('_')) return plain.toUpperCase();
  return plain.split(/[_-]+/).filter(Boolean).map(word => word[0].toUpperCase() + word.slice(1)).join(' ');
};
export const gameTypeTitle = (id: string) => gameTypes.find(type => type.id === id)?.title ?? tidy(id);

const mods = (content: HostedContent) => content.files.filter(file => file.kind === 'mod');
const mod = (content: HostedContent, folder: string) =>
  folder ? mods(content).find(file => file.name.toLowerCase() === folder.toLowerCase()) : undefined;
export const modName = (file: HostedFile) => file.title || tidy(file.name);
export const activeMod = (server: HostedServer, content: HostedContent) =>
  server.rules === 'public' ? mod(content, server.mod) : undefined;
export const modMissing = (server: HostedServer, content: HostedContent) =>
  server.rules === 'public' && !!server.mod && !mod(content, server.mod);
export function customMaps(server: HostedServer, content: HostedContent) {
  const active = activeMod(server, content), seen = new Set(maps), found: {map: string; file: string}[] = [];
  for (const file of [...content.files.filter(entry => entry.kind === 'map'), ...(active ? [active] : [])]) {
    for (const map of file.maps) if (!seen.has(map)) { seen.add(map); found.push({map, file: file.name}); }
  }
  return found;
}
export const serverGameTypes = (server: HostedServer, content: HostedContent) =>
  [...gameTypes.map(type => type.id), ...(activeMod(server, content)?.gameTypes ?? [])];
