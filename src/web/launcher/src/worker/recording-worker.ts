import { readerFolder } from "../lib/recording-reader.ts"
import type { NoReader, ReaderReply, ReaderRequest } from "../lib/recording-reader.ts"

// Runs the program that reads recordings (tools/demofacts) or the one that draws a map from above (tools/mapplan), built
// for the browser as demofacts.js and mapplan.js with their .wasm files, once for each request. Every run has a memory of
// its own, so one file can leave nothing behind for the next.

interface Program {
  callMain(words: ReadonlyArray<string>): number
  readonly FS: {
    mkdir(path: string): void
    mount(type: Program["WORKERFS"], options: { readonly files: ReadonlyArray<File> }, path: string): void
  }
  /** Reads from the File itself, piece by piece. */
  readonly WORKERFS: object
}

interface ProgramOptions {
  readonly noInitialRun: true
  readonly print: (line: string) => void
  readonly printErr: (line: string) => void
}

type Start = (options: ProgramOptions) => Promise<Program>

declare function importScripts(...scripts: ReadonlyArray<string>): void
declare const demofacts: Start
declare const mapplan: Start

const loaded = new Set<ReaderRequest["program"]>()

async function start(name: ReaderRequest["program"], options: ProgramOptions): Promise<Program | NoReader> {
  const script = new URL(`${name}.js`, location.href)
  try {
    if (!loaded.has(name)) {
      importScripts(script.href)
    }
    loaded.add(name)
    return await (name === "demofacts" ? demofacts : mapplan)(options)
  } catch {
    return whyNot(script)
  }
}

/** A site without the program answers that it has no such file. */
async function whyNot(script: URL): Promise<NoReader> {
  try {
    const { status } = await fetch(script, { method: "HEAD" })
    return status === 404 ? "missing" : "notLoaded"
  } catch {
    return "notLoaded"
  }
}

async function run({ program, files, words }: ReaderRequest): Promise<ReaderReply> {
  const lines: Array<string> = []
  const started = await start(program, {
    noInitialRun: true,
    print: (line) => lines.push(line),
    printErr: () => undefined,
  })
  if (typeof started === "string") {
    return started
  }
  started.FS.mkdir(readerFolder)
  started.FS.mount(started.WORKERFS, { files }, readerFolder)
  const status = started.callMain(words)
  return { output: new TextEncoder().encode(lines.join("\n")), status }
}

addEventListener("message", ({ data }: MessageEvent<ReaderRequest>) => {
  // A program that breaks down becomes an error of this worker, which the page answers by ending it.
  void run(data).then(
    (reply) => postMessage(reply),
    (error: unknown) => reportError(error)
  )
})
