import { openAccess } from "./sync-access.ts"
import type { Access } from "./sync-access.ts"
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

async function open(place: FileSystemDirectoryHandle, name: string): Promise<Access> {
  const access = await openAccess(place, name)
  try {
    access.truncate(0)
    return access
  } catch (error) {
    access.close()
    throw error
  }
}

function write(access: Access, bytes: Uint8Array): void {
  if (access.write(bytes) !== bytes.length) {
    throw Error("Incomplete log write")
  }
}

async function begin(): Promise<{
  readonly place: FileSystemDirectoryHandle
  readonly access: Access
  readonly log: SessionLog
} | null> {
  try {
    const place = await folder()
    const access = await open(place, logName)
    return { place, access, log: new SessionLog((bytes) => write(access, bytes)) }
  } catch {
    // Opening may fail before the first message arrives. Remember the refusal
    // so each queued write still gets an answer.
    return null
  }
}

async function keep(
  place: FileSystemDirectoryHandle,
  name: string,
  text: string,
  files: RegExp
): Promise<void> {
  const access = await open(place, name)
  try {
    write(
      access,
      utf8Bytes(
        text
          .split("\n")
          .map((line) => filterLogLine(line))
          .join("\n")
      )
    )
  } finally {
    access.close()
  }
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

async function answer(request: RecordRequest, active: Awaited<ReturnType<typeof begin>>): Promise<void> {
  if (!active) {
    throw Error("Session log unavailable")
  }
  const { place, access, log } = active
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

// This classic worker must install its listener synchronously. Queue every
// request behind the opening of the log, including a close sent right away.
function listen(session: ReturnType<typeof begin>) {
  let last = Promise.resolve()
  addEventListener("message", ({ data }: MessageEvent<RecordRequest>) => {
    last = last
      .then(async () => answer(data, await session))
      .then(
        () => postMessage(true),
        () => postMessage(false)
      )
  })
}

listen(begin())
