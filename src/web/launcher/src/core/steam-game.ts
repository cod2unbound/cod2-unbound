// Call of Duty 2 on Steam: which parts of it this page asks for. The Mac launcher has the same list (SteamGame in
// launcher/SteamDownload.swift), and the relay carries only these.
import type { SteamFile } from "./steam-content.ts"

export const steamApp = 2630

export type SteamLanguage = "english" | "french" | "german" | "italian" | "spanish"

const shared = [2631, 2632, 2633] as const
const languages: Readonly<Record<SteamLanguage, number>> = {
  english: 2634,
  german: 2636,
  french: 2637,
  spanish: 2638,
  italian: 2639,
}

export const steamParts = (language: SteamLanguage): ReadonlyArray<number> => [...shared, languages[language]]

export interface WantedFile {
  readonly part: number
  readonly file: SteamFile
}

/**
 * The files the game in the browser reads, by the rule of the folder import. A file that two parts name comes from the
 * later one, as Steam lays them over each other.
 */
export function wantedFiles(
  parts: ReadonlyMap<number, ReadonlyArray<SteamFile>>,
  wanted: (path: string) => boolean
): Array<WantedFile> {
  const files = new Map<string, WantedFile>()
  for (const [part, list] of parts) {
    for (const file of list) {
      const path = file.path.replace(/^main\//i, "main/")
      if (file.size > 0 && wanted(path)) {
        files.set(path.toLowerCase(), { part, file: { ...file, path } })
      }
    }
  }
  return [...files.values()].toSorted((left, right) => (left.file.path < right.file.path ? -1 : 1))
}
