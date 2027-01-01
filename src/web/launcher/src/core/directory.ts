import { base64, base64Bytes, compareText, hex, sameBytes, utf8Bytes } from "./bytes.ts"
import type { ConfigDialect } from "./config-document.ts"
import type { ConfigNames } from "./config-script.ts"
import {
  isDirectoryId,
  isPublicUrl,
  maximumDirectoryEntries,
  readDirectoryIndex,
  readPopularity,
} from "./directory-index.ts"
import type {
  ConfigDirectoryEntry,
  ConfigDirectoryIndex,
  ConfigDirectoryPopularity,
} from "./directory-index.ts"
import { ConfigImportError } from "./import-review.ts"
import type { ConfigImportBundle } from "./import-review.ts"
import { isInside, isPermittedUrl, pastedConfig } from "./import-source.ts"
import type { ConfigTextFetcher } from "./import-source.ts"
import { member, parseJson } from "./json.ts"
import type { JsonValue } from "./json.ts"
import type { SavedFiles } from "./saved-files.ts"
import { sha256 } from "./sha256.ts"

// Player Setups. The list counts only with a signature made by our own key, an older list never
// replaces a newer one, and a config must be the very file that the list names.

const directoryMessages = {
  invalidConfiguration: "The directory has no valid publication or trust configuration.",
  invalidSignature: "The directory signature could not be verified.",
  cannotVerify:
    "This browser cannot check the signature of Player Setups. Update the browser, then try again.",
  invalidIndex: "The directory index has invalid metadata or an unsupported version.",
  invalidCache: "The cached directory could not be verified.",
  identityMismatch: "The downloaded file is not the selected directory resource.",
  profileMismatch: "The config bytes differ from the signed directory entry.",
  missingEntry: "This entry is not in the verified directory.",
  rollback: "The directory response is older than the verified cache, or changes an existing revision.",
} as const
export type ConfigDirectoryFailure = keyof typeof directoryMessages

export class ConfigDirectoryError extends Error {
  readonly failure: ConfigDirectoryFailure
  constructor(failure: ConfigDirectoryFailure, options?: ErrorOptions) {
    super(directoryMessages[failure], options)
    this.failure = failure
  }
}

export interface ConfigDirectoryTrust {
  readonly indexUrl: string
  readonly signatureUrl: string
  /** An Ed25519 key of 32 bytes. */
  readonly publicKey: Uint8Array
  /** A second place with the same files. They need the same signature. */
  readonly mirrorRoot?: string
}

const productionRoot = "https://raw.githubusercontent.com/cod2unbound/cod2-configs/main/"
const publicKey = base64Bytes("iTOphG+NSxzT4k9BumMTP7h3Ui408zuH63b8S+3klSs=")
if (publicKey?.length !== 32) {
  throw new TypeError("Invalid catalogue verification key.")
}
export const productionDirectory: ConfigDirectoryTrust = {
  indexUrl: `${productionRoot}index.json`,
  signatureUrl: `${productionRoot}index.sig`,
  publicKey,
  mirrorRoot: "https://cod2unbound.com/setups/catalogue/",
}

export interface ConfigDirectorySnapshot {
  readonly index: ConfigDirectoryIndex
  readonly origin: "network" | "cache"
}

export interface ConfigDirectoryLoad {
  readonly snapshot: ConfigDirectorySnapshot | null
  readonly unavailableReason: string | null
  /** Why the list on screen is the saved one. */
  readonly refreshError: string | null
}

interface Publication {
  readonly bytes: Uint8Array
  readonly signature: Uint8Array
}

const cachePath = "player-setups.json"
const savedPath = "saved-setups.json"
const popularityPath = "player-setups-popularity.json"
const signatureSize = 64
const maximumIndexBytes = 1_048_576
const maximumPopularityBytes = 262_144
const maximumSavedBytes = 262_144

/** The snapshots that a signature stands behind, and whose. A lookalike made elsewhere is not in here. */
const verified = new WeakMap<ConfigDirectorySnapshot, ConfigDirectoryTrust>()

const parentOf = (url: string): string => new URL(".", url).href
const sameResource = (expected: string, actual: string): boolean =>
  isPermittedUrl(actual) && new URL(expected).href === new URL(actual).href
