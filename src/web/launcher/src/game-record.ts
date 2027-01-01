import { crashName, crashText } from "./lib/crash-text.ts"
import type { RecordRequest } from "./worker/game-record-worker.ts"

// The game page loads this when the launcher started the game. It keeps the last game's log, and tells the launcher how
// the game ended. Nothing here may hold the game up or stop it: without storage there is simply no record.

/** For the launcher: how the last game of this tab ended, and when. */
export interface GameEnd {
  readonly how: "closed normally" | "crashed"
  readonly at: number
}
/** For the launcher: a report that may be sent, because sending was on when the game stopped. */
export interface CrashNote {
  readonly name: string
  readonly at: number
  readonly extended: boolean
}

const pause = 400
/** How long leaving waits for the last lines. */
const patience = 1500

export class GameRecord {
  readonly #scope: string
  #waiting: Array<string> = []
  #worker: Worker | null = null
  #timer = 0
  #over = false
  /** What the worker hasn't answered yet, and who waits for the last answer. */
  #asked = 0
  #written: (() => void) | null = null

  constructor(scope: string) {
    this.#scope = scope
  }

  /** The player's saved files belong to this page now, so the log of the game before may go. */
  open(): void {
    const worker = (this.#worker = new Worker(new URL("./worker/game-record-worker.ts", import.meta.url)))
    // The browser's own report of the error would end up in the log it can't write.
    worker.addEventListener("error", (event) => event.preventDefault())
    worker.addEventListener("message", () => {
      if (--this.#asked === 0) {
        this.#written?.()
      }
    })
    this.#flush()
  }

  line(text: string): void {
    // Until the player's files are there the lines only wait, and not without end.
    if (this.#over || (this.#worker === null && this.#waiting.length >= 5000)) {
      return
    }
    this.#waiting.push(text)
    if (this.#worker !== null) {
      this.#timer ||= window.setTimeout(() => this.#flush(), pause)
    }
  }

  /** What the game kept of its last minute, at an error or after a crash. It stays in this browser. */
  minute(text: string): void {
    if (!this.#over && text !== "") {
      this.#ask({
        minute: { name: `last-minute-${new Date().toISOString().replaceAll(":", "-")}.log`, text },
      })
    }
  }

  /** The game stopped by itself. */
  stopped(reason: unknown, extended: boolean, minute = ""): void {
    if (this.#over) {
      return
    }
    this.minute(minute)
    const now = new Date()
    this.#end("crashed", now)
    const name = crashName(now)
    this.#ask({ crash: { name, text: crashText(reason, extended, now) } })
    this.#ask({ close: true })
    try {
      const { page } = JSON.parse(localStorage.getItem(`${this.#scope}preferences`) ?? "{}") as {
        readonly page?: { readonly crashReports?: unknown }
      }
      const note: CrashNote = { name, at: now.getTime(), extended }
      if (page?.crashReports === "yes") {
        localStorage.setItem(`${this.#scope}crash`, JSON.stringify(note))
      }
    } catch {
      /* The report stays in this browser. */
    }
  }

  /** The player quit. Resolves when the last lines are written, or after a moment. */
  async closed(): Promise<void> {
    if (this.#over) {
      return
    }
    this.#end("closed normally", new Date())
    if (this.#worker === null) {
      return
    }
    await new Promise<void>((resolve) => {
      setTimeout(resolve, patience)
      this.#written = resolve
      this.#ask({ close: true })
    })
  }

  #ask(request: RecordRequest): void {
    this.#asked++
    this.#worker?.postMessage(request)
  }

  #flush(): void {
    clearTimeout(this.#timer)
    this.#timer = 0
    if (this.#worker !== null && this.#waiting.length > 0) {
      this.#ask({ lines: this.#waiting.splice(0) })
    }
  }

  #end(how: GameEnd["how"], now: Date): void {
    this.#flush()
    this.#over = true
    const end: GameEnd = { how, at: now.getTime() }
    try {
      sessionStorage.setItem(`${this.#scope}ended`, JSON.stringify(end))
    } catch {
      /* Only the count is lost. */
    }
  }
}

globalThis.CoD2GameRecord = GameRecord
