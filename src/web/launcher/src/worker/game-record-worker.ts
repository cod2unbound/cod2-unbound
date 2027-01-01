import { utf8Bytes } from "../core/bytes.ts"
import { filterLogLine } from "../core/log-filter.ts"
import {
  crashFiles,
  lastMinuteFiles,
  logFolder,
  logName,
  reportsKept,
  SessionLog,
} from "../lib/session-log.ts"

// Writes the record of a game beside the player's saved files while the game runs. A worker can append at once, so the
// last lines are there even when the page breaks down.

export type RecordRequest =
  | { readonly lines: ReadonlyArray<string> }
  | { readonly crash: { readonly name: string; readonly text: string } }
  | { readonly minute: { readonly name: string; readonly text: string } }
  | { readonly close: true }

async function folder(): Promise<FileSystemDirectoryHandle> {
  const home = await (await navigator.storage.getDirectory()).getDirectoryHandle("home", { create: true })
  return home.getDirectoryHandle(logFolder, { create: true })
}

/** The one writer of a file in this browser's storage. Not in every description of the web yet. */
interface Access {
  write(bytes: Uint8Array): number
  truncate(size: number): void
  flush(): void
  close(): void
}

async function open(place: FileSystemDirectoryHandle, name: string): Promise<Access> {
  const file = (await place.getFileHandle(name, { create: true })) as FileSystemFileHandle & {
    createSyncAccessHandle(): Promise<Access>
  }
  const access = await file.createSyncAccessHandle()
  access.truncate(0)
  return access
}

async function begin(): Promise<{
  readonly place: FileSystemDirectoryHandle
  readonly access: Access
  readonly log: SessionLog
}> {
  const place = await folder()
  const access = await open(place, logName)
  return { place, access, log: new SessionLog((bytes) => access.write(bytes)) }
}

async function keep(
  place: FileSystemDirectoryHandle,
  name: string,
  text: string,
  files: RegExp
): Promise<void> {
  const access = await open(place, name)
  access.write(
    utf8Bytes(
      text
        .split("\n")
        .map((line) => filterLogLine(line))
        .join("\n")
    )
  )
  access.close()
  const names: Array<string> = []
  for await (const kept of place.keys()) {
    if (files.test(kept)) {
      names.push(kept)
    }
  }
  for (const old of names.toSorted().slice(0, -reportsKept)) {
    await place.removeEntry(old)
  }
}

const session = begin()

async function answer(request: RecordRequest): Promise<void> {
  const { place, access, log } = await session
  if ("lines" in request) {
    for (const line of request.lines) {
      log.add(line)
    }
    access.flush()
  } else if ("crash" in request) {
    await keep(place, request.crash.name, request.crash.text, crashFiles)
  } else if ("minute" in request) {
    await keep(place, request.minute.name, request.minute.text, lastMinuteFiles)
  } else {
    access.close()
  }
}

// One after the other: what is asked to be written before the end is written before it.
let last: Promise<unknown> = session
addEventListener("message", ({ data }: MessageEvent<RecordRequest>) => {
  last = last
    .then(() => answer(data))
    .then(
      () => postMessage(true),
      () => postMessage(false)
    )
})
