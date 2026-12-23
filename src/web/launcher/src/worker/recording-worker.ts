import type { NoReader, ReaderReply, ReaderRequest } from "../lib/recording-reader.ts"

// Runs the program that reads recordings (tools/demofacts, built for the browser as demofacts.js and demofacts.wasm)
// once for each request. Every run has a memory of its own, so one recording can leave nothing behind for the next.

interface Program {
  callMain(words: readonly string[]): number
  readonly FS: {
    mkdir(path: string): void
    mount(type: object, options: { readonly files: readonly File[] }, path: string): void
  }
  /** Reads from the File itself, piece by piece. */
  readonly WORKERFS: object
}

interface ProgramOptions {
  readonly noInitialRun: true
  readonly print: (line: string) => void
  readonly printErr: (line: string) => void
}

declare function importScripts(...scripts: readonly string[]): void
declare const demofacts: (options: ProgramOptions) => Promise<Program>

const program = new URL("demofacts.js", location.href)
let loaded = false

async function start(options: ProgramOptions): Promise<Program | NoReader> {
  try {
    if (!loaded) importScripts(program.href)
    loaded = true
    return await demofacts(options)
  } catch {
    return whyNot()
  }
}

/** A site without the reader answers that it has no such file. */
async function whyNot(): Promise<NoReader> {
  try {
    const { status } = await fetch(program, { method: "HEAD" })
    return status === 404 ? "missing" : "notLoaded"
  } catch {
    return "notLoaded"
  }
}

async function run({ file, headerOnly }: ReaderRequest): Promise<ReaderReply> {
  const lines: string[] = []
  const reader = await start({ noInitialRun: true, print: line => lines.push(line), printErr: () => undefined })
  if (typeof reader === "string") return reader
  reader.FS.mkdir("/recording")
  // Under a name of ours: the player's name for the file never reaches the program.
  reader.FS.mount(reader.WORKERFS, { files: [new File([file], "recording.dm_1")] }, "/recording")
  const status = reader.callMain([...(headerOnly ? ["--header"] : []), "/recording/recording.dm_1"])
  return { output: new TextEncoder().encode(lines.join("\n")), status }
}

addEventListener("message", ({ data }: MessageEvent<ReaderRequest>) => {
  // A program that breaks down becomes an error of this worker, which the page answers by ending it.
  void run(data).then(reply => postMessage(reply), (error: unknown) => reportError(error))
})
