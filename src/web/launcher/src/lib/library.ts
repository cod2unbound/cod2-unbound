import { mapInName, mediaFolders, isMedia, mediaSize } from "../core/media.ts"
import type { MediaKind } from "../core/media.ts"
import { readMatches } from "../core/matches.ts"
import type { MatchSummary } from "../core/matches.ts"
import { readRecording } from "../core/recording-facts.ts"
import type { RecordingAnswer, RecordingHeader, RecordingReading } from "../core/recording-facts.ts"
import { recordingPage } from "../core/recording-page.ts"
import type { RecordingPage, WeaponNames } from "../core/recording-page.ts"
import { RecordingRows } from "../core/recording-rows.ts"
import type { RecordingFile } from "../core/recording-rows.ts"
import type { SavedFiles } from "../core/saved-files.ts"

// The recordings, screenshots and match summaries that the game saved in this browser, and the recording that is open.

export interface LibraryFiles extends SavedFiles {
  readonly gameIsRunning: boolean
  open(path: string): Promise<readonly File[]>
}

export interface LibraryReader {
  read(file: File, headerOnly?: boolean): Promise<RecordingAnswer | null>
  close(): void
}

export interface LibraryItem {
  readonly name: string
  readonly file: File
  readonly size: string
  /** The map its name speaks of. */
  readonly mapHint: string | null
}

/** loading and unavailable are about the reader; the others are what it said about the file. */
export type OpenReading = { readonly state: "loading" | "unavailable"; readonly version: "" } | Pick<RecordingReading, "state" | "version">

export interface OpenRecording {
  readonly file: File
  readonly reading: OpenReading
  readonly page: RecordingPage | null
}

export interface LibraryState {
  readonly status: "loading" | "ready" | "failed"
  readonly demos: readonly LibraryItem[]
  readonly screenshots: readonly LibraryItem[]
  readonly matches: readonly MatchSummary[]
  readonly recording: OpenRecording | null
}

export interface LibraryOptions {
  readonly files: LibraryFiles
  /** A reader for the rows of the list, and one for the page of a recording, so neither waits for the other. */
  readonly newReader: () => LibraryReader
  readonly weapons: WeaponNames
}

const historyFolder = "main/stats"
const historyFile = "matches.jsonl"

const identity = ({ name, lastModified, size }: File): RecordingFile => ({ name, modified: lastModified, bytes: size })
const same = (left: File, right: File): boolean =>
  left.name === right.name && left.lastModified === right.lastModified && left.size === right.size

const item = (file: File): LibraryItem => ({ name: file.name, file, size: mediaSize(file.size), mapHint: mapInName(file.name) })
const newestFirst = (left: File, right: File): number => right.lastModified - left.lastModified || (left.name < right.name ? -1 : 1)

/** "10 Nov 21:14" */
export function stamp(time: number): string {
  const date = new Date(time)
  const day = date.toLocaleDateString("en-GB", { day: "2-digit", month: "short" })
  return `${day} ${date.toLocaleTimeString("en-GB", { hour: "2-digit", minute: "2-digit" })}`
}

export const totalSize = (items: readonly LibraryItem[]): string => mediaSize(items.reduce((sum, { file }) => sum + file.size, 0))

export class Library {
  readonly #options: LibraryOptions
  readonly #rows: RecordingRows
  readonly #listeners = new Set<() => void>()
  readonly #rowReader: LibraryReader
  #pageReader: LibraryReader
  #loading: Promise<void> | null = null
  state: LibraryState = { status: "loading", demos: [], screenshots: [], matches: [], recording: null }

  constructor(options: LibraryOptions) {
    this.#options = options
    this.#rowReader = options.newReader()
    this.#pageReader = options.newReader()
    const { files } = options
    this.#rows = new RecordingRows({
      // What the rows remember is written between two visits of the game, like everything else in its folder.
      files: { exclusive: run => files.exclusive(run), read: path => files.read(path), remove: path => files.remove(path),
        write: (path, data) => files.exclusive(() => files.write(path, data)) },
      read: async name => {
        const file = this.state.demos.find(demo => demo.name === name)?.file
        return file ? this.#rowReader.read(file, true) : null
      },
      changed: () => this.#set({}),
    })
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  /** What a recording's first message says, once it has been read. */
  header({ file }: Pick<LibraryItem, "file">): RecordingHeader | null {
    return this.#rows.of(identity(file))
  }

  /** Reads the lists again. */
  load(): Promise<void> {
    this.#loading ??= this.#load().finally(() => {
      this.#loading = null
    })
    return this.#loading
  }

  async #load(): Promise<void> {
    const { files } = this.#options
    // A file that is still the same stays the same item, so the page draws its picture once.
    const kept = [...this.state.demos, ...this.state.screenshots]
    const list = async (kind: MediaKind): Promise<readonly LibraryItem[]> =>
      (await files.open(mediaFolders[kind])).filter(({ name }) => isMedia(name, kind)).toSorted(newestFirst)
        .map(file => kept.find(old => same(old.file, file)) ?? item(file))
    try {
      const lists = await files.exclusive(async () => {
        const history = (await files.open(historyFolder)).find(({ name }) => name === historyFile)
        return { demos: await list("demo"), screenshots: await list("screenshot"), matches: history ? await readMatches(history) : [] }
      })
      this.#set({ status: "ready", ...lists })
    } catch {
      this.#set({ status: this.state.status === "ready" ? "ready" : "failed" })
      return
    }
    void this.#rows.update(this.state.demos.map(({ file }) => identity(file)))
  }

  /** Reads one recording for its page. The page that is there stays when the file is still the same. */
  async openRecording(name: string): Promise<void> {
    const file = this.state.demos.find(demo => demo.name === name)?.file
    if (!file) {
      this.closeRecording()
      return
    }
    const { recording } = this.state
    if (recording && same(recording.file, file) && recording.reading.state !== "unavailable") return
    if (recording?.reading.state === "unavailable") this.#pageReader = this.#options.newReader()
    const loading: OpenRecording = { file, reading: { state: "loading", version: "" }, page: null }
    this.#set({ recording: loading })
    const read = await this.#read(file)
    if (this.state.recording === loading) this.#set({ recording: { file, ...read } })
  }

  async #read(file: File): Promise<Pick<OpenRecording, "reading" | "page">> {
    let answer: RecordingAnswer | null
    try {
      answer = await this.#pageReader.read(file)
    } catch {
      return { reading: { state: "unavailable", version: "" }, page: null }
    }
    const { state, version, facts } = readRecording(answer)
    return { reading: { state, version }, page: facts && recordingPage(facts, this.#options.weapons, state !== "tooLong") }
  }

  closeRecording(): void {
    if (!this.state.recording) return
    if (this.state.recording.reading.state === "loading") this.#pageReader.close()
    this.#set({ recording: null })
  }

  #set(change: Partial<LibraryState>): void {
    this.state = { ...this.state, ...change }
    for (const listener of this.#listeners) listener()
  }
}
