/* zPAM for a hosted server: which version its project offers, and its files, checked before they are kept. */
import { latin1, utf8Bytes } from "../core/bytes.ts"
import { IwdDirectory } from "../core/iwd-directory.ts"
import { isObject, parseJson } from "../core/json.ts"
import type { ZpamRelease } from "../core/zpam-release.ts"
import { newestZpam } from "../core/zpam-release.ts"
import type { Chosen } from "./hosting-files.ts"
import type { ReleaseRequest } from "./release-files.ts"
import { askSite, getReleaseFile } from "./release-files.ts"

/** The newest release of zPAM 3 (the original game) or 4 (CoD2x). It throws a sentence to show. */
export async function findZpam(
  line: 3 | 4,
  { fetch, home }: Pick<ReleaseRequest, "fetch" | "home">
): Promise<ZpamRelease> {
  let status = 0,
    offer: Uint8Array
  try {
    const reply = await askSite("zpam" + line, { fetch, home, signal: AbortSignal.timeout(30_000) })
    status = reply.status
    if (!reply.ok) {
      throw Error()
    }
    offer = new Uint8Array(await reply.arrayBuffer())
  } catch {
    throw Error(
      status === 404
        ? "This site can’t pass on zPAM’s download."
        : "The zPAM project’s releases on GitHub couldn’t be reached. Check your connection and try again."
    )
  }
  const release = offered(line, offer)
  if (!release) {
    throw Error("The zPAM project’s releases don’t list a download with a checksum right now.")
  }
  return release
}

/* What the site says is held to the same rule as the project's own list. */
function offered(line: 3 | 4, answer: Uint8Array): ZpamRelease | null {
  try {
    const offer = parseJson(answer)
    if (!isObject(offer)) {
      return null
    }
    const { name = null, url = null, size = null, sha256 } = offer
    return newestZpam(
      line,
      utf8Bytes(
        JSON.stringify([
          { assets: [{ name, browser_download_url: url, size, digest: `sha256:${String(sha256)}` }] },
        ])
      )
    )
  } catch {
    return null
  }
}

export async function getZpam(
  release: ZpamRelease,
  request: ReleaseRequest
): Promise<{ version: string; template: string; parts: Chosen["parts"] }> {
  const { version } = release
  const archive = await getReleaseFile(`zpam${version[0]}/${version}`, { title: "zPAM", ...release }, request)
  // Only plain files with the expected names leave the archive.
  const directory = await IwdDirectory.open(archive)
  if (!directory) {
    throw Error("The zPAM download doesn’t hold the files a server needs.")
  }
  const parts: Chosen["parts"] = []
  for (const name of directory.names) {
    if (!/^main\/zpam[A-Za-z0-9_.]*\.iwd$/i.test(name)) {
      continue
    }
    const file = await directory.file(name, 1024 ** 3)
    if (!file) {
      throw Error("The zPAM download couldn’t be unpacked.")
    }
    parts.push({ path: "main/" + name.slice(5), file })
  }
  const config = await directory.file("main/server.cfg", 1024 ** 2)
  if (!config || !parts.length) {
    throw Error("The zPAM download doesn’t hold the files a server needs.")
  }
  return { version, template: latin1(new Uint8Array(await config.arrayBuffer())), parts }
}
