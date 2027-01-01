import { isPlayableName, playableAlias } from "../core/file-name.ts"
import { mapInName, mediaFolders, isMedia, mediaSize, renamedMedia, watchedCopy } from "../core/media.ts"
import { readMatches } from "../core/matches.ts"
import type { MatchSummary } from "../core/matches.ts"
import { readRecording } from "../core/recording-facts.ts"
import type {
  RecordingAnswer,
  RecordingFacts,
  RecordingHeader,
  RecordingReading,
} from "../core/recording-facts.ts"
import { cleanName } from "../core/recording-text.ts"
import { exportText } from "../core/recording-export.ts"
import type { ExportKind } from "../core/recording-export.ts"
import { recordingPage } from "../core/recording-page.ts"
import type { RecordingPage, WeaponNames } from "../core/recording-page.ts"
import { readPlaces } from "../core/recording-places.ts"
import type { MapPlan, PartPlaces } from "../core/recording-places.ts"
import { RecordingRows } from "../core/recording-rows.ts"
import type { RecordingFile } from "../core/recording-rows.ts"
import type { SavedFiles } from "../core/saved-files.ts"
import { ConfigProfileError } from "../core/profile.ts"
import { ReaderUnavailableError } from "./recording-reader.ts"
import type { NoReader } from "./recording-reader.ts"
import type { WatchedRecording } from "./env.ts"
import { siteEstimate } from "./storage-estimate.ts"
import { StorageError } from "./storage-words.ts"

// The recordings, screenshots and match summaries that the game saved in this browser, and the recording that is open.

export interface LibraryFiles extends SavedFiles {
  readonly gameIsRunning: boolean
  open(path: string): Promise<ReadonlyArray<File>>
  write(path: string, data: Uint8Array | Blob): Promise<void>
  rename(folder: string, name: string, newName: string): Promise<void>
}

export interface LibraryReader {
  read(file: File, headerOnly?: boolean): Promise<RecordingAnswer | null>
  places(file: File): Promise<RecordingAnswer | null>
  close(): void
}

export interface LibraryItem {
  readonly kind: "demo" | "screenshot"
  readonly name: string
  readonly file: File
  readonly size: string
  /** The map its name speaks of. */
  readonly mapHint: string | null
}

/** loading, missing and notLoaded are about the reader; the others are what it said about the file. */
export type OpenReading =
  | { readonly state: "loading" | NoReader; readonly version: "" }
  | Pick<RecordingReading, "state" | "version">

/** The match from above: read when the player first asks for it. A map without a plan has no picture. */
export type OpenMap =
  | { readonly state: "reading" | "failed" }
  | {
      readonly state: "ready"
      readonly parts: ReadonlyArray<PartPlaces>
      /** By part. Missing while a map is still being drawn. */
      readonly plans: ReadonlyMap<number, MapPlan | null>
    }

export interface OpenRecording {
  readonly file: File
  readonly reading: OpenReading
  readonly page: RecordingPage | null
  /** What the page was made from. */
  readonly facts: RecordingFacts | null
  readonly map: OpenMap | null
  /** The page's numbers as a file. Null when there is nothing to save. */
  readonly saved: ((kind: ExportKind, includeChat?: boolean) => string) | null
}

/** What came of something the player asked for. It stays until it is closed or the next thing is asked for. */
export interface LibraryNote {
  readonly tone: "ok" | "bad"
  readonly text: string
  /** The recording whose page it is about, so it is still there when that page opens. */
  readonly about?: string
}

export interface LibraryState {
  readonly status: "loading" | "ready" | "failed"
  readonly demos: ReadonlyArray<LibraryItem>
  readonly screenshots: ReadonlyArray<LibraryItem>
  readonly matches: ReadonlyArray<MatchSummary>
  readonly recording: OpenRecording | null
  readonly notes: ReadonlyArray<LibraryNote>
  /** Bytes this browser still has for the site. Null when it doesn't say. */
  readonly room: number | null
}

export interface LibraryOptions {
  readonly files: LibraryFiles
  /** A reader for the rows of the list, and one for the page of a recording, so neither waits for the other. */
  readonly newReader: () => LibraryReader
  /** Draws a map from above, by the name its server gave. */
  readonly planOf?: (map: string) => Promise<MapPlan | null>
  readonly weapons: WeaponNames
  readonly storage?: Pick<StorageManager, "estimate">
}

const nothing = { page: null, facts: null, map: null, saved: null }
const historyFolder = "main/stats"
const historyFile = "matches.jsonl"

const identity = ({ name, lastModified, size }: File): RecordingFile => ({
  name,
  modified: lastModified,
  bytes: size,
})
const same = (left: File, right: File): boolean =>
  left.name === right.name && left.lastModified === right.lastModified && left.size === right.size

