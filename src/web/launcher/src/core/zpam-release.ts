import { isPermittedUrl } from "./import-source.ts"
import type { JsonValue } from "./json.ts"
import { isJsonArray, member, parseJson } from "./json.ts"

// zPAM, the match rules a hosted server can run, as its project publishes it: 4 with CoD2x, 3 with the original game.

export interface ZpamRelease {
  readonly version: string
  readonly asset: string
  readonly url: string
  readonly bytes: number
  readonly sha256: string
}

export const zpamProjectUrl = "https://github.com/eyza-cod2/zpam3"
export const zpamReleasesUrl = "https://api.github.com/repos/eyza-cod2/zpam3/releases?per_page=30"

const items = (value: JsonValue | undefined): ReadonlyArray<JsonValue> => (isJsonArray(value) ? value : [])

/** The newest finished release of a line whose archive has the expected name, place, size and checksum. */
export function newestZpam(line: 3 | 4, listing: Uint8Array): ZpamRelease | null {
  let releases: JsonValue
  try {
    releases = parseJson(listing)
  } catch {
    return null
  }
  for (const release of items(releases)) {
    if (member(release, "draft") === true || member(release, "prerelease") === true) {
      continue
    }
    for (const file of items(member(release, "assets"))) {
      const [asset, url, digest] = [
        member(file, "name"),
        member(file, "browser_download_url"),
        member(file, "digest"),
      ]
      const bytes = member(file, "size")
      if (
        typeof asset !== "string" ||
        typeof url !== "string" ||
        typeof digest !== "string" ||
        typeof bytes !== "number" ||
        !Number.isInteger(bytes)
      ) {
        continue
      }
      const [, major, minor] = /^zpam([34])(\d\d)\.zip$/.exec(asset) ?? []
      const size = bytes
      if (
        major !== String(line) ||
        size < 1 ||
        size > 1_073_741_824 ||
        !/^sha256:[0-9a-f]{64}$/i.test(digest)
      ) {
        continue
      }
      if (!url.startsWith(`${zpamProjectUrl}/releases/download/`) || !isPermittedUrl(url)) {
        continue
      }
      return { version: `${major}.${minor}`, asset, url, bytes: size, sha256: digest.slice(7).toLowerCase() }
    }
  }
  return null
}
