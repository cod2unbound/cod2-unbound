import { base64, base64Bytes, compareText, sameBytes, utf8Bytes } from "./bytes.ts"
import type { ConfigDocument } from "./config-document.ts"
import { isObject, member, parseJson } from "./json.ts"
import type { JsonObject, JsonValue } from "./json.ts"

// A loadout and its files as the desktop launchers keep them: config_mp.cfg, studio.json
// beside it, the helper file the game runs, and one history file for every change.

const profileMessages = {
  invalidIdentifier:
    "Loadout identifiers need 1–41 ASCII letters, numbers, dots, underscores or hyphens, starting with a letter or number.",
  alreadyExists: "A loadout with this identifier already exists.",
  missingProfile: "This loadout no longer exists.",
  conflict: "The config, metadata or selection changed on disk. Refresh before saving.",
  gameRunning: "Configs are read-only while Call of Duty 2 is running.",
  invalidMetadata: "This loadout's metadata is invalid or uses an unsupported version.",
  invalidHistory: "A history snapshot is invalid. Its original file has been kept.",
  cannotPublish: "Cannot publish this loadout.",
  chooseLoadout: "None of your loadouts is chosen for your next game. Choose one on Home.",
  inUse: "This loadout is the one your next game uses. Choose another loadout for your next game first.",
} as const

export type ConfigProfileFailure = keyof typeof profileMessages

export class ConfigProfileError extends Error {
  readonly failure: ConfigProfileFailure
  constructor(failure: ConfigProfileFailure) {
    super(profileMessages[failure])
    this.failure = failure
  }
}

export type ConfigOriginKind = "created" | "copied" | "imported" | "migration"
export interface ConfigOrigin {
  readonly kind: ConfigOriginKind
  readonly source?: string
  readonly credit?: string
}

export interface ConfigMetadata {
  readonly displayName: string
  readonly locks: ReadonlyArray<string>
  readonly notes: ReadonlyMap<string, string>
  readonly origin: ConfigOrigin
  readonly dpi: number | null
  readonly lastImportedValues: ReadonlyMap<string, string>
  /** The advanced binds as JSON. See chains.ts. */
  readonly chainDefinitions: Uint8Array | null
}

/** The three files of a loadout as they are stored. */
export interface ConfigProfileVersion {
  readonly config: Uint8Array
  readonly metadata: Uint8Array | null
  readonly chain: Uint8Array | null
}

export interface ConfigProfile {
  readonly id: string
  readonly displayName: string
  readonly isActive: boolean
}

export interface ConfigProfileRead {
  readonly profile: ConfigProfile
  readonly document: ConfigDocument
  readonly metadata: ConfigMetadata
  readonly version: ConfigProfileVersion
}

export type ConfigHistorySource = "you" | "import" | "checkup" | "gameSession" | "restore" | "migration"
export interface ConfigHistoryEntry {
  readonly id: string
  /** Seconds since 2001, as every launcher stores it. See `historyDate`. */
  readonly date: number
  readonly source: ConfigHistorySource
  readonly summary: string
  readonly before: ConfigProfileVersion
  readonly after: ConfigProfileVersion
}

export interface ConfigTransaction {
  readonly before: ConfigProfileVersion
  readonly after: ConfigProfileVersion
  readonly entry: ConfigHistoryEntry
}

/** A new loadout whose helper file was written before the loadout itself. */
export interface ConfigCompanion {
  readonly profileId: string
  readonly version: ConfigProfileVersion
  readonly entry: ConfigHistoryEntry
}

const referenceDate = Date.UTC(2001, 0, 1)
export const historyDate = (entry: ConfigHistoryEntry): Date => new Date(referenceDate + entry.date * 1000)
export const historySeconds = (date: Date): number => (date.getTime() - referenceDate) / 1000

export const isProfileId = (id: string): boolean => /^[A-Za-z0-9][A-Za-z0-9_.-]{0,40}$/.test(id)
export const isHistoryId = (id: string): boolean => /^[0-9a-f]{8}(-[0-9a-f]{4}){3}-[0-9a-f]{12}$/i.test(id)

export const newMetadata = (displayName: string, values: Partial<ConfigMetadata> = {}): ConfigMetadata => ({
  locks: [],
  notes: new Map(),
  origin: { kind: "created" },
  dpi: null,
  lastImportedValues: new Map(),
  chainDefinitions: null,
  ...values,
  displayName,
})

export const isLocked = (metadata: ConfigMetadata, name: string): boolean =>
  metadata.locks.some((lock) => lock.toLowerCase() === name.toLowerCase())

