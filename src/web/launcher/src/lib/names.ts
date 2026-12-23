import type { ServerReply, ServerRow } from "./server-state"

const modes = new Map([['tdm', 'Team Deathmatch'], ['sd', 'Search and Destroy'],
  ['hq', 'Headquarters'], ['ctf', 'Capture the Flag'], ['dm', 'Deathmatch']]);
const shortModes = new Map([['tdm', 'TDM'], ['sd', 'S&D'], ['hq', 'HQ'], ['ctf', 'CTF'], ['dm', 'DM']]);

export const requirements = (server: Pick<ServerReply, "locked" | "punkbuster">) => [server.locked && 'Password', server.punkbuster && 'PunkBuster']
  .filter(Boolean).join(' + ');
export const editionName = (extended: boolean) => extended ? 'CoD2x' : 'Original 1.3';
export function version(server: Pick<ServerReply, "extended" | "checkingEdition" | "lastKnownEdition">) {
  if (server.checkingEdition) return 'Checking version…';
  if (server.extended === null) return 'Unknown';
  return editionName(server.extended) + (server.lastKnownEdition ? ' (last confirmed)' : '');
}
export const modeName = (key: string) => modes.get(key) || key || 'Unknown mode';
export const shortMode = (key: string) => shortModes.get(key) || modeName(key);
// A missing public count can mean every slot is reserved. A preview
// without a player count also cannot confirm a free slot.
export const hasRoom = ({players, capacity}: Pick<ServerReply, "players" | "capacity">) =>
  players !== null && capacity !== null && Number.isInteger(players) && Number.isInteger(capacity) && players < capacity;
// The server sends an ID. Show the English titles from mp/CoD2maps.arena.
const maps = new Map([
  ['mp_breakout', 'Villers-Bocage, France'],
  ['mp_brecourt', 'Brécourt, France'],
  ['mp_burgundy', 'Burgundy, France'],
  ['mp_carentan', 'Carentan, France'],
  ['mp_dawnville', 'St. Mere Eglise, France'],
  ['mp_decoy', 'El Alamein, Egypt'],
  ['mp_downtown', 'Moscow, Russia'],
  ['mp_farmhouse', 'Beltot, France'],
  ['mp_harbor', 'Rostov, Russia'],
  ['mp_leningrad', 'Leningrad, Russia'],
  ['mp_matmata', 'Matmata, Tunisia'],
  ['mp_railyard', 'Stalingrad, Russia'],
  ['mp_rhine', 'Wallendar, Germany'],
  ['mp_toujane', 'Toujane, Tunisia'],
  ['mp_trainstation', 'Caen, France'],
]);
export const mapName = (key: string) => maps.get(key.toLowerCase())
  || key.replace(/^mp_/i, '').replaceAll('_', ' ').replace(/\b\w/g, c => c.toUpperCase()) || 'Unknown map';
/** The map's place without its country, as the rows show it ("Toujane"). */
export const mapPlace = (key: string) => mapName(key).split(',')[0];
/** Announce the same facts as the visible row, including its icons and badges. */
export function serverLabel(server: ServerRow) {
  if (server.unresolved) return [server.lastName, server.address, server.reason || 'waiting for reply'].filter(Boolean).join(', ');
  const name = server.name.replace(/\^\d/g, '').trim() || server.address;
  return [
    name, mapPlace(server.map), modeName(server.mode), version(server), server.mod,
    server.locked && 'Password required',
    (server.players ?? 'unknown') + ' of ' + (server.capacity || 'unknown') + ' players',
    server.ping + ' milliseconds',
  ].filter(Boolean).join(', ');
}

/** Which drawn scene stands in for a map's picture. */
export const scene = (key: string) => /toujane|matmata|decoy|elalamein|desert/.test(key) ? 'desert'
  : /leningrad|stalingrad|moscow|railyard|harbor/.test(key) ? 'winter' : 'village';

/** A name without the game's colour codes. */
export const plainName = (name: string) => name.replace(/\^\d/g, '');

/** Split a name on the game's ^digit colour codes into runs: [{text, colour}] with colour 1 to 7 (7 = default). */
export function colourRuns(name: string) {
  const parts = String(name).split(/\^(\d)/);
  const runs = [];
  for (let i = 0; i < parts.length; i += 2) {
    if (!parts[i]) continue;
    runs.push({text: parts[i], colour: Number(parts[i - 1] || 7)});
  }
  return runs;
}

/** The day something happened, as Home and Connect to Address write it. */
export function dayOf(time?: number) {
  if (!time) return undefined
  const day = (date: Date) => new Date(date.getFullYear(), date.getMonth(), date.getDate()).getTime()
  const days = Math.round((day(new Date()) - day(new Date(time))) / 86400000)
  if (days === 0) return "Today"
  if (days === 1) return "Yesterday"
  return new Date(time).toLocaleDateString("en-GB", { day: "2-digit", month: "short" })
}

/** Whether a server said that nobody else fits. */
export function isFull({players, capacity}: {players: number | null; capacity: number | null}) {
  return players !== null && capacity !== null && capacity > 0 && players >= capacity;
}

/** What a server runs that the game does not come with, or an empty text. */
export function customFiles({mod, map}: {mod: string; map: string}) {
  const parts = [mod && `the mod ${mod.replace(/^mods\//i, '')}`, map && !maps.has(map.toLowerCase()) && `the custom map ${mapName(map)}`].filter(Boolean);
  return parts.length ? `Runs ${parts.join(' and ')}. The game downloads what you don’t have when you join, and keeps it in this browser.` : '';
}

/** The players beside "Roster", with the places when the server says how many ("18 of 24"). */
export function rosterCount({players, capacity, roster}: Pick<ServerReply, 'players' | 'capacity' | 'roster'>) {
  const count = players ?? roster?.length;
  return count === undefined ? '–' : capacity ? count + ' of ' + capacity : String(count);
}