const sameTrust = (left: ConfigDirectoryTrust, right: ConfigDirectoryTrust): boolean =>
  sameResource(left.indexUrl, right.indexUrl) &&
  sameResource(left.signatureUrl, right.signatureUrl) &&
  sameBytes(left.publicKey, right.publicKey)
const statusOf = (error: unknown): number | null => (error instanceof ConfigImportError ? error.status : null)

/** No answer at all, as opposed to an answer that was refused or a load that the page itself stopped. */
const isUnreachable = (error: unknown): boolean =>
  !(error instanceof ConfigImportError || error instanceof ConfigDirectoryError) &&
  !(error instanceof Error && error.name === "AbortError")

export class ConfigDirectory {
  readonly #trust: ConfigDirectoryTrust | null
  readonly #files: SavedFiles
  readonly #fetcher: ConfigTextFetcher

  constructor(trust: ConfigDirectoryTrust | null, files: SavedFiles, fetcher: ConfigTextFetcher) {
    if (
      trust &&
      (!isPublicUrl(trust.indexUrl) ||
        !isPublicUrl(trust.signatureUrl) ||
        sameResource(trust.indexUrl, trust.signatureUrl) ||
        parentOf(trust.indexUrl) !== parentOf(trust.signatureUrl) ||
        (trust.mirrorRoot !== undefined && !isPublicUrl(trust.mirrorRoot)) ||
        trust.publicKey.length !== 32)
    ) {
      throw new ConfigDirectoryError("invalidConfiguration")
    }
    this.#trust = trust
    this.#files = files
    this.#fetcher = fetcher
  }