export const sameVersion = (left: ConfigProfileVersion, right: ConfigProfileVersion): boolean =>
  sameBytes(left.config, right.config) &&
  sameBytes(left.metadata, right.metadata) &&
  sameBytes(left.chain, right.chain)

export const sameHistory = (left: ConfigHistoryEntry, right: ConfigHistoryEntry): boolean =>
  left.id === right.id &&
  left.date === right.date &&
  left.source === right.source &&
  left.summary === right.summary &&
  sameVersion(left.before, right.before) &&
  sameVersion(left.after, right.after)

const originKinds: ReadonlyArray<ConfigOriginKind> = ["created", "copied", "imported", "migration"]
const historySources: ReadonlyArray<ConfigHistorySource> = [
  "you",
  "import",
  "checkup",
  "gameSession",
  "restore",
  "migration",
]

// The reader of one file. Everything that is not as written ends in the same failure.
class Reader {
  readonly failure: ConfigProfileFailure
  constructor(failure: ConfigProfileFailure) {
    this.failure = failure
  }

  fail(): never {
    throw new ConfigProfileError(this.failure)
  }

  root(bytes: Uint8Array): JsonObject {
    let value: JsonValue
    try {
      value = parseJson(bytes)
    } catch {
      this.fail()
    }
    return this.object(value)
  }

  object(value: JsonValue | undefined): JsonObject {
    return isObject(value) ? value : this.fail()
  }

  text(value: JsonValue | undefined): string {
    return typeof value === "string" ? value : this.fail()
  }

  optionalText(value: JsonValue | undefined): string | undefined {
    return value === undefined || value === null ? undefined : this.text(value)
  }

  number(value: JsonValue | undefined): number {
    return typeof value === "number" && Number.isFinite(value) ? value : this.fail()
  }

  bytes(value: JsonValue | undefined): Uint8Array {
    return base64Bytes(this.text(value)) ?? this.fail()
  }

  optionalBytes(value: JsonValue | undefined): Uint8Array | null {
    return value === undefined || value === null ? null : this.bytes(value)
  }

  oneOf<Value extends string>(value: JsonValue | undefined, known: ReadonlyArray<Value>): Value {
    return known.find((item) => item === value) ?? this.fail()
  }

  texts(value: JsonValue | undefined): Array<string> {
    return Array.isArray(value) ? value.map((item: JsonValue) => this.text(item)) : this.fail()
  }

  textMap(value: JsonValue | undefined): Map<string, string> {
    return new Map(Object.entries(this.object(value)).map(([name, item]) => [name, this.text(item)]))
  }

  version(value: JsonValue | undefined): ConfigProfileVersion {
    const file = this.object(value)
    return {
      config: this.bytes(member(file, "config")),
      metadata: this.optionalBytes(member(file, "metadata")),
      chain: this.optionalBytes(member(file, "chain")),
    }
  }

  history(value: JsonValue | undefined): ConfigHistoryEntry {
    const file = this.object(value)
    const id = this.text(member(file, "id"))
    if (!isHistoryId(id)) {
      this.fail()
    }
    return {
      id,
      date: this.number(member(file, "date")),
      source: this.oneOf(member(file, "source"), historySources),
      summary: this.text(member(file, "summary")),
      before: {
        config: this.bytes(member(file, "beforeData")),
        metadata: this.optionalBytes(member(file, "beforeMetadata")),
        chain: this.optionalBytes(member(file, "beforeChain")),
      },
      after: {
        config: this.bytes(member(file, "data")),
        metadata: this.optionalBytes(member(file, "metadata")),
        chain: this.optionalBytes(member(file, "chain")),
      },
    }
  }
}

const encode = (value: JsonObject): Uint8Array => utf8Bytes(JSON.stringify(value))
// JSON.stringify drops members that are undefined, as the desktop launchers leave out empty ones.
const present = (values: Record<string, JsonValue | undefined>): JsonObject =>
  Object.fromEntries(
    Object.entries(values).filter((pair): pair is [string, JsonValue] => pair[1] !== undefined)
  )
const encoded = (bytes: Uint8Array | null): string | undefined => (bytes ? base64(bytes) : undefined)
const sortedObject = (values: ReadonlyMap<string, string>): JsonObject =>
  Object.fromEntries([...values].sort(([left], [right]) => compareText(left, right)))

function validMetadata(metadata: ConfigMetadata): boolean {
  return (
    metadata.displayName.trim() !== "" &&
    (metadata.dpi === null || (Number.isFinite(metadata.dpi) && metadata.dpi > 0))
  )
}

