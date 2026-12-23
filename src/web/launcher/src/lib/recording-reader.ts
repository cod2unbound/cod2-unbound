import type { RecordingAnswer } from "../core/recording-facts.ts"
import { recordingAnswerLimits } from "../core/recording-facts.ts"

// Asks the reader of recordings about one file. It runs in a worker of its own, so a long or damaged recording never
// holds the page up, and the worker is ended when it takes too long.

export interface ReaderRequest {
  readonly file: File
  /** Only the first message, for a row of the list. */
  readonly headerOnly: boolean
}

/** Null when the reader itself could not be loaded, which says nothing about the recording. */
export type ReaderReply = RecordingAnswer | null

/** The reader could not be loaded. */
export class ReaderUnavailable extends Error {}

export type ReaderWorker = Pick<Worker, "postMessage" | "terminate" | "addEventListener">

const startWorker = (): ReaderWorker => new Worker(new URL("../worker/recording-worker.ts", import.meta.url))

/** One recording at a time. */
export class RecordingReader {
  readonly #start: () => ReaderWorker
  readonly #seconds: number
  #worker: ReaderWorker | null = null
  #stop: (() => void) | null = null
  #unavailable = false

  constructor(start = startWorker, seconds: number = recordingAnswerLimits.seconds) {
    this.#start = start
    this.#seconds = seconds
  }

  /** Null when there was no answer: the reader took too long, broke down or was stopped. */
  read(file: File, headerOnly = false): Promise<RecordingAnswer | null> {
    if (this.#unavailable) return Promise.reject(new ReaderUnavailable())
    this.close()
    const worker = this.#worker ??= this.#start()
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
      worker.addEventListener("message", ({ data }: MessageEvent<ReaderReply>) => {
        finish()
        if (data === null) {
          this.#unavailable = true
          this.#worker = null
          worker.terminate()
          reject(new ReaderUnavailable())
        } else {
          resolve(data.output.length <= recordingAnswerLimits.bytes ? data : null)
        }
      }, { signal: answered.signal })
      worker.addEventListener("error", event => {
        // The browser's own report of the error could name the player's file.
        event.preventDefault()
        fail()
      }, { signal: answered.signal })
      const request: ReaderRequest = { file, headerOnly }
      worker.postMessage(request)
    })
  }

  /** Stops a reading that is still going on. */
  close(): void {
    this.#stop?.()
  }
}
