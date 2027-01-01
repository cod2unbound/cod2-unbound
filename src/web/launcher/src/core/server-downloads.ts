import { compareText, latin1 } from "./bytes.ts"
import { isSafeFileName } from "./file-name.ts"
import { fileCount, fileSize } from "./hosted-content.ts"
import { hasIwdEnding, isStockArchive, launcherFolders } from "./hosting-files.ts"

// Maps and mods that the game downloaded from servers the player joined. The game notes each one in
// server-downloads.txt; a file counts only while its place and size are still the ones noted there.

export interface StoredFile {
  /** Relative to the game's folder, with '/'. */
  readonly path: string
  readonly bytes: number
}

const header = "cod2-unbound-downloads 1"
/** The game writes at most 255 bytes of a path. */
const lineLimit = 275

function readRecord(record: Uint8Array): ReadonlyMap<string, number> {
  const decoder = new TextDecoder("utf-8", { fatal: true, ignoreBOM: true })
  const noted = new Map<string, number>()
  // The last piece is a line that the game has not finished.
  const [first, ...lines] = latin1(record).split("\n").slice(0, -1)
  if (first !== header) {
    return noted
  }
  for (const line of lines) {
    const [, size, path] = line.length > lineLimit ? [] : (/^(\d+) (.+)$/s.exec(line) ?? [])
    if (size === undefined || path === undefined || !Number.isSafeInteger(Number(size))) {
      continue
    }
    try {
      noted.set(
        decoder.decode(Uint8Array.from(path, (letter) => letter.charCodeAt(0))).toLowerCase(),
        Number(size)
      )
    } catch {
      // Another program's line, not a name the game wrote.
    }
  }
  return noted
}

const isMain = (folder: string): number => (folder.toLowerCase() === "main" ? 0 : 1)

export function serverDownloads(
  record: Uint8Array,
  files: Iterable<StoredFile>,
  limit = 2000
): ReadonlyArray<StoredFile> {
  const noted = readRecord(record)
  const found: Array<{ file: StoredFile; folder: string; name: string }> = []
  for (const file of files) {
    const parts = file.path.split("/")
    const name = parts.at(-1) ?? ""
    if (noted.get(file.path.toLowerCase()) !== file.bytes || parts.length < 2 || parts.length > 4) {
      continue
    }
    if (
      parts.some((part) => part.startsWith(".") || !isSafeFileName(part)) ||
      launcherFolders.includes(parts[0].toLowerCase())
    ) {
      continue
    }
    if (hasIwdEnding(name) && !isStockArchive(name)) {
      found.push({ file, folder: parts.slice(0, -1).join("/"), name })
    }
  }

  return found
    .toSorted(
      (left, right) =>
        isMain(left.folder) - isMain(right.folder) ||
        compareText(left.folder, right.folder) ||
        compareText(left.name.toUpperCase(), right.name.toUpperCase())
    )
    .slice(0, limit)
    .map(({ file }) => file)
}

export const downloadsSummary = (files: ReadonlyArray<StoredFile>): string =>
  files.length === 0
    ? "None yet. Maps and mods the game downloads from servers you join show up here."
    : `${fileCount(files.length)} · ${fileSize(files.reduce((sum, file) => sum + file.bytes, 0))}, from servers you joined`
