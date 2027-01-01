/* Settings › Game Data: the game files in this browser, server downloads and their storage limit, and the launcher
 * revision check. Moved from the hand-written settings.js with the same rules; each function returns what the
 * page shows instead of writing into it. */
import { pageEnv } from "./env.ts"
import { withoutGame } from "./game-tab.ts"
import { validLimit } from "./settings.ts"

export { bytes, checkFiles } from "./game-files.ts"

interface DataEnvironment {
  Cod2Fs: Pick<typeof Cod2Fs, "hasOpfs" | "opfsHomeDir">
  navigator: Pick<Navigator, "locks" | "storage">
  fetch: typeof fetch
}

export interface ServerArchive {
  folders: Array<string>
  handle: FileSystemFileHandle
  path: string
  bytes: number
  time: number
}

export interface DownloadReview {
  info: string
  entries: Array<ServerArchive> | null
}

// Use the same decimal units in the list, totals and removal prompts.
// Round before choosing the unit so a near-megabyte file never reads 1000 KB.
export function downloadSize(count: number) {
  if (count < 1000) {
    return count + " B"
  }
  const roundedBytes = Number(count.toPrecision(3))
  if (roundedBytes < 1e6) {
    return roundedBytes / 1e3 + " KB"
  }
  if (roundedBytes < 1e9) {
    return roundedBytes / 1e6 + " MB"
  }
  return roundedBytes / 1e9 + " GB"
}

async function downloadHome(env: DataEnvironment) {
  try {
    return await env.Cod2Fs.opfsHomeDir(false)
  } catch (error) {
    if (!error || typeof error !== "object" || !("name" in error) || error.name !== "NotFoundError") {
      throw error
    }
    return undefined
  }
}

// Setup caches the installation separately. Match its one- and two-level
// game folders, including nested server mods such as mods/league.
export async function installedArchives(home: FileSystemDirectoryHandle, active = () => true) {
  const entries: Array<ServerArchive> = []
  async function collect(dir: FileSystemDirectoryHandle, folders: Array<string>): Promise<void> {
    for await (const handle of dir.values()) {
      if (!active()) {
        return
      }
      if (handle.kind === "directory") {
        if (folders.length < 2 && !/^(players|profiles|save|saves|demos|screenshots)$/i.test(handle.name)) {
          await collect(handle, [...folders, handle.name])
        }
        continue
      }
      if (!folders.length || handle.kind !== "file" || !/\.iwd$/i.test(handle.name)) {
        continue
      }
      // CoD2x's own menus and icons are no download from a server. They have a row of their own.
      if (
        (typeof COD2_CODX_147 === "boolean" && COD2_CODX_147
          ? /^(iw_CoD2x_0[12]|localized_CoD2x_01)\.iwd$/i
          : /^iw_CoD2x_01\.iwd$/i
        ).test(handle.name) &&
        /^(main|cod2x)$/i.test(folders.join("/"))
      ) {
        continue
      }
      const file = await handle.getFile()
      const path = [...folders, handle.name].join("/")
      entries.push({ folders, handle, path, bytes: file.size, time: file.lastModified })
    }
  }
  await collect(home, [])
  return entries.sort((a, b) => a.time - b.time || a.path.localeCompare(b.path))
}

async function removeArchive(home: FileSystemDirectoryHandle, entry: ServerArchive, active: () => boolean) {
  let dir = home
  for (const name of entry.folders) {
    dir = await dir.getDirectoryHandle(name)
  }
  const handle = await dir.getFileHandle(entry.handle.name)
  const file = await handle.getFile()
  if (
    !(await handle.isSameEntry(entry.handle)) ||
    file.size !== entry.bytes ||
    file.lastModified !== entry.time ||
    !active()
  ) {
    return false
  }
  await dir.removeEntry(handle.name)
  return true
}