  /** The newest list, or the saved one when no server answers. */
  async load(): Promise<ConfigDirectoryLoad> {
    const trust = this.#trust
    if (!trust) {
      return {
        snapshot: null,
        unavailableReason: "Player setups aren’t available in this build.",
        refreshError: null,
      }
    }
    const cached = await this.cachedSnapshot()
    let publication: Publication
    try {
      publication = await this.#fetchPair(trust, trust.indexUrl, trust.signatureUrl, maximumIndexBytes)
    } catch (error) {
      const status = statusOf(error)
      if (
        !(error instanceof Error) ||
        !(isUnreachable(error) || (status !== null && (status >= 500 || cached)))
      ) {
        throw error
      }
      const unavailableReason = cached
        ? null
        : "The directory is unavailable and no verified offline copy exists."
      return { snapshot: cached, unavailableReason, refreshError: error.message }
    }
    const snapshot = await verify(trust, publication, "network")
    await this.#files.exclusive(async () => {
      // Another tab may have saved a newer list since.
      const latest = await this.#readCache(trust)
      if (
        latest &&
        (snapshot.index.revision < latest.snapshot.index.revision ||
          (snapshot.index.revision === latest.snapshot.index.revision &&
            !sameBytes(publication.bytes, latest.publication.bytes)))
      ) {
        throw new ConfigDirectoryError("rollback")
      }
      await this.#files.write(cachePath, encodeCache(trust.indexUrl, trust.signatureUrl, trust, publication))
    })
    return { snapshot, unavailableReason: null, refreshError: null }
  }

  async cachedSnapshot(): Promise<ConfigDirectorySnapshot | null> {
    const trust = this.#trust
    return trust && this.#files.exclusive(async () => (await this.#readCache(trust))?.snapshot ?? null)
  }

  /** Downloads the config of an entry and hands it to the import. Files it runs are not fetched: nobody signed them. */
  async loadProfile(
    id: string,
    snapshot: ConfigDirectorySnapshot,
    dialect: ConfigDialect,
    names: ConfigNames
  ): Promise<ConfigImportBundle> {
    this.#check(snapshot)
    const entry = findEntry(snapshot, id) ?? missing()
    const data = await this.#fetch(entry.configUrl, entry.byteCount)
    if (data.length !== entry.byteCount || hex(sha256(data)) !== entry.sha256) {
      throw new ConfigDirectoryError("profileMismatch")
    }
    const source = {
      kind: "https",
      originalUrl: entry.sourceUrl,
      rootUrl: parentOf(entry.configUrl),
      fetchedUrl: entry.configUrl,
    } as const
    return { ...pastedConfig(data, dialect, names), source }
  }

  /** The setups the player saved. The entry is null when the list no longer has it. */
  saved(
    snapshot: ConfigDirectorySnapshot
  ): Promise<Array<{ readonly id: string; readonly entry: ConfigDirectoryEntry | null }>> {
    this.#check(snapshot)
    return this.#files.exclusive(async () =>
      [...(await this.#readSaved())].sort(compareText).map((id) => ({ id, entry: findEntry(snapshot, id) }))
    )
  }

  setSaved(id: string, saved: boolean, snapshot: ConfigDirectorySnapshot): Promise<void> {
    this.#check(snapshot)
    if (!isDirectoryId(id) || (saved && !findEntry(snapshot, id))) {
      missing()
    }
    return this.#files.exclusive(async () => {
      const ids = await this.#readSaved()
      if (saved) {
        ids.add(id)
      } else {
        ids.delete(id)
      }
      if (ids.size > maximumDirectoryEntries) {
        throw new ConfigDirectoryError("invalidCache")
      }
      await this.#files.write(
        savedPath,
        utf8Bytes(JSON.stringify({ schemaVersion: 1, ids: [...ids].sort(compareText) }))
      )
    })
  }

  /** How often setups were imported and viewed, or null. Never a reason to fail: the list works without it. */
  async popularity(): Promise<ConfigDirectoryPopularity | null> {
    const trust = this.#trust
    if (!trust) {
      return null
    }
    const url = new URL("popularity.json", trust.indexUrl).href
    const signatureUrl = new URL("popularity.sig", trust.indexUrl).href
    const read = async (publication: Publication): Promise<ConfigDirectoryPopularity | null> =>
      publication.bytes.length <= maximumPopularityBytes && (await isSigned(trust, publication))
        ? readPopularity(publication.bytes)
        : null
    const cached = () =>
      this.#files.exclusive(async () => {
        const bytes = await this.#files.read(popularityPath)
        const publication = bytes && decodeCache(bytes, maximumPopularityBytes, url, signatureUrl, trust)
        return publication && read(publication)
      })
    try {
      const publication = await this.#fetchPair(trust, url, signatureUrl, maximumPopularityBytes)
      const figures = await read(publication)
      if (figures) {
        // The figures are good without a place to keep them.
        await this.#files
          .exclusive(() =>
            this.#files.write(popularityPath, encodeCache(url, signatureUrl, trust, publication))
          )
          .catch(() => undefined)
        return figures
      }
    } catch (error) {
      if (error instanceof Error && error.name === "AbortError") {
        throw error
      }
    }
    return cached().catch(() => null)
  }

  #check(snapshot: ConfigDirectorySnapshot): void {
    const trust = verified.get(snapshot)
    if (!trust || !this.#trust || !sameTrust(this.#trust, trust)) {
      throw new ConfigDirectoryError("invalidConfiguration")
    }
  }

  /** The list and its signature from one server: a pair put together from two would never match. */
  async #fetchPair(
    trust: ConfigDirectoryTrust,
    url: string,
    signatureUrl: string,
    limit: number
  ): Promise<Publication> {
    const read = async (index: string, signature: string): Promise<Publication> => ({
      bytes: await this.#fetch(index, limit),
      signature: await this.#fetch(signature, signatureSize),
    })
    try {
      return await read(url, signatureUrl)
    } catch (error) {
      if (trust.mirrorRoot === undefined || !(isUnreachable(error) || (statusOf(error) ?? 0) >= 400)) {
        throw error
      }
      const mirror = `${trust.mirrorRoot.replace(/\/+$/, "")}/`
      const there = (address: string): string => mirror + (new URL(address).pathname.split("/").at(-1) ?? "")
      return read(there(url), there(signatureUrl))
    }
  }

  async #fetch(url: string, maximumBytes: number): Promise<Uint8Array> {
    const root = parentOf(url)
    const { data, finalUrl } = await this.#fetcher({
      url,
      maximumBytes,
      allows: (address) => isInside(root, address),
    })
    if (!sameResource(url, finalUrl)) {
      throw new ConfigDirectoryError("identityMismatch")
    }
    if (data.length > maximumBytes) {
      throw new ConfigImportError("tooLarge")
    }
    return data
  }

  async #readCache(
    trust: ConfigDirectoryTrust
  ): Promise<{ snapshot: ConfigDirectorySnapshot; publication: Publication } | null> {
    const bytes = await this.#files.read(cachePath)
    if (!bytes) {
      return null
    }
    try {
      const publication = decodeCache(bytes, maximumIndexBytes, trust.indexUrl, trust.signatureUrl, trust)
      return publication && { publication, snapshot: await verify(trust, publication, "cache") }
    } catch (error) {
      if (!(error instanceof ConfigDirectoryError) || error.failure === "cannotVerify") {
        throw error
      }
      await this.#files.remove(cachePath)
      return null
    }
  }

  async #readSaved(): Promise<Set<string>> {
    const bytes = await this.#files.read(savedPath)
    if (!bytes) {
      return new Set()
    }
    const record = parseCache(bytes, maximumSavedBytes)
    const ids = member(record, "ids")
    if (
      member(record, "schemaVersion") !== 1 ||
      !Array.isArray(ids) ||
      ids.length > maximumDirectoryEntries
    ) {
      throw new ConfigDirectoryError("invalidCache")
    }
    return new Set(
      ids.map((id: JsonValue) => {
        if (typeof id !== "string" || !isDirectoryId(id)) {
          throw new ConfigDirectoryError("invalidCache")
        }
        return id
      })
    )
  }
}

