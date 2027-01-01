/* CoD2x menus and icons in Settings. The game page places the player's
 * verified files for CoD2x and removes them for Original 1.3. */
import { hex } from "../core/bytes.ts"
import {
  archiveFromDll,
  cod2xArchiveSha256,
  cod2xRelease,
  dllFromRelease,
  dllLimit,
  menuSet147,
} from "../core/cod2x-files.ts"
import { pageEnv } from "./env.ts"
import type { ReleaseRequest } from "./release-files.ts"
import { getReleaseFile } from "./release-files.ts"
import { savingWords } from "./storage-words.ts"
import type { StorageEnvironment } from "./storage-words.ts"

interface Environment {
  readonly Cod2Fs: Pick<typeof Cod2Fs, "cod2xFiles"> & StorageEnvironment["Cod2Fs"]
  readonly location: Pick<Location, "href">
  readonly fetch: typeof fetch
}
export interface Cod2xStatus {
  readonly installed: boolean
  /** The version, when it is the one this page downloads. Null for one from a game folder. */
  readonly version: string | null
}

export async function cod2xStatus({ Cod2Fs }: Environment = pageEnv): Promise<Cod2xStatus> {
  const kept = await Cod2Fs.cod2xFiles.read()
  if (!kept) {
    return { installed: false, version: null }
  }
  const sum = hex(new Uint8Array(await crypto.subtle.digest("SHA-256", await kept.arrayBuffer())))
  return { installed: true, version: sum === cod2xArchiveSha256 ? cod2xRelease.version : null }
}

/** Gets the release and keeps its archive alone. It throws a sentence to show, or the signal's reason. */
export async function getCod2xFiles(
  { signal, onBytes }: Pick<ReleaseRequest, "signal" | "onBytes">,
  env: Environment = pageEnv
) {
  const release = await getReleaseFile(
    "cod2x-files",
    { title: "CoD2x", ...cod2xRelease },
    { fetch: env.fetch, home: env.location.href, signal, onBytes }
  )
  const dll = await dllFromRelease(release),
    archive = dll && (menuSet147 ? dll.slice() : archiveFromDll(dll))
  if (!archive) {
    throw Error(`The download didn’t match CoD2x ${cod2xRelease.version}, so it wasn’t kept.`)
  }
  signal.throwIfAborted()
  if (menuSet147) {
    await keepSet(archive, env, signal)
  } else {
    await keep(archive, env)
  }
}

/** The files of a Windows game folder the player chose. Its mss32.dll is read and never changed. */
export async function takeCod2xFiles(files: Iterable<File>, env: Environment = pageEnv) {
  const dll = [...files].find(
    ({ name, webkitRelativePath }) =>
      name.toLowerCase() === "mss32.dll" && webkitRelativePath.split("/").length <= 2
  )
  let archive = null
  if (dll && dll.size <= dllLimit) {
    try {
      archive = menuSet147
        ? new Uint8Array(await dll.arrayBuffer())
        : archiveFromDll(new Uint8Array(await dll.arrayBuffer()))
    } catch {
      throw Error("Couldn’t read that folder.")
    }
  }
  if (!archive) {
    throw Error("This folder doesn’t have CoD2x installed.")
  }
  if (menuSet147) {
    await keepSet(archive, env)
  } else {
    await keep(archive, env)
  }
}

async function keepSet(dll: Uint8Array<ArrayBuffer>, env: Environment, signal?: AbortSignal) {
  try {
    await env.Cod2Fs.cod2xFiles.keep(new Blob([dll]), signal)
  } catch (error) {
    signal?.throwIfAborted()
    if (error instanceof Error && error.name === "Error") {
      throw error
    }
    throw Error(
      await savingWords(
        error,
        "Couldn’t save the files in this browser. Check that it has room, then try again.",
        env
      ),
      { cause: error }
    )
  }
}

async function keep(archive: Uint8Array<ArrayBuffer>, env: Environment) {
  try {
    await env.Cod2Fs.cod2xFiles.keep(new Blob([archive]))
  } catch (error) {
    throw Error(
      await savingWords(
        error,
        "Couldn’t save the files in this browser. Check that it has room, then try again.",
        env
      ),
      { cause: error }
    )
  }
}

export async function removeCod2xFiles({ Cod2Fs }: Environment = pageEnv) {
  let removed: boolean
  try {
    removed = await Cod2Fs.cod2xFiles.remove()
  } catch {
    throw Error("Couldn’t remove the files.")
  }
  if (!removed) {
    throw Error("The game is running in another tab. Close it, then try again.")
  }
}
