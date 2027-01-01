import { latin1, utf8Text } from "./bytes.ts"
import { ConfigDocument, maxConfigBytes } from "./config-document.ts"
import type { ConfigDialect } from "./config-document.ts"
import { commandAssignment, commandBinding, execPath, looksExecutable } from "./config-script.ts"
import type { ConfigNames } from "./config-script.ts"
import { hasCredentialQuery } from "./credentials.ts"
import { ConfigImportError } from "./import-review.ts"
import type {
  ConfigImportBundle,
  ConfigImportFile,
  ConfigImportSource,
  ConfigImportSourceKind,
  ConfigImportUnresolved,
} from "./import-review.ts"

// Gathers the text of an import and the files it runs, inside fixed limits. Nothing here
// opens a file or a connection: the caller hands in how to read them.

export interface ConfigImportLimits {
  readonly maximumFiles: number
  readonly maximumFileBytes: number
  readonly maximumTotalBytes: number
}
export const importLimits: ConfigImportLimits = {
  maximumFiles: 64,
  maximumFileBytes: maxConfigBytes,
  maximumTotalBytes: 262_140,
}

export interface ConfigFetchRequest {
  readonly url: string
  readonly maximumBytes: number
  /** Check every address with it before asking, the ones a server redirects to as well. */
  allows(this: void, url: string): boolean
}

export interface ConfigTextResponse {
  readonly data: Uint8Array
  readonly finalUrl: string
  readonly contentType: string | null
}

/** Reads a link without cookies or a login. Stop at `maximumBytes`. Throw ConfigImportError("httpStatus", status) for an error reply. */
export type ConfigTextFetcher = (request: ConfigFetchRequest) => Promise<ConfigTextResponse>
/** Reads another file of the folder the player chose. Throw ConfigImportError("missingEntry") when it is not there. */
export type ConfigFolderReader = (path: string, maximumBytes: number) => Promise<Uint8Array>

export type ConfigImportInput =
  | { readonly kind: "paste"; readonly bytes: Uint8Array }
  | { readonly kind: "drop"; readonly bytes: Uint8Array }
  | { readonly kind: "file"; readonly name: string; readonly bytes: Uint8Array }
  | { readonly kind: "folder"; readonly entryPath: string; readonly read: ConfigFolderReader }
  | { readonly kind: "link"; readonly url: string }

export interface ConfigImportOptions {
  readonly fetcher?: ConfigTextFetcher
  readonly limits?: ConfigImportLimits
}

const textTypes: ReadonlySet<string> = new Set([
  "text/plain",
  "application/octet-stream",
  "application/x-config",
  "text/x-config",
])
const otherFormats = ["<!doctype", "<html", "<?xml", "%pdf-", "pk\u0003\u0004", "mz"]
const keyFiles: ReadonlySet<string> = new Set(["cdkey", "cd_key", "codkey", "cod2key"])

/** A file that holds the player's CD key. It is never opened as a config. */
export const isCredentialFile = (path: string): boolean =>
  path.split(/[/\\]/).some((part) => keyFiles.has(part.split(".", 1)[0].toLowerCase()))

/** The name a file gives a new loadout. */
export function suggestedName(fileName: string): string {
  const base = fileName.split(/[/\\]/).at(-1) ?? ""
  const name = base.replace(/\.[^.]*$/, "").replace(/\.cfg$/i, "")
  return name.trim() === "" || name === "raw" ? "Imported config" : Array.from(name).slice(0, 80).join("")
}

export function checkImportText(
  data: Uint8Array,
  contentType: string | null = null,
  limits = importLimits
): void {
  if (data.length > limits.maximumFileBytes) {
    throw new ConfigImportError("tooLarge")
  }
  if (contentType !== null && !textTypes.has(contentType.split(";", 1)[0].toLowerCase())) {
    throw new ConfigImportError("nonText")
  }
  if (data.some((value) => value < 32 && value !== 9 && value !== 10 && value !== 13)) {
    throw new ConfigImportError("nonText")
  }
  const start = data[0] === 239 && data[1] === 187 && data[2] === 191 ? 3 : 0
  const sample = utf8Text(data.subarray(start, start + 256))
    .trim()
    .toLowerCase()
  if (otherFormats.some((prefix) => sample.startsWith(prefix))) {
    throw new ConfigImportError("nonText")
  }
}

/** Pasted text as a bundle of one file. The files it runs are listed as missing. */
export function pastedConfig(
  bytes: Uint8Array,
  dialect: ConfigDialect,
  names: ConfigNames,
  kind: "paste" | "drop" | "file" = "paste",
  entryPath = "import.cfg"
): ConfigImportBundle {
  checkImportText(bytes)
  const document = new ConfigDocument(bytes, dialect)
  const unresolved = execRequests(document, names).map(
    (request) =>
      unread(entryPath, request, null) ??
      ({
        fromFile: entryPath,
        requestedName: latin1(request),
        failure: "missingEntry",
        status: null,
      } as const)
  )
  return { source: { kind }, entryPath, files: [{ path: entryPath, document }], unresolved }
}

