import { hex, utf8Bytes } from "../core/bytes.ts"
import { cod2xRelease } from "../core/cod2x-files.ts"
import { IwdDirectory } from "../core/iwd-directory.ts"
import { isJsonArray, member, parseJson } from "../core/json.ts"
import type { ZipEntry } from "../core/zip.ts"
import { pageEnv } from "./env.ts"

const permission = "cod2x.translations"
const sent = "cod2x.translations.sent"
const endpoint = "https://master.cod2x.me/api/telemetry/language-files"
type Store = Pick<Storage, "getItem" | "setItem" | "removeItem">
interface Environment {
  readonly localStorage: Store
  readonly fetch: typeof fetch
  readonly document: Pick<Document, "body">
  readonly Cod2Fs: Pick<
    typeof Cod2Fs,
    "getSavedHandle" | "queryHandlePermission" | "inspectInstall" | "getCacheMeta" | "readCached"
  >
}

// Both IDs are local to this consent. A browser cannot read a hardware ID.
function grant(env: Pick<Environment, "localStorage">) {
  try {
    const value = env.localStorage.getItem(permission)
    if (value && /^[\da-f]{8}-(?:[\da-f]{4}-){3}[\da-f]{12}:[\da-f]{32}$/.test(value)) {
      return value
    }
  } catch {
    return null
  }
  return null
}
export const sharesTranslations = (env: Pick<Environment, "localStorage"> = pageEnv) => !!grant(env)

export function shareTranslations(yes: boolean, env: Pick<Environment, "localStorage"> = pageEnv) {
  if (yes) {
    env.localStorage.setItem(
      permission,
      crypto.randomUUID() + ":" + hex(crypto.getRandomValues(new Uint8Array(16)))
    )
  } else {
    env.localStorage.removeItem(permission)
    env.localStorage.removeItem(sent)
  }
}

async function archives({ Cod2Fs, document }: Environment) {
  const sources = new Map<string, () => Promise<File>>()
  const take = (path: string, file: () => Promise<File>) => {
    const name = /^main\/(localized_(?!cod2x)[\w.-]+\.iwd)$/i.exec(path)?.[1]
    if (name && name.length < 256) {
      sources.set(name, file)
    }
  }
  if (document.body.dataset.storage === "direct") {
    const handle = await Cod2Fs.getSavedHandle()
    if (handle && (await Cod2Fs.queryHandlePermission(handle)) === "granted") {
      for (const entry of (await Cod2Fs.inspectInstall(handle)).files) {
        take(entry.path, async () => entry.file)
      }
    }
  } else {
    for (const entry of (await Cod2Fs.getCacheMeta())?.files ?? []) {
      take(entry.path, () => Cod2Fs.readCached(entry))
    }
  }
  return sources
}

async function wanted(response: Response) {
  const reader = response.body?.getReader()
  if (!reader) {
    return null
  }
  const bytes = new Uint8Array(256 * 1024)
  let used = 0
  for (;;) {
    const chunk = await reader.read()
    if (chunk.done) {
      break
    }
    if (chunk.value.length > bytes.length - used) {
      await reader.cancel()
      return null
    }
    bytes.set(chunk.value, used)
    used += chunk.value.length
  }
  const keys = member(parseJson(bytes.subarray(0, used)), "wanted")
  return isJsonArray(keys) && keys.length <= 8192 && keys.every((key) => typeof key === "string")
    ? new Set(keys)
    : null
}

// The launcher reaches the service directly with normal browser permissions.
// The game page, relays and crash reporting service never receive these files.
export async function offerTranslations(env: Environment = pageEnv) {
  const choice = grant(env)
  if (!choice) {
    return
  }
  const { crc32 } = await import("../core/steam-channel.ts")
  const [installId, hwid2] = choice.split(":")
  const sources = await archives(env)
  if (!sources.size || sources.size > 256) {
    return
  }
  const iwds = [...sources.keys()].sort()
  const language = iwds.map((name) => /^localized_([a-z]+)_/i.exec(name)?.[1]).find(Boolean)
  if (!language) {
    return
  }
  const systemLanguage = navigator.language.split("-")[0]
  const files: Array<{ iwd: string; path: string; key: string; size: number }> = []
  const entries = new Map<string, IwdDirectory>()
  const maxFile = 4 * 1024 * 1024
  let total = 0
  for (const [iwd, read] of [...sources].sort(([a], [b]) => a.localeCompare(b))) {
    if (grant(env) !== choice) {
      return
    }
    const archive = await IwdDirectory.open(await read())
    if (!archive) {
      return
    }
    entries.set(iwd, archive)
    for (const path of archive.names) {
      const encoded = utf8Bytes(path)
      if (
        !/^(?:localizedstrings\/.+\.str|(?:materials\/)?fonts\/.+|images\/gamefonts.*\.iwi)$/i.test(path) ||
        encoded.length >= 256 ||
        path.split("/").some((part) => !part || part === "." || part === "..") ||
        /[\\:]/.test(path) ||
        encoded.some((byte) => byte < 32 || byte === 127)
      ) {
        continue
      }
      const data = await archive.file(path, maxFile)
      if (!data?.size) {
        continue
      }
      total += data.size
      if (files.length >= 8192 || total > 64 * 1024 * 1024) {
        return
      }
      const key =
        crc32(new Uint8Array(await data.arrayBuffer()))
          .toString(16)
          .padStart(8, "0") +
        "-" +
        data.size
      files.push({ iwd, path, key, size: data.size })
    }
  }
  if (!files.length) {
    return
  }
  const manifest = JSON.stringify({
    version: cod2xRelease.version,
    installId,
    hwid2,
    language,
    systemLanguage,
    iwds,
    files,
  })
  const digest = hex(new Uint8Array(await crypto.subtle.digest("SHA-256", utf8Bytes(manifest))))
  if (env.localStorage.getItem(sent) === digest) {
    return
  }
  const post = async (body: string | Uint8Array<ArrayBuffer>) => {
    if (grant(env) !== choice) {
      return null
    }
    const upload = typeof body !== "string"
    const response = await env.fetch(endpoint + (upload ? "/upload" : ""), {
      method: "POST",
      body,
      credentials: "omit",
      referrerPolicy: "no-referrer",
      redirect: "error",
      mode: "cors",
      headers: { "Content-Type": upload ? "application/octet-stream" : "application/json" },
      signal: AbortSignal.timeout(upload ? 60_000 : 10_000),
    })
    return response.ok ? response : null
  }
  const reply = await post(manifest)
  const keys = reply && (await wanted(reply))
  if (!keys) {
    return
  }
  const batch: Array<ZipEntry> = []
  let size = 0
  const flush = async () => {
    if (!batch.length) {
      return true
    }
    const { zipFile } = await import("../core/zip.ts")
    const zip = await zipFile(batch)
    batch.length = 0
    size = 0
    return zip.length <= 8 * 1024 * 1024 && !!(await post(zip))
  }
  for (const item of files) {
    if (!keys.has(item.key)) {
      continue
    }
    if (size + item.size + 1200 > 7 * 1024 * 1024 && !(await flush())) {
      return
    }
    const data = await entries.get(item.iwd)?.file(item.path, maxFile)
    if (!data || grant(env) !== choice) {
      return
    }
    size += data.size + 1200
    batch.push({
      name: item.iwd + "/" + item.path,
      data: new Uint8Array(await data.arrayBuffer()),
      modified: new Date(1980, 0, 1),
    })
  }
  if ((await flush()) && grant(env) === choice) {
    env.localStorage.setItem(sent, digest)
  }
}
