import { lookup } from "../core/lookup.ts"
// Fetches a player's own Call of Duty 2 from Steam into this browser: a code to scan, what the account may have, the
// sign-out, and then the files. The site only carries sealed bytes (tools/web/steam_relay.py). Nothing about the
// account is stored, and the sign-in has ended before the first file is fetched.
import type { FileEntry } from "./game-files.ts"
import type { SteamFile } from "../core/steam-content.ts"
import type { SteamLanguage, WantedFile } from "../core/steam-game.ts"
import type { SignInCode } from "../core/steam-session.ts"
import type { FileJob, FileReport } from "../worker/steam-worker.ts"
import type { BytePipe } from "../core/steam-channel.ts"
import { aesKey, SteamChannel } from "../core/steam-channel.ts"
import { newestLists, readList } from "../core/steam-content.ts"
import { steamApp, steamParts, wantedFiles } from "../core/steam-game.ts"
import { SteamDownloadError } from "./steam-offer.ts"
import type { SteamTrouble } from "./steam-offer.ts"
import { SteamConnectionError, SteamRefusalError, SteamResult, SteamSession } from "../core/steam-session.ts"

export interface SteamProgress {
  /** Bytes of the game that are here and checked, of all. */
  readonly done: number
  readonly total: number
  /** What of it came in this try. The rest was here already. */
  readonly fetched: number
  /** The file that was worked on last. */
  readonly file: string
}

export interface DownloadEvents {
  readonly code: (code: SignInCode) => void
  readonly approved: () => void
  /** Whether Steam confirmed that the sign-in is over. */
  readonly signedOut: (confirmed: boolean) => void
  readonly progress: (progress: SteamProgress) => void
}

export interface DownloadEnvironment {
  readonly fetch: typeof fetch
  /** Where the site's own addresses begin, /steam/ included. */
  readonly site: string
  readonly store: Pick<(typeof Cod2Fs)["download"], "directory" | "wanted" | "adopt">
  readonly locks: Pick<LockManager, "request">
  readonly startWorker?: () => FileWorker
  readonly openPipe?: (address: string) => Promise<BytePipe>
  /** Only a test has a stand-in for Steam, with a key of its own. */
  readonly steamKey?: Uint8Array<ArrayBuffer>
}

export type FileWorker = Pick<Worker, "postMessage" | "terminate" | "onmessage" | "onerror">

const filesAtOnce = 4
const lockName = "cod2-steam-download"
const endings = { 4001: "full", 4002: "another", 4003: "unreachable" } as const satisfies Readonly<
  Record<number, SteamTrouble>
>

const newWorker = (): FileWorker => new Worker(new URL("../worker/steam-worker.ts", import.meta.url))

/** A connection through the site. How it ends says why, when the site ended it. */
function webPipe(address: string): Promise<BytePipe> {
  return new Promise((resolve, reject) => {
    const socket = new WebSocket(address)
    socket.binaryType = "arraybuffer"
    const early: Array<Uint8Array> = []
    let received: BytePipe["received"] = null
    let opened = false
    const pipe: BytePipe = {
      send: (bytes) => socket.send(bytes),
      close: () => socket.close(),
      get received() {
        return received
      },
      set received(next) {
        received = next
        for (const bytes of early.splice(0)) {
          next?.(bytes)
        }
      },
      closed: null,
    }
    socket.addEventListener("message", ({ data }: MessageEvent<ArrayBuffer>) => {
      const bytes = new Uint8Array(data)
      // Steam's greeting is the site's yes: before it, the site can still say that it is full.
      if (received) {
        received(bytes)
      } else {
        early.push(bytes)
      }
      if (!opened) {
        resolve(pipe)
      }
      opened = true
    })
    socket.addEventListener("close", ({ code }) => {
      if (opened) {
        pipe.closed?.()
      } else {
        reject(new SteamDownloadError(lookup(endings, code) ?? "unreachable"))
      }
    })
  })
}

interface Plan {
  readonly files: ReadonlyArray<WantedFile>
  readonly keys: ReadonlyMap<number, Uint8Array<ArrayBuffer>>
}

function partKey(keys: Plan["keys"], part: number) {
  const key = keys.get(part)
  if (!key) {
    throw new SteamDownloadError("unreachable")
  }
  return key
}