const item = (file: File, kind: LibraryItem["kind"]): LibraryItem => ({
  kind,
  name: file.name,
  file,
  size: mediaSize(file.size),
  mapHint: mapInName(file.name),
})
const newestFirst = (left: File, right: File): number =>
  right.lastModified - left.lastModified || (left.name < right.name ? -1 : 1)

/** The game finds a file whatever the case of its letters. */
const sameName = (left: string, right: string): boolean => left.toLowerCase() === right.toLowerCase()

async function sameContent(left: Blob, right: Blob): Promise<boolean> {
  if (left.size !== right.size) {
    return false
  }
  const piece = 4 * 1024 * 1024
  for (let start = 0; start < left.size; start += piece) {
    const [one, other] = await Promise.all(
      [left, right].map(async (blob) => new Uint8Array(await blob.slice(start, start + piece).arrayBuffer()))
    )
    if (one.some((byte, index) => byte !== other[index])) {
      return false
    }
  }
  return true
}

const whyNot = (error: unknown): string =>
  error instanceof ConfigProfileError && error.failure === "gameRunning"
    ? "Close the game in the other tab, then try again."
    : error instanceof StorageError
      ? error.message
      : "Try again."

/** "a, b and c"; more than three are only counted. */
const listed = (names: ReadonlyArray<string>): string =>
  names.length > 3 ? `${names.length} recordings` : new Intl.ListFormat("en-GB").format(names)

/** What a recording that comes to nearly all the room left would need. A long match can take 20 MB. */
const littleRoom = 50_000_000
export const isNearlyFull = (room: number | null): room is number => room !== null && room < littleRoom

/** Whether the game can be told to play this file by its own name. */
const isPlayable = (name: string): boolean =>
  isPlayableName(name) && !name.startsWith(".") && name.length <= 245

/** "10 Nov 21:14" */
export function stamp(time: number): string {
  const date = new Date(time)
  const day = date.toLocaleDateString("en-GB", { day: "2-digit", month: "short" })
  return `${day} ${date.toLocaleTimeString("en-GB", { hour: "2-digit", minute: "2-digit" })}`
}

export const totalSize = (items: ReadonlyArray<LibraryItem>): string =>
  mediaSize(items.reduce((sum, { file }) => sum + file.size, 0))

const refused = (problem: string) => ({ name: null, problem })

export class Library {
  readonly #options: LibraryOptions
  readonly #rows: RecordingRows
  readonly #listeners = new Set<() => void>()
  readonly #rowReader: LibraryReader
  #pageReader: LibraryReader
  #loading: Promise<void> | null = null
  state: LibraryState = {
    status: "loading",
    demos: [],
    screenshots: [],
    matches: [],
    recording: null,
    notes: [],
    room: null,
  }

  constructor(options: LibraryOptions) {
    this.#options = options
    this.#rowReader = options.newReader()
    this.#pageReader = options.newReader()
    const { files } = options
    this.#rows = new RecordingRows({
      // What the rows remember is written between two visits of the game, like everything else in its folder.
      files: {
        exclusive: (run) => files.exclusive(run),
        read: (path) => files.read(path),
        remove: (path) => files.remove(path),
        write: (path, data) => files.exclusive(() => files.write(path, data)),
      },
      read: async (name) => {
        const file = this.state.demos.find((demo) => demo.name === name)?.file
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

  /** Reads the lists after a change. A reading that began before it doesn't count. */
  async #reload(): Promise<void> {
    await this.#loading
    await this.load()
  }

  async #load(): Promise<void> {
    const { files } = this.#options
    // A file that is still the same stays the same item, so the page draws its picture once.
    const kept = [...this.state.demos, ...this.state.screenshots]
    const list = async (kind: LibraryItem["kind"]): Promise<ReadonlyArray<LibraryItem>> =>
      (await files.open(mediaFolders[kind]))
        .filter(({ name }) => isMedia(name, kind))
        .toSorted(newestFirst)
        .map((file) => kept.find((old) => same(old.file, file)) ?? item(file, kind))
    try {
      const lists = await files.exclusive(async () => {
        const history = (await files.open(historyFolder)).find(({ name }) => name === historyFile)
        return {
          demos: await list("demo"),
          screenshots: await list("screenshot"),
          matches: history ? await readMatches(history) : [],
        }
      })
      this.#set({ status: "ready", ...lists, room: await this.#room() })
    } catch {
      this.#set({ status: this.state.status === "ready" ? "ready" : "failed" })
      return
    }
    void this.#rows.update(this.state.demos.map(({ file }) => identity(file)))
  }

