/* Files of other projects' releases, which GitHub doesn't let this page read: the site passes them on under /release/
 * (tools/web/release_files.py). The page names a file, never an address, and keeps nothing that isn't the one named. */
import { hex } from "../core/bytes.ts"

export interface ReleaseFile {
  /** As it is called in a sentence. */
  readonly title: string
  readonly version: string
  readonly bytes: number
  readonly sha256: string
}
export interface ReleaseRequest {
  readonly fetch: typeof fetch
  /** This page's address. */
  readonly home: string
  readonly signal: AbortSignal
  readonly onBytes: (received: number) => void
}

/** The site offers another version by now. */
export class ReleaseReplacedError extends Error {}

export function askSite(
  path: string,
  { fetch, home, signal }: Omit<ReleaseRequest, "onBytes">
): Promise<Response> {
  return fetch(new URL("/release/" + path, home).href, {
    cache: "no-store",
    credentials: "same-origin",
    referrerPolicy: "no-referrer",
    redirect: "error",
    signal,
  })
}

function refusal(status: number, { title, version }: ReleaseFile): Error {
  switch (status) {
    case 404:
      return Error(`This site can’t pass on ${title}’s download.`)
    case 410:
      return new ReleaseReplacedError(
        `${title} ${version} isn’t offered any more. Try again to get the newest version.`
      )
    case 429:
      return Error(
        "You are already downloading a file from this site. Wait until it is finished, then try again."
      )
    case 503:
      return Error("Four downloads are running on this site already. Try again in a few minutes.")
    default:
      return Error(`${title}’s download on GitHub couldn’t be reached. Try again later.`)
  }
}

/** The whole file, checked. It throws a sentence to show, or the signal's reason. */
export async function getReleaseFile(
  path: string,
  release: ReleaseFile,
  request: ReleaseRequest
): Promise<Blob> {
  const { title, version, bytes, sha256 } = release
  const chunks: Array<BlobPart> = []
  let received = 0
  try {
    const reply = await askSite(path, request)
    if (!reply.ok || !reply.body) {
      throw refusal(reply.status, release)
    }
    const reader = reply.body.getReader()
    for (;;) {
      const { done, value } = await reader.read()
      if (done) {
        break
      }
      received += value.length
      if (received > bytes) {
        await reader.cancel()
        throw Error(`The download is larger than ${title} ${version}, so it wasn’t kept.`)
      }
      chunks.push(value)
      request.onBytes(received)
    }
  } catch (error) {
    // The browser's own words for a lost connection mean nothing to a player. The site also breaks off a wrong file.
    if (error instanceof TypeError) {
      throw Error(`${title}’s download broke off. Check your connection and try again.`, { cause: error })
    }
    throw error
  }
  const file = new Blob(chunks)
  if (
    received !== bytes ||
    hex(new Uint8Array(await crypto.subtle.digest("SHA-256", await file.arrayBuffer()))) !== sha256
  ) {
    throw Error(`The download didn’t match ${title} ${version}, so it wasn’t kept.`)
  }
  return file
}

export { ReleaseReplacedError as ReleaseReplaced }
