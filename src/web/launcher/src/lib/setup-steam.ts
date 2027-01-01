// The game files step of setup, for a player who owns the game on Steam: the offer, the code to scan, the download and
// everything that can end it. The work itself is steam-download.ts, which loads only when a player starts it.
import type { SteamLanguage } from "../core/steam-game.ts"
import { room } from "./attention.ts"
import { pageEnv } from "./env.ts"
import type { FileEntry } from "./game-files.ts"
import type { DownloadEvents } from "./steam-download.ts"
import { SteamDownloadError } from "./steam-offer.ts"
import type { SteamTrouble } from "./steam-offer.ts"

export const steamLanguages: ReadonlyArray<{ readonly value: SteamLanguage; readonly label: string }> = [
  { value: "english", label: "English" },
  { value: "french", label: "French" },
  { value: "german", label: "German" },
  { value: "italian", label: "Italian" },
  { value: "spanish", label: "Spanish" },
]

/** `stopped` keeps what is there. The others up to `unreachable` ended before the first file. */
export type SteamStage =
  | "offer"
  | "code"
  | "downloading"
  | "stopped"
  | "full"
  | "another"
  | "cancelled"
  | "expired"
  | "notOwned"
  | "unreachable"

/** How far a download got. */
export interface SteamNote {
  readonly language: SteamLanguage
  readonly done: number
  readonly total: number
}

export interface SteamState {
  /** The site carries downloads. Without it setup says nothing of Steam. */
  readonly offered: boolean
  /** What an earlier try left in this browser. */
  readonly unfinished: SteamNote | null
  /** Which screen shows, or null while the folder's do. */
  readonly stage: SteamStage | null
  readonly language: SteamLanguage
  /** Something is being asked or measured before the code shows. */
  readonly busy: boolean
  readonly short: { readonly need: number; readonly room: number } | null
  /** What the code to scan says. Empty until Steam gave one. */
  readonly code: string
  readonly approved: boolean
  /** Whether Steam confirmed the sign-out of this try, or null when there was nothing to sign out of. */
  readonly signedOut: boolean | null
  readonly progress: {
    readonly done: number
    readonly total: number
    readonly file: string
    readonly left: number | null
  } | null
  /** Why it stopped, where the player can do something about it. */
  readonly reason: "room" | "storage" | null
}

type Download = (
  language: SteamLanguage,
  events: DownloadEvents,
  signal: AbortSignal
) => Promise<{ files: Array<FileEntry> }>

export interface SteamService {
  /** Whether the site offers the download and has a place now. Null when it doesn't offer it. */
  readonly place: () => Promise<"free" | "full" | null>
  readonly download: () => Promise<Download>
}

type SteamStorage = Pick<(typeof Cod2Fs)["download"], "note" | "keepNote" | "discard">
interface SteamEnvironment {
  readonly navigator: Pick<Navigator, "storage">
  readonly Cod2Fs: { readonly download: SteamStorage }
}

// What a full set of the original archives takes.
export const gameSize = 3.7e9
const noteEvery = 5000

const isLanguage = (value: unknown): value is SteamLanguage =>
  steamLanguages.some((language) => language.value === value)

/** An earlier visit's note, when it makes sense. */
function readNote(value: unknown): SteamNote | null {
  if (
    typeof value !== "object" ||
    value === null ||
    !("language" in value) ||
    !("done" in value) ||
    !("total" in value)
  ) {
    return null
  }
  const { language, done, total } = value
  if (!isLanguage(language) || typeof done !== "number" || typeof total !== "number") {
    return null
  }
  return done > 0 && done <= total ? { language, done, total } : null
}

const fresh = {
  stage: null,
  busy: false,
  short: null,
  code: "",
  approved: false,
  signedOut: null,
  progress: null,
  reason: null,
} as const satisfies Partial<SteamState>

const troubleOf = (error: unknown): SteamTrouble =>
  error instanceof SteamDownloadError ? error.trouble : "stopped"

export class SteamSetup {
  state: SteamState = { ...fresh, offered: false, unfinished: null, language: "english" }
  /** Told of the files, once they are the browser's copy of the game. */
  finished: ((files: Array<FileEntry>) => void) | null = null
  readonly #service: SteamService
  readonly #env: SteamEnvironment
  readonly #listeners = new Set<() => void>()
  #running: AbortController | null = null
  /** The try before this one, which may still be signing out. */
  #last: Promise<void> = Promise.resolve()
  #noting: Promise<void> = Promise.resolve()

