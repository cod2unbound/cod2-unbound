import { IwdDirectory } from "../core/iwd-directory.ts"

// Whether a folder has the whole game: a quick look at the names and at the end of each archive, as the desktop
// launchers take before setup goes on. Nothing is unpacked.

export const newestArchive = "main/iw_15.iwd"
const archives: ReadonlyArray<string> = Array.from(
  { length: 16 },
  (_, number) => `main/iw_${String(number).padStart(2, "0")}.iwd`
)

/** Whether a list of the game's files names every one of its archives. */
export function hasArchives(files: ReadonlyArray<{ readonly path?: string }>): boolean {
  const names = new Set(files.map(({ path }) => path?.toLowerCase()))
  return archives.every((name) => names.has(name))
}

export interface FolderFaults {
  /** The archives that aren't there. All sixteen when the folder has nothing of the game. */
  readonly missing: ReadonlyArray<string>
  /** Those that are there without a whole list of their files, as after a copy that stopped. */
  readonly damaged: ReadonlyArray<string>
}

export class FolderFaultsError extends Error implements FolderFaults {
  override readonly name = "InstallPartError"
  readonly missing: ReadonlyArray<string>
  readonly damaged: ReadonlyArray<string>
  constructor({ missing, damaged }: FolderFaults) {
    super("Some game archives are missing or damaged.")
    this.missing = missing
    this.damaged = damaged
  }
}

/** Refuses a folder without all of the game's archives. Nothing has been copied yet. */
export async function requireArchives(
  files: ReadonlyArray<{ readonly path: string; readonly file: Blob }>
): Promise<void> {
  const found = new Map(files.map(({ path, file }) => [path.toLowerCase(), file]))
  const missing = archives.filter((name) => !found.has(name))
  const damaged: Array<string> = []
  for (const name of archives) {
    const file = found.get(name)
    if (!file) {
      continue
    }
    const directory = await IwdDirectory.open(file)
    if (!directory || directory.names.length === 0) {
      damaged.push(name)
    }
  }
  if (missing.length + damaged.length > 0) {
    throw new FolderFaultsError({ missing, damaged })
  }
}

const nothing = ({ missing, damaged }: FolderFaults): boolean =>
  missing.length === archives.length || missing.length + damaged.length === 0

/** The heading over a folder that can't be used. Only one without the game isn't the game. */
export function refusedTitle(faults: FolderFaults): string {
  const { missing, damaged } = faults
  if (nothing(faults)) {
    return "That folder isn’t the game"
  }
  // In the words Home has on the desktop.
  if (missing.length === 0) {
    return damaged.length === 1 ? "1 game file is damaged" : `${damaged.length} game files are damaged`
  }
  if (damaged.length > 0) {
    return "Some game files are missing or damaged"
  }
  return missing.length === 1 && missing[0] === newestArchive
    ? "This copy needs the 1.3 update"
    : "Some game files are missing"
}

/** The line under the folder's name. */
export function refusedRow(faults: FolderFaults): string {
  const { missing, damaged } = faults
  if (nothing(faults)) {
    return "No game archives found"
  }
  if (missing.length > 0) {
    return `${archives.length - missing.length} of 16 game archives found`
  }
  const numbers = ["none", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten"]
  return `All 16 game archives present, ${numbers[damaged.length] ?? damaged.length} of them incomplete`
}