  /** Reads one recording for its page. The page that is there stays when the file is still the same. */
  async openRecording(name: string): Promise<void> {
    const file = this.state.demos.find((demo) => demo.name === name)?.file
    if (!file) {
      this.closeRecording()
      return
    }
    const { recording } = this.state
    if (recording && same(recording.file, file) && recording.reading.state !== "notLoaded") {
      return
    }
    if (recording?.reading.state === "notLoaded") {
      this.#pageReader = this.#options.newReader()
    }
    const loading: OpenRecording = { file, reading: { state: "loading", version: "" }, ...nothing }
    this.#set({ recording: loading })
    const read = await this.#read(file)
    if (this.state.recording === loading) {
      this.#set({ recording: { file, ...read } })
    }
  }

  async #read(file: File): Promise<Omit<OpenRecording, "file">> {
    let answer: RecordingAnswer | null
    try {
      answer = await this.#pageReader.read(file)
    } catch (error) {
      if (!(error instanceof ReaderUnavailableError)) {
        throw error
      }
      return { reading: { state: error.reason, version: "" }, ...nothing }
    }
    const { state, version, facts } = readRecording(answer)
    const page = facts && recordingPage(facts, this.#options.weapons, state !== "tooLong")
    return {
      reading: { state, version },
      page,
      facts,
      map: null,
      saved:
        page && ((kind, includeChat) => exportText(kind, { state, facts }, page, file.name, includeChat)),
    }
  }

  /** Reads where everyone was, once for the open recording, and draws its maps. */
  async openMap(): Promise<void> {
    const { recording } = this.state
    if (!recording?.facts || (recording.map !== null && recording.map.state !== "failed")) {
      return
    }
    const { file, facts } = recording
    const isOpen = (): boolean => this.state.recording?.file === file
    const show = (map: OpenMap): void => {
      if (this.state.recording && isOpen()) {
        this.#set({ recording: { ...this.state.recording, map } })
      }
    }
    show({ state: "reading" })
    const parts = await this.#pageReader.places(file).then(
      (answer) => readPlaces(answer, facts.parts),
      () => null
    )
    if (!isOpen()) {
      return
    }
    if (parts === null) {
      show({ state: "failed" })
      return
    }
    const plans = new Map<number, MapPlan | null>()
    show({ state: "ready", parts, plans: new Map(plans) })
    for (const [part, { map }] of facts.parts.entries()) {
      const plan = (await this.#options.planOf?.(map).catch(() => null)) ?? null
      if (!isOpen()) {
        return
      }
      plans.set(part, plan)
      show({ state: "ready", parts, plans: new Map(plans) })
    }
  }

  closeRecording(): void {
    if (!this.state.recording) {
      return
    }
    if (this.state.recording.reading.state === "loading" || this.state.recording.map?.state === "reading") {
      this.#pageReader.close()
    }
    this.#set({ recording: null })
  }

  /** Asks now, because a game may have started in another tab since the lists were read. */
  async gameRuns(): Promise<boolean> {
    const { files } = this.#options
    await files.exclusive(async () => {})
    return files.gameIsRunning
  }

  /**
   * Makes a recording ready for the game. One whose name the game can't be given is watched from a copy in a place of
   * its own, which goes when the game is over. Answers what to start, or null when it can't be, and says why.
   */
  async prepare({ name, file }: LibraryItem, time: number): Promise<WatchedRecording | null> {
    if (isPlayable(name)) {
      return { name, time, copied: false }
    }
    const { files } = this.#options
    try {
      const problem = await files.exclusive(async () => {
        await files.remove(watchedCopy)
        const room = await this.#room()
        if (room !== null && file.size > room) {
          return `This recording can’t be watched. The game needs a copy of ${mediaSize(file.size)}, and this browser has ${room > 0 ? mediaSize(room) : "no room"} left for this site.`
        }
        try {
          await files.write(watchedCopy, file)
        } catch (error) {
          if (!files.gameIsRunning) {
            await files.remove(watchedCopy)
          }
          throw error
        }
        return null
      })
      if (problem === null) {
        return { name, time, copied: true }
      }
      this.note(problem)
    } catch (error) {
      this.note(`This recording couldn’t be prepared for the game. ${whyNot(error)}`)
    }
    return null
  }

  dismiss(): void {
    this.#set({ notes: [] })
  }

  /** The player went to another list, or to a recording's page. What was said before belongs to the place they left. */
  moved(recording: string | null): void {
    const notes = this.state.notes.filter(({ about }) => about !== undefined && about === recording)
    if (notes.length !== this.state.notes.length) {
      this.#set({ notes })
    }
  }