  constructor(service: SteamService, env: SteamEnvironment = pageEnv) {
    this.#service = service
    this.#env = env
  }
  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }
  #set(patch: Partial<SteamState>): void {
    this.state = { ...this.state, ...patch }
    for (const listener of this.#listeners) {
      listener()
    }
  }

  /** When setup opens: whether there is an offer to make, and what an earlier visit left. */
  async look(): Promise<void> {
    this.leave()
    const [place, note] = await Promise.all([this.#service.place(), this.#env.Cod2Fs.download.note()])
    const unfinished = readNote(note)
    this.#set({
      offered: place !== null,
      unfinished,
      ...(unfinished && !this.#running && { language: unfinished.language }),
    })
  }

  /** The first screen: what happens, and in which language. */
  open(): void {
    if (this.state.stage === "downloading") {
      return
    }
    this.#running?.abort()
    this.#set({ ...fresh, stage: "offer" })
  }
  /** Back to the folder. */
  leave(): void {
    if (this.state.stage === "downloading") {
      return
    }
    this.#running?.abort()
    this.#set(fresh)
  }
  choose(language: SteamLanguage): void {
    if (!this.state.busy) {
      this.#set({ language, short: null })
    }
  }
  stop(): void {
    this.#running?.abort()
  }

  /** What is here of the files in the chosen language. */
  get here(): number {
    const { unfinished, language } = this.state
    return unfinished?.language === language ? unfinished.done : 0
  }

  start(): Promise<void> {
    if (this.#running && !this.#running.signal.aborted) {
      return this.#last
    }
    const running = (this.#running = new AbortController())
    this.#set({ ...fresh, stage: this.state.stage ?? "offer", busy: true })
    return (this.#last = this.#run(running, this.#last))
  }

  /** Room and a place are looked at first, so that nobody signs in for nothing. */
  async #run(running: AbortController, before: Promise<void>): Promise<void> {
    const { language } = this.state
    const { signal } = running
    try {
      await before
      if (signal.aborted) {
        return
      }
      const need = gameSize - this.here
      const found = await room(this.#env)
      if (signal.aborted) {
        return
      }
      if (found && found.left < need) {
        return this.#set({ ...fresh, stage: "offer", short: { need, room: found.left } })
      }
      const place = await this.#service.place()
      if (signal.aborted) {
        return
      }
      if (place !== "free") {
        return this.#set({ ...fresh, stage: place === "full" ? "full" : "unreachable" })
      }
      this.#set({ ...fresh, stage: "code" })
      const download = await this.#service.download()
      signal.throwIfAborted()
      const { files } = await download(language, this.#events(language, signal), signal)
      await this.#noting
      // A note written at the last moment would speak of files that have moved.
      await this.#env.Cod2Fs.download.discard().catch(() => undefined)
      this.#set({ stage: null, unfinished: null, progress: null })
      this.finished?.(files)
    } catch (error) {
      await this.#ended(language, error, signal)
    } finally {
      if (this.#running === running) {
        this.#running = null
        if (this.state.busy) {
          this.#set({ busy: false })
        }
      }
    }
  }

  #events(language: SteamLanguage, signal: AbortSignal): DownloadEvents {
    // What was here is looked through file by file. Until it has all been seen, the earlier count stands.
    const before = this.here
    let since = 0
    let noted = 0
    return {
      code: ({ address }) => {
        if (!signal.aborted) {
          this.#set({ code: address })
        }
      },
      approved: () => {
        if (!signal.aborted) {
          this.#set({ approved: true })
        }
      },
      // After a stop only a sign-out that Steam didn't confirm is worth a word.
      signedOut: (signedOut) => {
        if (!signal.aborted || !signedOut) {
          this.#set({ signedOut })
        }
      },
      progress: ({ done: seen, total, fetched, file }) => {
        const done = Math.min(total, Math.max(seen, before))
        const now = Date.now()
        since ||= now
        const spent = (now - since) / 1000
        // The first pieces say little about the rest.
        const left = fetched > 0 && spent > 5 ? (spent * (total - done)) / fetched : null
        this.#set({ stage: "downloading", progress: { done, total, file, left } })
        if (now - noted < noteEvery) {
          return
        }
        noted = now
        this.#note({ language, done, total })
      },
    }
  }
  #note(note: SteamNote): void {
    this.#noting = this.#noting.then(() => this.#env.Cod2Fs.download.keepNote(note)).catch(() => undefined)
  }

  async #ended(language: SteamLanguage, error: unknown, signal: AbortSignal): Promise<void> {
    const { stage, progress } = this.state
    if (stage === "downloading" && progress) {
      const { done, total } = progress
      if (done > 0) {
        this.#note({ language, done, total })
      }
      await this.#noting
      const trouble = signal.aborted ? null : troubleOf(error)
      return this.#set({
        stage: "stopped",
        code: "",
        ...(done > 0 && { unfinished: { language, done, total } }),
        reason: trouble === "room" || trouble === "storage" ? trouble : null,
      })
    }
    // The player went back to another screen.
    if (signal.aborted) {
      return
    }
    const trouble = troubleOf(error)
    this.#set({
      code: "",
      stage: trouble === "stopped" || trouble === "room" || trouble === "storage" ? "unreachable" : trouble,
    })
  }

  /** A folder brought the files, so what came from Steam isn't needed. */
  async discard(): Promise<void> {
    await this.#noting
    await this.#env.Cod2Fs.download.discard().catch(() => undefined)
    this.#set({ unfinished: null })
  }
}