// Never evict a mounted archive. If a game holds the lock, retry on
// the next launcher visit. Check again before each removal in case
// another tab has turned off cleanup or raised the limit.
/** @returns {Promise<string>} A notice for the page, or '' when nothing happened. */
export async function trimDownloads(storedLimit: () => number, env: DataEnvironment = pageEnv) {
  const budget = storedLimit()
  if (!budget) {
    return ""
  }
  const active = () => storedLimit() === budget
  try {
    if (!env.navigator.locks || !env.Cod2Fs.hasOpfs()) {
      throw Error()
    }
    const count = await withoutGame(env.navigator.locks, async () => {
      const home = await downloadHome(env)
      if (!home) {
        return 0
      }
      const entries = await installedArchives(home)
      let excess = entries.reduce((sum, f) => sum + f.bytes, 0) - budget * 1024 * 1024
      let removed = 0
      for (const entry of entries) {
        if (excess <= 0 || !active()) {
          break
        }
        if (!entry.bytes) {
          continue
        }
        if (!(await removeArchive(home, entry, active))) {
          throw Error()
        }
        excess -= entry.bytes
        ++removed
      }
      return removed
    })
    if (count === null) {
      return "Downloads are in use. Close the game and reopen the launcher to retry cleanup."
    }
    if (count) {
      return "Removed " + count + (count === 1 ? " file" : " files") + " to meet your download storage limit."
    }
    return ""
  } catch {
    return "Could not finish download cleanup. Review server downloads in Game Data."
  }
}

/* Server downloads › Review: list installed archives oldest first, optionally removing the reviewed selection first.
 * Returns {info, entries}. `isCurrent` lets a newer review win over an older one still running. */
export async function reviewDownloads(
  remove?: ServerArchive | Array<ServerArchive>,
  isCurrent = () => true,
  env: DataEnvironment = pageEnv
): Promise<DownloadReview> {
  try {
    if (!env.navigator.locks || !env.Cod2Fs.hasOpfs()) {
      return { info: "This browser cannot manage saved downloads.", entries: null }
    }
    const result = await withoutGame(env.navigator.locks, async () => {
      if (!isCurrent()) {
        return null
      }
      const home = await downloadHome(env)
      if (!home) {
        return []
      }
      // A new download can arrive while the confirmation is open. Only remove the
      // confirmed handles, under one lock, then read the current directory once.
      const selection = !remove ? [] : Array.isArray(remove) ? remove : [remove]
      for (const entry of selection) {
        if (!(await removeArchive(home, entry, isCurrent))) {
          return "Downloads changed. Review the files again."
        }
      }
      return installedArchives(home, isCurrent)
    })
    if (!result) {
      return { info: "Close the game in the other tab and try again.", entries: null }
    }
    if (typeof result === "string") {
      return { info: result, entries: null }
    }
    if (!result.length) {
      return { info: "No downloaded maps or mods.", entries: null }
    }
    const total = result.reduce((sum, f) => sum + f.bytes, 0)
    return {
      info:
        result.length +
        (result.length === 1 ? " file" : " files") +
        " · " +
        downloadSize(total) +
        " · Oldest first",
      entries: result,
    }
  } catch {
    return { info: "Could not update downloads. Review the files again.", entries: null }
  }
}

/* Whether this browser keeps the site's files when space runs low; `ask` requests it. */
export async function persistence(ask = false, env: DataEnvironment = pageEnv) {
  try {
    if (ask && !(await env.navigator.storage.persisted())) {
      await env.navigator.storage.persist()
    }
    return (await env.navigator.storage.persisted()) ? "kept" : "not-kept"
  } catch {
    return "unknown"
  }
}

/* The launcher's own revision on this site against the one this page was built from. */
export async function checkRevision(
  current: string | undefined,
  signal: AbortSignal,
  env: DataEnvironment = pageEnv
): Promise<"current" | "newer" | "failed"> {
  try {
    const response = await env.fetch("launcher-revision.txt", {
      cache: "no-store",
      credentials: "omit",
      redirect: "error",
      signal,
    })
    if (!response.ok) {
      throw Error()
    }
    const revision = (await response.text()).trim()
    if (!/^[a-f0-9]{64}$/.test(revision)) {
      throw Error()
    }
    return revision === current ? "current" : "newer"
  } catch {
    return "failed"
  }
}

export { validLimit }
