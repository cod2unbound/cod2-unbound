import { utf8Bytes } from "./bytes.ts"
import { maxConfigBytes } from "./config-document.ts"
import { isDay } from "./day.ts"
import { isPermittedUrl } from "./import-source.ts"
import { isObject, member, parseJson } from "./json.ts"
import type { JsonObject, JsonValue } from "./json.ts"

// The list of Player Setups. It is read only after its signature was checked, and still
// refused as a whole when one entry is not exactly as agreed.

export type ConfigDirectoryAttribution = "self-published" | "listed" | "uploaded"
export type ConfigDirectoryPlatform = "windows" | "native"

export interface ConfigDirectoryEntry {
  readonly id: string
  readonly player: string
  readonly team: string | null
  readonly era: string
  readonly role: string | null
  readonly feel: string
  readonly story: string
  readonly styleTags: ReadonlyArray<string>
  readonly favoriteMap: string | null
  readonly credit: string
  readonly sourceUrl: string
  readonly provenance: {
    readonly publishedBy: string
    readonly retrievedAt: string
    readonly attribution: ConfigDirectoryAttribution
    readonly changes: string
  }
  readonly facts: {
    readonly sensitivity: string | null
    readonly frameCap: string | null
    readonly resolution: string | null
  } | null
  readonly featured: boolean
  readonly configUrl: string
  readonly sha256: string
  readonly byteCount: number
  readonly platform: ConfigDirectoryPlatform
}

export interface ConfigDirectoryIndex {
  readonly revision: number
  readonly entries: ReadonlyArray<ConfigDirectoryEntry>
}

export const maximumDirectoryEntries = 2048
export const isDirectoryId = (id: string): boolean => /^[a-z0-9][a-z0-9-]{0,63}$/.test(id)
export const isDigest = (text: string): boolean => /^[0-9a-f]{64}$/.test(text)