const findEntry = ({ index }: ConfigDirectorySnapshot, id: string): ConfigDirectoryEntry | null =>
  index.entries.find((entry) => entry.id === id) ?? null

function missing(): never {
  throw new ConfigDirectoryError("missingEntry")
}

async function isSigned(
  { publicKey }: ConfigDirectoryTrust,
  { bytes, signature }: Publication
): Promise<boolean> {
  if (signature.length !== signatureSize) {
    return false
  }
  // The copies are plain buffers, which is what the browser's functions take.
  let key: CryptoKey
  try {
    key = await crypto.subtle.importKey("raw", new Uint8Array(publicKey), "Ed25519", false, ["verify"])
  } catch (error) {
    throw new ConfigDirectoryError("cannotVerify", { cause: error })
  }
  return crypto.subtle.verify("Ed25519", key, new Uint8Array(signature), new Uint8Array(bytes))
}

async function verify(
  trust: ConfigDirectoryTrust,
  publication: Publication,
  origin: ConfigDirectorySnapshot["origin"]
): Promise<ConfigDirectorySnapshot> {
  if (publication.bytes.length > maximumIndexBytes || !(await isSigned(trust, publication))) {
    throw new ConfigDirectoryError("invalidSignature")
  }
  let index: ConfigDirectoryIndex
  try {
    index = readDirectoryIndex(publication.bytes)
  } catch (error) {
    throw new ConfigDirectoryError("invalidIndex", { cause: error })
  }
  const snapshot = { index, origin }
  verified.set(snapshot, trust)
  return snapshot
}

const encodeCache = (
  indexURL: string,
  signatureURL: string,
  { publicKey }: ConfigDirectoryTrust,
  { bytes, signature }: Publication
): Uint8Array =>
  utf8Bytes(
    JSON.stringify({
      schemaVersion: 1,
      indexURL,
      signatureURL,
      publicKey: base64(publicKey),
      index: base64(bytes),
      signature: base64(signature),
    })
  )

function parseCache(bytes: Uint8Array, limit: number): JsonValue {
  if (bytes.length > limit) {
    throw new ConfigDirectoryError("invalidCache")
  }
  try {
    return parseJson(bytes)
  } catch (error) {
    throw new ConfigDirectoryError("invalidCache", { cause: error })
  }
}

/** The saved files, or null when they were saved for another address or key. */
function decodeCache(
  data: Uint8Array,
  limit: number,
  indexUrl: string,
  signatureUrl: string,
  { publicKey }: ConfigDirectoryTrust
): Publication | null {
  const record = parseCache(data, limit * 2)
  const text = (name: string): string => {
    const value = member(record, name)
    if (typeof value !== "string") {
      throw new ConfigDirectoryError("invalidCache")
    }
    return value
  }
  const [key, bytes, signature] = ["publicKey", "index", "signature"].map((name) => base64Bytes(text(name)))
  if (member(record, "schemaVersion") !== 1 || !key || !bytes || !signature) {
    throw new ConfigDirectoryError("invalidCache")
  }
  return sameResource(indexUrl, text("indexURL")) &&
    sameResource(signatureUrl, text("signatureURL")) &&
    sameBytes(key, publicKey)
    ? { bytes, signature }
    : null
}
