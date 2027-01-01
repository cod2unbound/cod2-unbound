// A link carries a single public file in the fragment. Parsing it never contacts its site.
export const watchPrefix = "#library/watch="
const maximum = 128 * 1024 * 1024
const sites = new Set<string>()

function site(name: string): boolean {
  const labels = name.split(".")
  return (
    name.length <= 253 &&
    labels.length > 1 &&
    labels.every((label) => /^[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?$/.test(label)) &&
    /^[a-z]{2,63}$/.test(labels.at(-1) ?? "") &&
    !/\.(?:arpa|internal|local|localhost|lan|home|onion)$/.test(name)
  )
}

export function recordingLink(hash: string) {
  if (!hash.startsWith(watchPrefix) || hash.length > 8192) {
    return null
  }
  try {
    const input = decodeURIComponent(hash.slice(watchPrefix.length))
    const parts = /^https:\/\/([a-z0-9.-]+)(?::443)?(\/[^?#\\]+)$/i.exec(input)
    if (!parts || /\p{Cc}|%2e|%2f|%25|%5c/iu.test(input)) {
      return null
    }
    const url = new URL(input)
    if (url.hostname !== parts[1].toLowerCase() || !site(url.hostname)) {
      return null
    }
    const path = decodeURIComponent(parts[2])
    const name = path.split("/").at(-1) ?? ""
    if (
      /[\p{Cc}\p{Cf}]/u.test(path) ||
      path.split("/").some((part) => part === "." || part === "..") ||
      !/^.{1,200}\.dm_1$/i.test(name)
    ) {
      return null
    }
    return { address: url.href, host: url.hostname, name }
  } catch {
    return null
  }
}

export function recordingSites(): Array<string> {
  try {
    const list: unknown = JSON.parse(sessionStorage.getItem(GameLaunch.scope + "recording-sites") ?? "[]")
    if (Array.isArray(list)) {
      for (const name of list) {
        if (typeof name === "string" && site(name)) {
          sites.add(name)
        }
      }
    }
  } catch {
    /* Storage is optional. */
  }
  return [...sites]
}

export async function fetchRecording(hash: string, signal: AbortSignal, request = fetch): Promise<File> {
  const link = recordingLink(hash)
  if (!link) {
    throw Error("Invalid recording link")
  }
  signal.throwIfAborted()
  sites.add(link.host)
  const contacted = recordingSites()
  try {
    sessionStorage.setItem(GameLaunch.scope + "recording-sites", JSON.stringify(contacted))
  } catch {
    /* Keep it in memory. */
  }
  const response = await request(link.address, {
    mode: "cors",
    credentials: "omit",
    redirect: "error",
    referrerPolicy: "no-referrer",
    cache: "no-store",
    signal: AbortSignal.any([signal, AbortSignal.timeout(60_000)]),
  })
  const reader = response.body?.getReader()
  if (!reader) {
    throw Error("Empty response")
  }
  const chunks: Array<BlobPart> = []
  let bytes = 0
  try {
    if (
      response.status !== 200 ||
      response.redirected ||
      Number(response.headers.get("content-length")) > maximum
    ) {
      throw Error("Recording unavailable")
    }
    for (;;) {
      const part = await reader.read()
      if (part.done) {
        break
      }
      bytes += part.value.byteLength
      if (bytes > maximum) {
        throw Error("Recording too large")
      }
      chunks.push(part.value)
    }
    if (!bytes) {
      throw Error("Empty recording")
    }
    return new File(chunks, link.name)
  } finally {
    void reader.cancel().catch(() => {})
  }
}