export async function loadConfig(
  input: ConfigImportInput,
  dialect: ConfigDialect,
  names: ConfigNames,
  { fetcher, limits = importLimits }: ConfigImportOptions = {}
): Promise<ConfigImportBundle> {
  if (
    limits.maximumFiles <= 0 ||
    limits.maximumFileBytes < 1 ||
    limits.maximumFileBytes > maxConfigBytes ||
    limits.maximumTotalBytes <= 0
  ) {
    throw new ConfigImportError("limits")
  }
  if (input.kind === "paste" || input.kind === "drop") {
    return pastedConfig(input.bytes, dialect, names, input.kind)
  }
  if (input.kind === "file") {
    if (!isPlainPath(input.name) || input.name.includes("/") || isCredentialFile(input.name)) {
      throw new ConfigImportError("outsideRoot")
    }
    return pastedConfig(input.bytes, dialect, names, "file", input.name)
  }

  const { source, entryPath, entry, read } =
    input.kind === "folder" ? await openFolder(input, limits) : await openLink(input.url, fetcher, limits)
  let total = 0
  const files: Array<ConfigImportFile> = []
  const add = (path: string, data: Uint8Array) => {
    total += data.length
    if (total > limits.maximumTotalBytes) {
      throw new ConfigImportError("limits")
    }
    files.push({ path, document: new ConfigDocument(data, dialect) })
  }
  add(entryPath, entry)
  const unresolved: Array<ConfigImportUnresolved> = []
  const attempted = new Set([entryPath])
  // `files` grows while it is walked: a file that was run can run others.
  for (const file of files) {
    for (const request of execRequests(file.document, names)) {
      const path = execPath(request)
      const refused = unread(file.path, request, path)
      if (refused || path === null) {
        if (refused) {
          unresolved.push(refused)
        }
        continue
      }
      if (attempted.has(path)) {
        continue
      }
      attempted.add(path)
      if (attempted.size > limits.maximumFiles) {
        throw new ConfigImportError("limits")
      }
      let data: Uint8Array
      try {
        data = await read(path)
      } catch (error) {
        const known = error instanceof ConfigImportError ? error : new ConfigImportError("missingEntry")
        if (known.failure === "limits") {
          throw known
        }
        unresolved.push({
          fromFile: file.path,
          requestedName: latin1(request),
          failure: known.failure,
          status: known.status,
        })
        continue
      }
      add(path, data)
    }
  }
  return { source, entryPath, files, unresolved }
}

interface OpenedSource {
  readonly source: ConfigImportSource
  readonly entryPath: string
  readonly entry: Uint8Array
  readonly read: (path: string) => Promise<Uint8Array>
}

const isPlainPath = (path: string): boolean =>
  !/[\\:\0]/.test(path) && path.split("/").every((part) => part !== "" && part !== "." && part !== "..")

function unread(
  fromFile: string,
  request: Uint8Array,
  path = execPath(request)
): ConfigImportUnresolved | null {
  const allowed = path ?? execPath(request)
  return allowed === null || isCredentialFile(allowed)
    ? { fromFile, requestedName: latin1(request), failure: "outsideRoot", status: null }
    : null
}

async function openFolder(
  { entryPath, read }: Extract<ConfigImportInput, { kind: "folder" }>,
  limits: ConfigImportLimits
): Promise<OpenedSource> {
  if (!isPlainPath(entryPath) || isCredentialFile(entryPath)) {
    throw new ConfigImportError("outsideRoot")
  }
  const checked = async (path: string): Promise<Uint8Array> => {
    const data = await read(path, limits.maximumFileBytes)
    checkImportText(data, null, limits)
    return data
  }
  return { source: { kind: "folder" }, entryPath, entry: await checked(entryPath), read: checked }
}

async function openLink(
  link: string,
  fetcher: ConfigTextFetcher | undefined,
  limits: ConfigImportLimits
): Promise<OpenedSource> {
  const { url, root, path, kind } = configLink(link)
  const allows = (candidate: string): boolean => isInside(root, candidate)

  const read = async (address: string): Promise<ConfigTextResponse> => {
    if (!fetcher) {
      throw new ConfigImportError("missingEntry")
    }

    if (!allows(address)) {
      throw new ConfigImportError("outsideRoot")
    }
    const response = await fetcher({ url: address, maximumBytes: limits.maximumFileBytes, allows })
    if (!allows(response.finalUrl)) {
      throw new ConfigImportError("outsideRoot")
    }
    checkImportText(response.data, response.contentType, limits)
    return response
  }
  const entry = await read(url)
  const folder = root.replace(/\/+$/, "")
  return {
    source: { kind, originalUrl: link, rootUrl: root, fetchedUrl: entry.finalUrl },
    entryPath: path,
    entry: entry.data,
    read: async (file) => (await read(`${folder}/${file.split("/").map(encodeURIComponent).join("/")}`)).data,
  }
}

interface ConfigLink {
  readonly url: string
  readonly root: string
  readonly path: string
  readonly kind: ConfigImportSourceKind
}

const refuse = (): never => {
  throw new ConfigImportError("invalidUrl")
}