/** Signs in, asks for what the files need, and signs out again whatever happened in between. */
async function askSteam(
  language: SteamLanguage,
  events: DownloadEvents,
  env: DownloadEnvironment,
  signal: AbortSignal
): Promise<Plan> {
  const address = `${env.site.replace(/^http/, "ws")}session`
  const channel = await SteamChannel.open(await (env.openPipe ?? webPipe)(address), env.steamKey)
  const session = new SteamSession(channel)
  try {
    await session.start()
    signal.throwIfAborted()
    try {
      await session.signInByCode("CoD2 Unbound", events.code, signal)
    } catch (error) {
      if (error instanceof SteamRefusalError && error.result === SteamResult.expired) {
        throw new SteamDownloadError("expired", error)
      }
      if (
        error instanceof SteamRefusalError &&
        (error.result === SteamResult.fileNotFound || error.result === SteamResult.accessDenied)
      ) {
        throw new SteamDownloadError("cancelled", error)
      }
      throw error
    }
    events.approved()
    const parts = steamParts(language)
    const keys = new Map<number, Uint8Array<ArrayBuffer>>()
    for (const part of parts) {
      try {
        keys.set(part, await session.depotKey(steamApp, part))
      } catch (error) {
        throw error instanceof SteamRefusalError ? new SteamDownloadError("notOwned", error) : error
      }
      signal.throwIfAborted()
    }
    const newest = newestLists(await session.productInfo(steamApp))
    const lists = new Map<number, ReadonlyArray<SteamFile>>()
    for (const part of parts) {
      const list = newest.get(part)
      if (list === undefined) {
        throw new SteamDownloadError("unreachable")
      }
      signal.throwIfAborted()
      const code = await session.listCode(steamApp, part, list)
      const reply = await env.fetch(`${env.site}list/${part}/${list}/${code}`, {
        cache: "no-store",
        credentials: "same-origin",
        redirect: "error",
        signal,
      })
      if (!reply.ok) {
        throw new SteamDownloadError("unreachable")
      }
      lists.set(part, await readList(await reply.blob(), part, list, await aesKey(partKey(keys, part))))
    }
    return { files: wantedFiles(lists, env.store.wanted), keys }
  } finally {
    const ending = await session.signOut()
    if (ending !== "none") {
      events.signedOut(ending === "confirmed")
    }
  }
}

async function fetchFiles(
  { files, keys }: Plan,
  events: DownloadEvents,
  env: DownloadEnvironment,
  signal: AbortSignal
): Promise<void> {
  const total = files.reduce((sum, { file }) => sum + file.size, 0)
  let done = 0
  let fetched = 0
  const workers = new Set<FileWorker>()
  const end = (): void => {
    for (const worker of workers) {
      worker.terminate()
    }
    workers.clear()
  }
  const fetchFile = (worker: FileWorker, { part, file }: WantedFile): Promise<void> =>
    new Promise((resolve, reject) => {
      const stopped = (): void => reject(signal.reason)
      signal.addEventListener("abort", stopped, { once: true })
      worker.onerror = () => reject(new SteamDownloadError("storage"))
      worker.onmessage = ({ data }: MessageEvent<FileReport>) => {
        if ("done" in data) {
          signal.removeEventListener("abort", stopped)
          resolve()
        } else if ("failed" in data) {
          reject(
            new SteamDownloadError(
              data.failed === "room" || data.failed === "storage" ? data.failed : "stopped"
            )
          )
        } else {
          if ("fetched" in data) {
            fetched += data.fetched
          }
          done += "kept" in data ? data.kept : data.fetched
          events.progress({ done, total, fetched, file: file.path })
        }
      }
      const job: FileJob = {
        file,
        key: partKey(keys, part),
        pieces: `${env.site}piece/${part}/`,
        folder: env.store.directory,
      }
      worker.postMessage(job)
    })
  const queue = files.values()
  try {
    signal.throwIfAborted()
    events.progress({ done, total, fetched, file: files[0]?.file.path ?? "" })
    await Promise.all(
      Array.from({ length: filesAtOnce }, async () => {
        const worker = (env.startWorker ?? newWorker)()
        workers.add(worker)
        for (const file of queue) {
          await fetchFile(worker, file)
        }
      })
    )
  } finally {
    end()
  }
}

/** The whole way. It throws a SteamDownloadError, or the signal's reason after a stop. What was fetched stays for the next try. */
export function downloadFromSteam(
  language: SteamLanguage,
  events: DownloadEvents,
  env: DownloadEnvironment,
  signal: AbortSignal
): Promise<{ files: Array<FileEntry> }> {
  return env.locks.request(lockName, { ifAvailable: true }, async (lock) => {
    if (!lock) {
      throw new SteamDownloadError("another")
    }
    try {
      const plan = await askSteam(language, events, env, signal)
      await fetchFiles(plan, events, env, signal)
      signal.throwIfAborted()
      return await env.store.adopt(plan.files.map(({ file }) => ({ path: file.path, size: file.size })))
    } catch (error) {
      if (signal.aborted) {
        throw signal.reason
      }
      if (error instanceof SteamDownloadError) {
        throw error
      }
      if (error instanceof DOMException && error.name === "QuotaExceededError") {
        throw new SteamDownloadError("room", error)
      }
      if (
        error instanceof SteamConnectionError ||
        error instanceof SteamRefusalError ||
        error instanceof TypeError
      ) {
        throw new SteamDownloadError("stopped", error)
      }
      throw error
    }
  })
}