/** Reads studio.json. A loadout the game made has none and carries its folder's name. */
export function decodeMetadata(bytes: Uint8Array | null, id: string): ConfigMetadata {
  if (!bytes) {
    return newMetadata(id)
  }
  const read = new Reader("invalidMetadata")
  const file = read.root(bytes)
  if (member(file, "schemaVersion") !== 1) {
    read.fail()
  }
  const origin = read.object(member(file, "origin"))
  const source = read.optionalText(member(origin, "source"))
  const credit = read.optionalText(member(origin, "credit"))
  const dpi = member(file, "dpi")
  const metadata: ConfigMetadata = {
    displayName: read.text(member(file, "displayName")),
    locks: [...new Set(read.texts(member(file, "locks")))].sort(compareText),
    notes: read.textMap(member(file, "notes")),
    origin: {
      kind: read.oneOf(member(origin, "kind"), originKinds),
      ...(source !== undefined && { source }),
      ...(credit !== undefined && { credit }),
    },
    dpi: dpi === undefined || dpi === null ? null : read.number(dpi),
    lastImportedValues: read.textMap(member(file, "lastImportedValues")),
    chainDefinitions: read.optionalBytes(member(file, "chainDefinitions")),
  }
  return validMetadata(metadata) ? metadata : read.fail()
}

export function encodeMetadata(metadata: ConfigMetadata): Uint8Array {
  if (!validMetadata(metadata)) {
    throw new ConfigProfileError("invalidMetadata")
  }
  return encode(
    present({
      schemaVersion: 1,
      displayName: metadata.displayName,
      locks: [...new Set(metadata.locks)].sort(compareText),
      notes: sortedObject(metadata.notes),
      origin: present({
        kind: metadata.origin.kind,
        source: metadata.origin.source,
        credit: metadata.origin.credit,
      }),
      dpi: metadata.dpi ?? undefined,
      lastImportedValues: sortedObject(metadata.lastImportedValues),
      chainDefinitions: encoded(metadata.chainDefinitions),
    })
  )
}

const historyFile = (entry: ConfigHistoryEntry): JsonObject =>
  present({
    id: entry.id,
    date: entry.date,
    source: entry.source,
    summary: entry.summary,
    beforeData: base64(entry.before.config),
    data: base64(entry.after.config),
    beforeMetadata: encoded(entry.before.metadata),
    metadata: encoded(entry.after.metadata),
    beforeChain: encoded(entry.before.chain),
    chain: encoded(entry.after.chain),
  })

const versionFile = (version: ConfigProfileVersion): JsonObject =>
  present({
    config: base64(version.config),
    metadata: encoded(version.metadata),
    chain: encoded(version.chain),
  })

export function decodeHistory(bytes: Uint8Array): ConfigHistoryEntry {
  const read = new Reader("invalidHistory")
  return read.history(read.root(bytes))
}

export const encodeHistory = (entry: ConfigHistoryEntry): Uint8Array => encode(historyFile(entry))

export function decodeTransaction(bytes: Uint8Array): ConfigTransaction {
  const read = new Reader("invalidHistory")
  const file = read.root(bytes)
  if (member(file, "schemaVersion") !== 1) {
    read.fail()
  }
  const before = read.version(member(file, "before"))
  const after = read.version(member(file, "after"))
  const entry = read.history(member(file, "entry"))
  return sameVersion(entry.before, before) && sameVersion(entry.after, after)
    ? { before, after, entry }
    : read.fail()
}

export const encodeTransaction = ({ before, after, entry }: ConfigTransaction): Uint8Array =>
  encode({
    schemaVersion: 1,
    before: versionFile(before),
    after: versionFile(after),
    entry: historyFile(entry),
  })

export function decodeCompanion(bytes: Uint8Array): ConfigCompanion {
  const read = new Reader("invalidHistory")
  const file = read.root(bytes)
  if (member(file, "schemaVersion") !== 1) {
    read.fail()
  }
  const version = read.version(member(file, "version"))
  const entry = read.history(member(file, "entry"))
  if (!version.chain || !sameVersion(entry.before, version) || !sameVersion(entry.after, version)) {
    read.fail()
  }
  return { profileId: read.text(member(file, "profileID")), version, entry }
}

export const encodeCompanion = ({ profileId, version, entry }: ConfigCompanion): Uint8Array =>
  encode({ schemaVersion: 1, profileID: profileId, version: versionFile(version), entry: historyFile(entry) })
