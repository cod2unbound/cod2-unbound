import type { SteamFile, SteamPiece } from "../core/steam-content.ts"
import { aesKey } from "../core/steam-channel.ts"
import { openPiece, sha1 } from "../core/steam-content.ts"

// Fetches one file of the game from Steam, piece by piece, and writes it into the browser's private storage. What an
// earlier try left is checked first and kept, and the finished file is read again and checked as a whole.

export interface FileJob {
  readonly file: SteamFile
  /**
   * The key of this part of the game, which Steam gave for the account that owns it. As bytes: to hand over the browser's
   * own kind of key, Safari first asks the computer's keychain for one to wrap it with.
   */
  readonly key: Uint8Array<ArrayBuffer>
  /** Where the site passes on this part's pieces. A piece's name goes behind it. */
  readonly pieces: string
  readonly folder: string
}

/** `kept` and `fetched` count bytes of the file. */
export type FileReport =
  | { readonly kept: number }
  | { readonly fetched: number }
  | { readonly done: true }
  | { readonly failed: "network" | "place" | "damaged" | "room" | "storage" }

type Failure = Extract<FileReport, { readonly failed: string }>["failed"]

/** Only a worker has it, so the page's own types leave it out. */
interface Access {
  getSize(): number
  read(bytes: Uint8Array, options: { readonly at: number }): number
  write(bytes: Uint8Array, options: { readonly at: number }): number
  truncate(size: number): void
  flush(): void
  close(): void
}

class JobError extends Error {
  readonly reason: Failure
  constructor(reason: Failure) {
    super(reason)
    this.reason = reason
  }
}

const atOnce = 2
const tries = 5
const pause = (time: number): Promise<void> =>
  new Promise<void>((resolve) => {
    setTimeout(resolve, time)
  })

async function fetchPiece(
  pieces: string,
  piece: SteamPiece,
  key: CryptoKey
): Promise<Uint8Array<ArrayBuffer>> {
  let reason: Failure = "network"
  for (let attempt = 0; attempt < tries; attempt++) {
    if (attempt) {
      await pause(500 * 2 ** attempt)
    }
    try {
      const reply = await fetch(pieces + piece.id, {
        cache: "no-store",
        credentials: "same-origin",
        referrerPolicy: "no-referrer",
        redirect: "error",
      })
      // The site has let this download go, after a long pause for instance. Asking again changes nothing.
      if (reply.status === 403) {
        throw new JobError("place")
      }
      if (!reply.ok) {
        continue
      }
      const sealed = new Uint8Array(await reply.arrayBuffer())
      reason = "damaged"
      return await openPiece(sealed, piece, key)
    } catch (error) {
      if (error instanceof JobError) {
        throw error
      }
      if (error instanceof TypeError) {
        reason = "network"
      }
    }
  }
  throw new JobError(reason)
}

async function missing(access: Access, pieces: ReadonlyArray<SteamPiece>): Promise<Array<SteamPiece>> {
  const size = access.getSize()
  const wrong: Array<SteamPiece> = []
  for (const piece of pieces) {
    if (piece.offset + piece.size <= size) {
      const bytes = new Uint8Array(piece.size)
      if (access.read(bytes, { at: piece.offset }) === piece.size && (await sha1(bytes)) === piece.id) {
        continue
      }
    }
    wrong.push(piece)
  }
  return wrong
}

async function run(job: FileJob, report: (report: FileReport) => void): Promise<void> {
  const { file, folder, pieces } = job
  const key = await aesKey(job.key)
  let directory = await navigator.storage.getDirectory()
  const names = `${folder}/${file.path}`.split("/")
  const name = names.pop()!
  for (const part of names) {
    directory = await directory.getDirectoryHandle(part, { create: true })
  }
  const handle = (await directory.getFileHandle(name, { create: true })) as FileSystemFileHandle & {
    createSyncAccessHandle(): Promise<Access>
  }
  const access = await handle.createSyncAccessHandle()
  try {
    let wanted = await missing(access, file.pieces)
    report({ kept: file.size - wanted.reduce((sum, { size }) => sum + size, 0) })
    // Once is the rule. A second round only follows when the storage gave back something else than was written.
    for (let round = 0; wanted.length; round++) {
      if (round === 2) {
        throw new JobError("storage")
      }
      const queue = wanted.values()
      await Promise.all(
        Array.from({ length: atOnce }, async () => {
          for (const piece of queue) {
            const bytes = await fetchPiece(pieces, piece, key)
            // On a full disk a browser may store part of a piece instead of raising an error.
            if (access.write(bytes, { at: piece.offset }) !== bytes.length) {
              throw new JobError("room")
            }
            if (round === 0) {
              report({ fetched: piece.size })
            }
          }
        })
      )
      access.truncate(file.size)
      access.flush()
      wanted = await missing(access, file.pieces)
    }
    if (access.getSize() !== file.size) {
      access.truncate(file.size)
    }
    access.flush()
  } finally {
    access.close()
  }
}

addEventListener("message", ({ data }: MessageEvent<FileJob>) => {
  run(data, (report) => postMessage(report)).then(
    () => postMessage({ done: true } satisfies FileReport),
    (error: unknown) => {
      const name = error instanceof DOMException ? error.name : ""
      postMessage({
        failed: error instanceof JobError ? error.reason : name === "QuotaExceededError" ? "room" : "storage",
      } satisfies FileReport)
    }
  )
})
