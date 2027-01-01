import { utf8Bytes } from "./bytes.ts"
import { isPlayableName } from "./file-name.ts"
import { isObject, isJsonArray, member, parseJson } from "./json.ts"
import { mapKey } from "./maps.ts"
import type { RecordingAnswer, RecordingHeader } from "./recording-facts.ts"
import { readRecordingHeader } from "./recording-facts.ts"
import type { SavedFiles } from "./saved-files.ts"

// What the first message of each recording says, for the rows of the list. Each file is read once and remembered by
// name, size and date; a file that has gone is forgotten.

export interface RecordingFile {
  readonly name: string
  /** Milliseconds since 1970, as a File has it. */
  readonly modified: number
  readonly bytes: number
}

interface Known {
  readonly file: RecordingFile
  /** Null for a file that can't be read. It is not asked about again. */
  readonly header: RecordingHeader | null
}

export interface RecordingRowsOptions {
  readonly files: SavedFiles
  readonly path?: string
  /** Asks the program for the first message of one recording. Null when it gave no answer. */
  readonly read: (name: string) => Promise<RecordingAnswer | null>
  /** Rows learned something new. A long list says so a few times a second, not for each file. */
  readonly changed: () => void
}

const same = (left: RecordingFile, right: RecordingFile): boolean =>
  left.name === right.name && left.modified === right.modified && left.bytes === right.bytes

export class RecordingRows {
  readonly #options: RecordingRowsOptions
  readonly #path: string
  #known: Map<string, Known> | null = null
  /** Files without an answer. They are left alone until the page starts again. */
  readonly #unanswered = new Set<string>()
  #files: ReadonlyArray<RecordingFile> = []
  #reading: Promise<void> | null = null

  constructor(options: RecordingRowsOptions) {
    this.#options = options
    this.#path = options.path ?? "recording-headers.json"
  }

  /** Null for a file that isn't read yet and for one that can't be. */
  of(file: RecordingFile): RecordingHeader | null {
    const known = this.#known?.get(file.name)
    return known !== undefined && same(known.file, file) ? known.header : null
  }

  /** The list was read again. Files that aren't known are read one after the other while the list is already there. */
  update(files: ReadonlyArray<RecordingFile>): Promise<void> {
    this.#files = files
    this.#reading ??= this.#read().finally(() => {
      this.#reading = null
    })
    return this.#reading
  }

  async #read(): Promise<void> {
    if (this.#known === null) {
      this.#known = await this.#load()
      if (this.#files.some((file) => this.of(file) !== null)) {
        this.#options.changed()
      }
    }
    const known = this.#known
    let unsaved = this.#forget(known)
    let waiting = false
    let told = performance.now()
    for (let file = this.#next(known); file !== undefined; file = this.#next(known)) {
      const answer = await this.#options.read(file.name).catch(() => null)
      if (answer !== null && (answer.status === 0 || answer.status === 1)) {
        known.set(file.name, { file, header: readRecordingHeader(answer) })
        waiting = true
        unsaved++
      } else {
        this.#unanswered.add(JSON.stringify(file))
      }
      if (waiting && performance.now() - told > 200) {
        this.#options.changed()
        told = performance.now()
        waiting = false
      }
      if (unsaved >= 50) {
        await this.#save(known)
        unsaved = 0
      }
    }
    if (waiting) {
      this.#options.changed()
    }
    if (unsaved + this.#forget(known) > 0) {
      await this.#save(known)
    }
  }

  #next(known: ReadonlyMap<string, Known>): RecordingFile | undefined {
    return this.#files.find((file) => {
      const entry = known.get(file.name)
      return !(entry !== undefined && same(entry.file, file)) && !this.#unanswered.has(JSON.stringify(file))
    })
  }

  #forget(known: Map<string, Known>): number {
    const gone = [...known.values()].filter((entry) => !this.#files.some((file) => same(file, entry.file)))
    for (const { file } of gone) {
      known.delete(file.name)
    }
    return gone.length
  }

  async #load(): Promise<Map<string, Known>> {
    const known = new Map<string, Known>()
    try {
      const data = await this.#options.files.read(this.#path)
      const record = data && parseJson(data)
      const entries =
        member(record ?? undefined, "format") === 1 ? member(record ?? undefined, "entries") : null
      for (const entry of isJsonArray(entries) ? entries : []) {
        const [file, header] = [member(entry, "file"), member(entry, "header")]
        const [name, modified, bytes] = [
          member(file, "name"),
          member(file, "modified"),
          member(file, "bytes"),
        ]
        const [map, mode, server] = [member(header, "map"), member(header, "mode"), member(header, "server")]
        if (typeof name !== "string" || typeof modified !== "number" || typeof bytes !== "number") {
          continue
        }
        const complete =
          isObject(header) &&
          typeof map === "string" &&
          mapKey(map) !== null &&
          typeof mode === "string" &&
          typeof server === "string"
        if (complete || header === null) {
          known.set(name, {
            file: { name, modified, bytes },
            header: complete ? { map, mode, server } : null,
          })
        }
      }
    } catch {
      // Rows that can't be remembered are read again.
      known.clear()
    }
    return known
  }

  async #save(known: ReadonlyMap<string, Known>): Promise<void> {
    try {
      await this.#options.files.write(
        this.#path,
        utf8Bytes(JSON.stringify({ format: 1, entries: [...known.values()] }))
      )
    } catch {
      // They are read again at the next start.
    }
  }
}

/** The game's words for watching a recording, from a time in milliseconds after its start. Null for a name the game can't be given. */
export function watchArguments(name: string, time: number | null): ReadonlyArray<string> | null {
  if (!isPlayableName(name)) {
    return null
  }
  return ["+demo", name, ...(time !== null && Number.isSafeInteger(time) && time > 0 ? [String(time)] : [])]
}
