import type { RecordingAnswer } from "../core/recording-facts.ts"
import { recordingAnswerLimits } from "../core/recording-facts.ts"

// Asks the reader of recordings about one file. It runs in a worker of its own, so a long or damaged recording never
// holds the page up, and the worker is ended when it takes too long.

export interface ReaderRequest {
  /** The one that reads recordings, or the one that draws a map from above. */
  readonly program: "demofacts" | "mapplan"
  /** What the program finds in `readerFolder`, under these names. */
  readonly files: ReadonlyArray<File>
  readonly words: ReadonlyArray<string>
}

export const readerFolder = "/files"

/** Why there is no reader: this site has none, or it did not load. Neither says anything about the recording. */
export type NoReader = "missing" | "notLoaded"
export type ReaderReply = RecordingAnswer | NoReader

export class ReaderUnavailableError extends Error {
  readonly reason: NoReader

  constructor(reason: NoReader) {
    super("The reader of recordings is not there.")
    this.reason = reason
  }
}

export type ReaderWorker = Pick<Worker, "postMessage" | "terminate" | "addEventListener">

const startWorker = (): ReaderWorker => new Worker(new URL("../worker/recording-worker.ts", import.meta.url))

/** Under a name of ours: the player's name for the file never reaches the program. */
const aboutRecording = (file: File, words: ReadonlyArray<string>): ReaderRequest => ({
  program: "demofacts",
  files: [new File([file], "recording.dm_1")],
  words: [...words, `${readerFolder}/recording.dm_1`],
})

/** One question at a time. */
export class RecordingReader {
  readonly #start: () => ReaderWorker
  readonly #seconds: number
  #worker: ReaderWorker | null = null
  #stop: (() => void) | null = null
  #unavailable: NoReader | null = null

  constructor(start = startWorker, seconds: number = recordingAnswerLimits.seconds) {
    this.#start = start
    this.#seconds = seconds
  }

  /** Null when there was no answer: the reader took too long, broke down or was stopped. `headerOnly` is for a row of the list. */
  read(file: File, headerOnly = false): Promise<RecordingAnswer | null> {
    return this.#ask(aboutRecording(file, headerOnly ? ["--header"] : []))
  }

  /** Where everyone was. */
  places(file: File): Promise<RecordingAnswer | null> {
    return this.#ask(aboutRecording(file, ["--places"]))
  }

  /** A map from above. The archives come in the order they are searched in. */
  plan(map: string, archives: ReadonlyArray<File>): Promise<RecordingAnswer | null> {
    const files = archives.map((archive, index) => new File([archive], `${index}.iwd`))
    return this.#ask({
      program: "mapplan",
      files,
      words: [map, ...files.map(({ name }) => `${readerFolder}/${name}`)],
    })
  }

  #ask(request: ReaderRequest): Promise<RecordingAnswer | null> {
    if (this.#unavailable) {
      return Promise.reject(new ReaderUnavailableError(this.#unavailable))
    }
    this.close()
    const worker = (this.#worker ??= this.#start())
    return new Promise((resolve, reject) => {
      const answered = new AbortController()
      const finish = (): void => {
        answered.abort()
        clearTimeout(timer)
        this.#stop = null
      }
      const fail = (): void => {
        finish()
        this.#worker = null
        worker.terminate()
        resolve(null)
      }
      const timer = setTimeout(fail, this.#seconds * 1000)
      this.#stop = fail
      worker.addEventListener(
        "message",
        ({ data }: MessageEvent<ReaderReply>) => {
          finish()
          if (typeof data === "string") {
            this.#unavailable = data
            this.#worker = null
            worker.terminate()
            reject(new ReaderUnavailableError(data))
          } else {
            resolve(data.output.length <= recordingAnswerLimits.bytes ? data : null)
          }
        },
        { signal: answered.signal }
      )
      worker.addEventListener(
        "error",
        (event) => {
          // The browser's own report of the error could name the player's file.
          event.preventDefault()
          fail()
        },
        { signal: answered.signal }
      )
      worker.postMessage(request)
    })
  }

  /** Stops a reading that is still going on. */
  close(): void {
    this.#stop?.()
  }
}

export { ReaderUnavailableError as ReaderUnavailable }