/** HTTPS without a query, so an address in the list cannot carry anything along. */
export const isPublicUrl = (address: string): boolean =>
  address.startsWith("https://") && isPermittedUrl(address) && !/[?#]/.test(address)

const invalid = (): never => {
  throw Error("The directory index is not as agreed.")
}

function shape(
  value: JsonValue | undefined,
  required: ReadonlyArray<string>,
  optional: ReadonlyArray<string> = []
): JsonObject {
  if (
    !isObject(value) ||
    !required.every((name) => Object.hasOwn(value, name)) ||
    !Object.keys(value).every((name) => required.includes(name) || optional.includes(name))
  ) {
    return invalid()
  }
  return value
}

function text(from: JsonObject, name: string, limit = 256): string {
  return checkedText(member(from, name), limit)
}

function checkedText(value: JsonValue | undefined, limit: number): string {
  if (typeof value !== "string" || value.trim() === "" || utf8Bytes(value).length > limit) {
    return invalid()
  }
  return /[^\n\u0020-\u007e\u0080-\uffff]/.test(value) ? invalid() : value
}

const optionalText = (from: JsonObject, name: string, limit = 256): string | null =>
  (member(from, name) ?? null) === null ? null : text(from, name, limit)

function url(from: JsonObject, name: string): string {
  const value = member(from, name)
  return typeof value === "string" && isPublicUrl(value) ? value : invalid()
}

function oneOf<Value extends string>(from: JsonObject, name: string, known: ReadonlyArray<Value>): Value {
  return known.find((item) => item === member(from, name)) ?? invalid()
}

function readEntry(value: JsonValue): ConfigDirectoryEntry {
  const from = shape(
    value,
    [
      "id",
      "player",
      "era",
      "feel",
      "story",
      "styleTags",
      "credit",
      "sourceURL",
      "provenance",
      "configURL",
      "sha256",
      "byteCount",
      "platform",
    ],
    ["team", "role", "favoriteMap", "facts", "featured"]
  )
  const id = text(from, "id")
  const sha256 = text(from, "sha256")
  const byteCount = member(from, "byteCount")
  const tags = member(from, "styleTags")
  if (!isDirectoryId(id) || !isDigest(sha256) || !Array.isArray(tags) || tags.length > 16) {
    return invalid()
  }
  if (
    typeof byteCount !== "number" ||
    !Number.isInteger(byteCount) ||
    byteCount < 1 ||
    byteCount > maxConfigBytes
  ) {
    return invalid()
  }
  const styleTags = tags.map((tag: JsonValue) => checkedText(tag, 64))
  if (new Set(styleTags.map((tag) => tag.normalize())).size !== styleTags.length) {
    return invalid()
  }
  const featured = member(from, "featured") ?? null
  if (featured !== null && typeof featured !== "boolean") {
    return invalid()
  }

  const provenance = shape(member(from, "provenance"), [
    "publishedBy",
    "retrievedAt",
    "attribution",
    "changes",
  ])
  const retrievedAt = text(provenance, "retrievedAt")
  if (!isDay(retrievedAt)) {
    return invalid()
  }
  const facts = Object.hasOwn(from, "facts")
    ? shape(member(from, "facts"), [], ["sensitivity", "frameCap", "resolution"])
    : null
  return {
    id,
    sha256,
    byteCount,
    styleTags,
    player: text(from, "player"),
    team: optionalText(from, "team"),
    era: text(from, "era"),
    role: optionalText(from, "role"),
    feel: text(from, "feel"),
    story: text(from, "story", 8192),
    favoriteMap: optionalText(from, "favoriteMap"),
    credit: text(from, "credit"),
    sourceUrl: url(from, "sourceURL"),
    provenance: {
      publishedBy: text(provenance, "publishedBy"),
      retrievedAt,
      attribution: oneOf(provenance, "attribution", ["self-published", "listed", "uploaded"]),
      changes: text(provenance, "changes", 512),
    },
    facts: facts && {
      sensitivity: optionalText(facts, "sensitivity", 32),
      frameCap: optionalText(facts, "frameCap", 32),
      resolution: optionalText(facts, "resolution", 32),
    },
    featured: featured === true,
    configUrl: url(from, "configURL"),
    platform: oneOf(from, "platform", ["windows", "native"]),
  }
}

/** Throws for anything that is not a list of the version we know. */
export function readDirectoryIndex(bytes: Uint8Array): ConfigDirectoryIndex {
  const root = shape(parseJson(bytes), ["schemaVersion", "revision", "entries"])
  const revision = member(root, "revision")
  const entries = member(root, "entries")
  if (
    member(root, "schemaVersion") !== 1 ||
    typeof revision !== "number" ||
    !Number.isSafeInteger(revision) ||
    revision < 1 ||
    !Array.isArray(entries) ||
    entries.length > maximumDirectoryEntries
  ) {
    return invalid()
  }
  const read = entries.map(readEntry)
  return new Set(read.map((entry) => entry.id)).size === read.length ? { revision, entries: read } : invalid()
}

export type ConfigSetupOrder = "featuredFirst" | "mostImported" | "mostViewed"
export interface ConfigDirectoryPopularity {
  readonly periodDays: number
  readonly generatedDate: string
  readonly setups: ReadonlyMap<string, { readonly imports: number | null; readonly views: number | null }>
}

/** How often setups were looked at. Only positive counts from the signed catalogue are shown. */
export function readPopularity(bytes: Uint8Array): ConfigDirectoryPopularity | null {
  let root: JsonValue
  try {
    root = parseJson(bytes)
  } catch {
    return null
  }
  const periodDays = member(root, "periodDays")
  const generatedDate = member(root, "generatedDate")
  const counts = member(root, "setups")
  if (
    member(root, "schemaVersion") !== 1 ||
    typeof periodDays !== "number" ||
    !Number.isInteger(periodDays) ||
    periodDays < 1 ||
    periodDays > 366 ||
    typeof generatedDate !== "string" ||
    !isDay(generatedDate) ||
    !isObject(counts) ||
    Object.keys(counts).length > maximumDirectoryEntries
  ) {
    return null
  }
  const setups = new Map<string, { imports: number | null; views: number | null }>()
  for (const [id, value] of Object.entries(counts)) {
    const [imports, views] = ["imports", "views"].map((name) => member(value, name) ?? null)
    if (!isDirectoryId(id) || !isObject(value) || !isCount(imports) || !isCount(views)) {
      return null
    }
    const shown = {
      imports: imports !== null && imports > 0 ? imports : null,
      views: views !== null && views > 0 ? views : null,
    }
    if (shown.imports !== null || shown.views !== null) {
      setups.set(id, shown)
    }
  }
  return { periodDays, generatedDate, setups }
}

const isCount = (value: JsonValue | undefined): value is number | null =>
  value === null || (typeof value === "number" && Number.isSafeInteger(value))