/** Where a link's text is, and the folder its other files may come from. Throws for a link we do not open. */
export function configLink(link: string): ConfigLink {
  if (!isPermittedUrl(link)) {
    refuse()
  }
  let url = new URL(link)
  if (isCredentialFile(unescaped(url.pathname))) {
    refuse()
  }
  let segments = url.pathname.split("/").filter(Boolean)
  if (url.host === "github.com") {
    if (segments.length < 5 || segments[2] !== "blob") {
      refuse()
    }
    url = new URL(
      `https://raw.githubusercontent.com/${[...segments.slice(0, 2), ...segments.slice(3)].join("/")}`
    )
  } else if (url.host === "gist.github.com") {
    if (segments.length !== 2) {
      refuse()
    }
    url = new URL(`https://gist.githubusercontent.com/${segments.join("/")}/raw`)
  }

  segments = url.pathname.split("/").filter(Boolean)
  if (url.host === "raw.githubusercontent.com") {
    if (segments.length < 4) {
      refuse()
    }
    const root = `https://raw.githubusercontent.com/${segments.slice(0, 3).join("/")}/`
    return { url: url.href, root, path: unescaped(segments.slice(3).join("/")), kind: "github" }
  }
  if (url.host === "gist.githubusercontent.com") {
    if (segments.length < 3 || segments[2] !== "raw") {
      refuse()
    }
    const root = `https://gist.githubusercontent.com/${segments.slice(0, 3).join("/")}`
    return {
      url: url.href,
      root,
      path: segments.length >= 5 ? unescaped(segments.slice(4).join("/")) : "import.cfg",
      kind: "gist",
    }
  }
  return {
    url: url.href,
    root: new URL(".", url).href,
    path: unescaped(segments.at(-1) ?? ""),
    kind: url.protocol === "http:" ? "localhost" : "https",
  }
}

export function acceptsLink(text: string): boolean {
  try {
    configLink(text.trim())
    return true
  } catch {
    return false
  }
}

function unescaped(path: string): string {
  try {
    return decodeURIComponent(path)
  } catch {
    throw new ConfigImportError("invalidUrl")
  }
}

/** HTTPS, or HTTP on this computer, with nothing in it that hides where it goes or carries a login. */
export function isPermittedUrl(address: string): boolean {
  // A URL object tidies up dots and slashes, so look at the text as it was given first.
  if (!URL.canParse(address) || /[\\\p{Cc}]/u.test(address)) {
    return false
  }
  const url = new URL(address)
  if (
    url.protocol !== "https:" &&
    !(url.protocol === "http:" && (url.hostname === "localhost" || url.hostname === "127.0.0.1"))
  ) {
    return false
  }
  const [, authority = "", path = ""] = /^[^:/?#]+:\/\/([^/?#]*)([^?#]*)/.exec(address) ?? []
  if (authority === "" || authority.includes("@")) {
    return false
  }
  return (
    !/%2e|%2f|%5c|%25/i.test(path) &&
    !path.split("/").some((part) => part === "." || part === "..") &&
    !hasCredentialQuery(url)
  )
}

/** Whether an address is the root itself or below it, on the same server. */
export function isInside(root: string, candidate: string): boolean {
  if (!isPermittedUrl(root) || !isPermittedUrl(candidate)) {
    return false
  }
  const from = new URL(root)
  const to = new URL(candidate)
  if (from.origin !== to.origin) {
    return false
  }
  try {
    const folder = decodeURIComponent(from.pathname)
    const path = decodeURIComponent(to.pathname)
    return path === folder || path.startsWith(folder.endsWith("/") ? folder : `${folder}/`)
  } catch {
    return false
  }
}

/** The names a config would run with exec, also from inside binds and stored scripts. */
function execRequests(entry: ConfigDocument, names: ConfigNames): Array<Uint8Array> {
  const pending = [{ document: entry, depth: 0 }]
  const visited = new Set<string>()
  const requests: Array<Uint8Array> = []
  let seen = 0
  for (const { document, depth } of pending) {
    if (depth > 16) {
      throw new ConfigImportError("limits")
    }
    const text = latin1(document.bytes)
    if (visited.has(text)) {
      continue
    }
    visited.add(text)
    const follow = (bytes: Uint8Array) =>
      pending.push({ document: new ConfigDocument(bytes, document.dialect), depth: depth + 1 })
    for (const command of document.commands) {
      if (++seen > 8192) {
        throw new ConfigImportError("limits")
      }
      const { tokens, name, kind } = command
      if (tokens.length === 0) {
        continue
      }
      if (kind === "exec" && tokens.length === 2) {
        requests.push(tokens[1].value)
      }
      if (kind === "bind") {
        const binding = commandBinding(command, document)
        if (binding) {
          follow(binding)
        }
      }
      const stored = commandAssignment(command, document, names, (known) => known === name)
      const values = stored ? [stored.value] : []
      if (tokens.length > 2 && (name === "toggle" || name === "togglep")) {
        values.push(...tokens.slice(2).map((token) => token.value))
      }
      for (const value of values) {
        if (looksExecutable(value, document.dialect)) {
          follow(value)
        }
      }
    }
  }
  return requests
}
