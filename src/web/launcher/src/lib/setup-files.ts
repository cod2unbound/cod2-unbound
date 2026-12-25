// The game files step of setup: which of its screens shows, and what it says once the files are there.

/** Where the game reads its files from, once setup has them. */
export interface ReadyFiles {
  /** In this browser's storage, in the player's own folder, or on the site itself. */
  readonly place: "browser" | "folder" | "site"
  /** How much there is, where that was counted. */
  readonly size: string
  /** All sixteen of the game's archives were seen. */
  readonly whole: boolean
}

interface FilesState {
  readonly view: string
  readonly busy: boolean
  readonly inspected: boolean
  readonly files: ReadyFiles | null
  readonly missing: object | null
  readonly short: object | null
}

export type FilesStage = "checking" | "add" | "copying" | "dataError" | "dataFull" | "done"

/** The screen of the step. It asks for nothing until it has looked at what is there already. */
export function filesStage({ view, busy, inspected, files, missing, short }: FilesState): FilesStage {
  if (view === "copying") return "copying"
  if (missing) return "dataError"
  if (short) return "dataFull"
  if (busy && !inspected) return "checking"
  return files ? "done" : "add"
}

/** The heading and its sentence, then the card's line and the note under it. */
export function readyWords({ place, size, whole }: ReadyFiles): { title: string; detail: string; card: string; note: string } {
  if (place === "site") return {
    title: "The game files are ready",
    detail: "This site provides them, so there is nothing to choose.",
    card: "The game files are on this site",
    note: "They are checked when the game starts.",
  }
  if (place === "folder") return {
    title: "Your game folder is ready",
    detail: "The game reads the files from your folder on this computer. Nothing is copied or uploaded.",
    card: whole ? "All 16 game archives are in it" : "This browser remembers your folder",
    note: size ? `${size} in your own folder.` : "You may need to allow access to it when the game starts.",
  }
  return {
    title: "Your game files are ready",
    detail: "They are in this browser’s storage on this computer. Nothing was uploaded.",
    card: whole ? "All 16 game archives are here" : "Your game files are here",
    note: `${size}, copied from your own folder. That folder is unchanged.`,
  }
}
