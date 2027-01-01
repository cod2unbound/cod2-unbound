import { isPlayableName, isSafeFileName } from "./file-name.ts"
import { isStockMap } from "./maps.ts"

// Recordings, screenshots and configs in the game's folder.

export type MediaKind = "demo" | "screenshot" | "config"

/** Where the copy of a recording is watched from when the game can't be given its name. Library doesn't list it. */
export const watchedCopy = "main/demos/.watching/recording.dm_1"

export const mediaFolders: Readonly<Record<MediaKind, string>> = {
  demo: "main/demos",
  screenshot: "main/screenshots",
  config: "main",
}

/** Configs that the launcher itself writes: its own, and those that start a join or a server. */
const isManagedConfig = (stem: string): boolean =>
  /^(launcher|config_mp|join_[0-9a-f]{32}|cs_[0-9a-f]{40})$/i.test(stem)

const endings: Readonly<Record<MediaKind, RegExp>> = {
  demo: /^dm_1$/i,
  screenshot: /^(jpe?g|png|tga)$/i,
  config: /^cfg$/i,
}

/** Whether a file belongs in a list. */
export function isMedia(name: string, kind: MediaKind): boolean {
  const [, stem = "", ending = ""] = /^(.+)\.([^.]*)$/s.exec(name) ?? []
  return isSafeFileName(name) && endings[kind].test(ending) && !(kind === "config" && isManagedConfig(stem))
}

/** The map that a file's name speaks of, such as toujane in friday_toujane-2. */
export const mapInName = (name: string): string | null =>
  name
    .toLowerCase()
    .split(/[^\p{L}]+/u)
    .find(isStockMap) ?? null

export function mediaSize(bytes: number): string {
  if (bytes < 1000) {
    return `${Math.max(0, bytes)} B`
  }
  // Halves go up, in decimals too.
  const rounded = (unit: number, digits: number): string => {
    const step = unit / 10 ** digits
    return (Math.floor((bytes + step / 2) / step) / 10 ** digits).toFixed(digits)
  }
  if (bytes < 1_000_000) {
    return `${rounded(1000, 0)} KB`
  }
  return bytes < 1_000_000_000 ? `${rounded(1_000_000, 1)} MB` : `${rounded(1_000_000_000, 1)} GB`
}

export type Renamed =
  | { readonly name: string; readonly problem: null }
  | { readonly name: null; readonly problem: string }

/** A file's new name with its ending, or why it can't have it. */
export function renamedMedia(file: string, typed: string): Renamed {
  const refused = (problem: string): Renamed => ({ name: null, problem })
  const stem = typed.trim()
  const ending = /^.+(\.[^.]*)$/s.exec(file)?.[1]
  if (stem.startsWith(".")) {
    return refused("Choose a name that doesn’t start with a dot, so the recording stays visible.")
  }
  if (!isSafeFileName(stem)) {
    return refused("Enter a name without slashes or colons.")
  }
  if (ending === undefined || !isSafeFileName(file)) {
    return refused("This recording couldn’t be renamed. Check that it’s still in the folder and try again.")
  }
  if (/^\.dm_1$/i.test(ending) && !isPlayableName(stem)) {
    return refused("Use only letters, numbers, dots, underscores or hyphens, so the game can play it.")
  }
  if (/^\.cfg$/i.test(ending) && isManagedConfig(stem)) {
    return refused("Choose a name that isn’t used by the launcher.")
  }
  return isSafeFileName(stem + ending)
    ? { name: stem + ending, problem: null }
    : refused("Enter a name without slashes or colons.")
}