  /** Copies recordings of the player's own into the Library, each under a name that the game can play. */
  async add(files: ReadonlyArray<File>): Promise<ReadonlyArray<string>> {
    const added: Array<string> = []
    const problems: Array<string> = []
    for (const file of files) {
      const outcome = await this.#addOne(file)
      if (outcome.name === null) {
        problems.push(outcome.problem)
      } else {
        added.push(outcome.name)
      }
    }
    await this.#reload()
    this.#set({
      notes: [
        ...problems.map((text): LibraryNote => ({ tone: "bad", text })),
        ...(added.length > 0
          ? [{ tone: "ok" as const, text: `Added ${listed(added)}. Your own files stay where they are.` }]
          : []),
      ],
    })
    return added
  }

  async #addOne(
    file: File
  ): Promise<{ readonly name: string } | { readonly name: null; readonly problem: string }> {
    const shown = cleanName(file.name, 200)

    const stem = /^(.+)\.dm_1$/is.exec(file.name)?.[1]
    if (stem === undefined) {
      return refused(`${shown} isn’t a Call of Duty 2 recording. A recording’s name ends in .dm_1.`)
    }
    const { files } = this.#options
    const base = playableAlias(stem)
    try {
      return await files.exclusive(async () => {
        const there = await files.open(mediaFolders.demo)
        let name = `${base}.dm_1`
        for (let index = 2; ; index++) {
          const taken = there.find((old) => sameName(old.name, name))
          if (!taken) {
            break
          }
          if (await sameContent(taken, file)) {
            return { name: taken.name }
          }
          name = `${base}-${index}.dm_1`
        }
        const room = await this.#room()
        if (room !== null && file.size > room) {
          return refused(
            `${shown} wasn’t added. It needs ${mediaSize(file.size)}, and this browser has ${room > 0 ? mediaSize(room) : "no room"} left for this site.`
          )
        }
        try {
          await files.write(`${mediaFolders.demo}/${name}`, file)
        } catch (error) {
          // What a copy that failed leaves behind would look like a recording.
          if (!files.gameIsRunning) {
            await files.remove(`${mediaFolders.demo}/${name}`)
          }
          throw error
        }
        return { name }
      })
    } catch (error) {
      return refused(`${shown} wasn’t added. ${whyNot(error)}`)
    }
  }

  /** Answers why the recording can't have this name, or null when it has it now. */
  async rename(
    { name }: LibraryItem,
    typed: string
  ): Promise<
    { readonly name: string; readonly problem: null } | { readonly name: null; readonly problem: string }
  > {
    const renamed = renamedMedia(name, typed)
    if (renamed.name === null || renamed.name === name) {
      return renamed
    }
    const { files } = this.#options
    try {
      const taken = await files.exclusive(async () => {
        const there = await files.open(mediaFolders.demo)
        if (there.some((old) => old.name !== name && sameName(old.name, renamed.name))) {
          return true
        }
        await files.rename(mediaFolders.demo, name, renamed.name)
        return false
      })
      if (taken) {
        return { name: null, problem: "You already have a recording with this name. Choose another." }
      }
    } catch (error) {
      return { name: null, problem: `This recording couldn’t be renamed. ${whyNot(error)}` }
    }
    await this.#reload()
    this.#set({ notes: [{ tone: "ok", text: `Renamed to “${renamed.name}”.`, about: renamed.name }] })
    return renamed
  }

  /** Deletes them for good. Whether all of them are gone. */
  async remove(items: ReadonlyArray<LibraryItem>): Promise<boolean> {
    const { files } = this.#options
    let problem: string | null = null
    try {
      await files.exclusive(async () => {
        for (const { kind, name } of items) {
          await files.remove(`${mediaFolders[kind]}/${name}`)
        }
      })
    } catch (error) {
      problem = `${items.length === 1 ? "It wasn’t" : "Not all of them were"} deleted. ${whyNot(error)}`
    }
    await this.#reload()
    this.#set({ notes: problem === null ? [] : [{ tone: "bad", text: problem }] })
    return problem === null
  }

  note(text: string): void {
    this.#set({ notes: [{ tone: "bad", text }] })
  }

  /** What the browser still has for the site, as far as it says. */
  async #room(): Promise<number | null> {
    try {
      const { storage } = this.#options
      const { quota, usage } = storage ? await siteEstimate(storage) : {}
      return quota === undefined || usage === undefined ? null : Math.max(0, quota - usage)
    } catch {
      return null
    }
  }

  #set(change: Partial<LibraryState>): void {
    this.state = { ...this.state, ...change }
    for (const listener of this.#listeners) {
      listener()
    }
  }
}
