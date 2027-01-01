import { utf8Bytes } from "./bytes.ts"
import { isDay } from "./day.ts"
import { isDigest } from "./directory-index.ts"
import { isObject, member, parseJson } from "./json.ts"
import type { JsonValue } from "./json.ts"
import { isProfileId } from "./profile.ts"
import type { SavedFiles } from "./saved-files.ts"
import { isShareUrl } from "./share.ts"
import type { ConfigShareReceipt } from "./share.ts"

// What was shared from here, with the token that takes each one back. A file that cannot be
// read is never written over: the tokens in it exist nowhere else.

export interface ConfigShareRecord extends ConfigShareReceipt {
  readonly sent: string
  readonly sha256: string
  readonly name: string
}

export interface ConfigShareRecordFile {
  /** The name used last. */
  readonly name: string | null
  /** By loadout, in lower case. */
  readonly loadouts: ReadonlyMap<string, ConfigShareRecord>
}

const path = "shared-setups.json"
const unreadable = (): never => {
  throw Error("The saved shared setup records could not be read.")
}

const sameRecord = (left: ConfigShareRecord, right: ConfigShareRecord): boolean =>
  left.request === right.request &&
  left.url === right.url &&
  left.token === right.token &&
  left.sent === right.sent &&
  left.sha256 === right.sha256 &&
  left.name === right.name

function readRecord(value: JsonValue): ConfigShareRecord {
  const [request, url, token, sent, sha256, name] = ["request", "url", "token", "sent", "sha256", "name"].map(
    (key) => member(value, key)
  )
  if (
    typeof request !== "number" ||
    !Number.isSafeInteger(request) ||
    typeof url !== "string" ||
    !isShareUrl(url, request) ||
    typeof token !== "string" ||
    !isDigest(token) ||
    typeof sent !== "string" ||
    !isDay(sent) ||
    typeof sha256 !== "string" ||
    !isDigest(sha256) ||
    typeof name !== "string"
  ) {
    return unreadable()
  }
  return { request, url, token, sent, sha256, name }
}

function decode(bytes: Uint8Array | null): ConfigShareRecordFile {
  if (!bytes) {
    return { name: null, loadouts: new Map() }
  }
  let root: JsonValue
  try {
    root = parseJson(bytes)
  } catch {
    return unreadable()
  }
  const name = member(root, "name") ?? null
  const loadouts = member(root, "loadouts")
  if (member(root, "version") !== 1 || !isObject(loadouts) || (name !== null && typeof name !== "string")) {
    return unreadable()
  }
  return {
    name,
    loadouts: new Map(
      Object.entries(loadouts).map(([id, value]) => [
        isProfileId(id) && id === id.toLowerCase() ? id : unreadable(),
        readRecord(value),
      ])
    ),
  }
}

const encode = ({ name, loadouts }: ConfigShareRecordFile): Uint8Array =>
  utf8Bytes(
    JSON.stringify({ version: 1, ...(name === null ? {} : { name }), loadouts: Object.fromEntries(loadouts) })
  )

export class ConfigShareRecords {
  readonly #files: SavedFiles

  constructor(files: SavedFiles) {
    this.#files = files
  }

  load(): Promise<ConfigShareRecordFile> {
    return this.#files.exclusive(() => this.#read())
  }

  remember(loadout: string, record: ConfigShareRecord): Promise<void> {
    return this.#files.exclusive(async () => {
      const { loadouts } = await this.#read()
      await this.#files.write(
        path,
        encode({ name: record.name, loadouts: new Map([...loadouts, [loadout.toLowerCase(), record]]) })
      )
    })
  }

  /** Forgets a record unless the loadout was shared again since. Says whether it did. */
  forget(loadout: string, expected: ConfigShareRecord): Promise<boolean> {
    return this.#files.exclusive(async () => {
      const { name, loadouts } = await this.#read()
      const current = loadouts.get(loadout.toLowerCase())
      if (!current || !sameRecord(current, expected)) {
        return false
      }
      await this.#files.write(
        path,
        encode({ name, loadouts: new Map([...loadouts].filter(([id]) => id !== loadout.toLowerCase())) })
      )
      return true
    })
  }

  async #read(): Promise<ConfigShareRecordFile> {
    return decode(await this.#files.read(path))
  }
}
