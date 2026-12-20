/* Settings › Game Data: the game files in this browser, server downloads and their storage limit, and the launcher
 * revision check. Moved from the hand-written settings.js with the same rules; each function returns what the
 * page shows instead of writing into it. */
import {pageEnv} from './env.js';
import {validLimit} from './settings.js';

export {bytes, checkFiles} from './game-files.ts';

export function downloadSize(count) {
  if (count < 1024) return count + ' B';
  if (count < 1048576) return (count / 1024).toFixed(1) + ' KiB';
  return (count / 1048576).toFixed(1) + ' MiB';
}

async function downloadHome(env) {
  try { return await env.Cod2Fs.opfsHomeDir(false); }
  catch (error) { if (error.name !== 'NotFoundError') throw error; }
}

// Setup caches the installation separately. Match its one- and two-level
// game folders, including nested server mods such as mods/league.
export async function installedArchives(home, active = () => true) {
  const entries = [];
  async function collect(dir, folders) {
    for await (const handle of dir.values()) {
      if (!active()) return;
      if (handle.kind === 'directory') {
        if (folders.length < 2 && !/^(players|profiles|save|saves|demos|screenshots)$/i.test(handle.name))
          await collect(handle, [...folders, handle.name]);
        continue;
      }
      if (!folders.length || handle.kind !== 'file' || !/\.iwd$/i.test(handle.name)) continue;
      const file = await handle.getFile();
      const path = [...folders, handle.name].join('/');
      entries.push({folders, handle, path, bytes: file.size, time: file.lastModified});
    }
  }
  await collect(home, []);
  return entries.sort((a, b) => a.time - b.time || a.path.localeCompare(b.path));
}

async function removeArchive(home, entry, active) {
  let dir = home;
  for (const name of entry.folders) dir = await dir.getDirectoryHandle(name);
  const handle = await dir.getFileHandle(entry.handle.name);
  const file = await handle.getFile();
  if (!await handle.isSameEntry(entry.handle) || file.size !== entry.bytes ||
      file.lastModified !== entry.time || !active()) return false;
  await dir.removeEntry(handle.name);
  return true;
}

// Never evict a mounted archive. If a game holds the lock, retry on
// the next launcher visit. Check again before each removal in case
// another tab has turned off cleanup or raised the limit.
/** @returns {Promise<string>} A notice for the page, or '' when nothing happened. */
export async function trimDownloads(storedLimit, env = pageEnv) {
  const budget = storedLimit();
  if (!budget) return '';
  const active = () => storedLimit() === budget;
  try {
    if (!env.navigator.locks || !env.Cod2Fs.hasOpfs()) throw Error();
    const count = await env.navigator.locks.request('cod2-player-home', {ifAvailable: true}, async lock => {
      if (!lock) return null;
      const home = await downloadHome(env);
      if (!home) return 0;
      const entries = await installedArchives(home);
      let excess = entries.reduce((sum, f) => sum + f.bytes, 0) - budget * 1024 * 1024;
      let removed = 0;
      for (const entry of entries) {
        if (excess <= 0 || !active()) break;
        if (!entry.bytes) continue;
        if (!await removeArchive(home, entry, active)) throw Error();
        excess -= entry.bytes;
        ++removed;
      }
      return removed;
    });
    if (count === null) return 'Downloads are in use. Close the game and reopen the launcher to retry cleanup.';
    if (count) return 'Removed ' + count + (count === 1 ? ' file' : ' files') + ' to meet your download storage limit.';
    return '';
  } catch {
    return 'Could not finish download cleanup. Review server downloads in Game Data.';
  }
}

/* Server downloads › Review: list installed archives oldest first, optionally removing one reviewed entry first.
 * Returns {info, entries}. `isCurrent` lets a newer review win over an older one still running. */
export async function reviewDownloads(remove, isCurrent = () => true, env = pageEnv) {
  try {
    if (!env.navigator.locks || !env.Cod2Fs.hasOpfs())
      return {info: 'This browser cannot manage saved downloads.', entries: null};
    const result = await env.navigator.locks.request('cod2-player-home', {ifAvailable: true}, async lock => {
      if (!lock || !isCurrent()) return;
      const home = await downloadHome(env);
      if (!home) return [];
      if (remove && !await removeArchive(home, remove, isCurrent))
        return 'Downloads changed. Review the files again.';
      return installedArchives(home, isCurrent);
    });
    if (!result) return {info: 'Close the game in the other tab and try again.', entries: null};
    if (typeof result === 'string') return {info: result, entries: null};
    if (!result.length) return {info: 'No downloaded maps or mods.', entries: null};
    const total = result.reduce((sum, f) => sum + f.bytes, 0);
    return {info: result.length + (result.length === 1 ? ' file' : ' files') + ' · ' + downloadSize(total) + ' · Oldest first',
      entries: result};
  } catch {
    return {info: 'Could not update downloads. Review the files again.', entries: null};
  }
}

/* Whether this browser keeps the site's files when space runs low; `ask` requests it. */
export async function persistence(ask = false, env = pageEnv) {
  try {
    if (ask && !await env.navigator.storage.persisted()) await env.navigator.storage.persist();
    return await env.navigator.storage.persisted() ? 'kept' : 'not-kept';
  } catch { return 'unknown'; }
}

/* The launcher's own revision on this site against the one this page was built from. */
export async function checkRevision(current, signal, env = pageEnv) {
  try {
    const response = await env.fetch('launcher-revision.txt', {
      cache: 'no-store', credentials: 'omit', redirect: 'error', signal,
    });
    if (!response.ok) throw Error();
    const revision = (await response.text()).trim();
    if (!/^[a-f0-9]{64}$/.test(revision)) throw Error();
    return revision === current ? 'current' : 'newer';
  } catch {
    return 'failed';
  }
}

export {validLimit};
