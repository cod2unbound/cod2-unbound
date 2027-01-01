import { base64, compareText, sameBytes, utf8Bytes } from "./bytes.ts"
import { chainFileName } from "./chains.ts"
import { ConfigDocument, tokenize } from "./config-document.ts"
import type { ConfigDialect } from "./config-document.ts"
import type { ConfigImportReceipt, ConfigImportStore, ConfigImportWrite } from "./import-session.ts"
import {
  ConfigProfileError,
  decodeCompanion,
  decodeHistory,
  decodeMetadata,
  decodeTransaction,
  encodeCompanion,
  encodeHistory,
  encodeMetadata,
  encodeTransaction,
  historySeconds,
  isHistoryId,
  isProfileId,
  newMetadata,
  sameHistory,
  sameVersion,
} from "./profile.ts"
import type {
  ConfigHistoryEntry,
  ConfigHistorySource,
  ConfigMetadata,
  ConfigProfile,
  ConfigProfileFailure,
  ConfigProfileRead,
  ConfigProfileVersion,
  ConfigTransaction,
} from "./profile.ts"
import type { SavedFolders } from "./saved-files.ts"

// The loadouts in the game's own folder, laid out as the desktop launchers keep them. A change
// is written down in a journal first, so one that stops halfway is finished at the next read.

const players = "main/players"
const activePath = `${players}/active.txt`
const historyRetention = 50

export interface ConfigProfileListing extends ConfigProfile {
  /** Why this loadout cannot be read, or null. */
  readonly problem: string | null
}

export interface ConfigSelection {
  readonly profileId: string | null
  /** active.txt as it is. Hand it back to `select`, which refuses when it changed since. */
  readonly bytes: Uint8Array | null
}

export interface ConfigRecovery {
  readonly profileId: string
  readonly current: ConfigProfileVersion
  readonly journal: Uint8Array
}

export interface RemovedProfile {
  readonly id: string
  readonly version: ConfigProfileVersion
  readonly history: ReadonlyArray<ConfigHistoryEntry>
}

export interface ConfigProfileStoreOptions {
  readonly gameIsRunning?: () => boolean
  /** An edit that is not saved yet. An import waits for it. */
  readonly hasDraft?: () => boolean
  readonly now?: () => Date
}

const conflict = (): never => fail("conflict")
function fail(failure: ConfigProfileFailure): never {
  throw new ConfigProfileError(failure)
}

const folderOf = (id: string): string => (isProfileId(id) ? `${players}/${id}` : fail("invalidIdentifier"))
const configPath = (id: string): string => `${folderOf(id)}/config_mp.cfg`
const metadataPath = (id: string): string => `${folderOf(id)}/studio.json`
const journalPath = (id: string): string => `${folderOf(id)}/.studio-transaction.json`
const stashPath = (id: string): string => `${folderOf(id)}/.studio-advanced-binds.cfg`
const chainPath = (id: string): string => `main/${chainFileName(id)}`
const historyPath = (folder: string, entryId: string): string => `${folder}/history/${entryId}.json`
const connectionPath = `${players}/.studio-connection.json`
/** A copy made for one connection. It is never one of the player's loadouts. */
const isConnectionCopy = (id: string): boolean => /^csconn[0-9a-f]{32}$/.test(id)
const sameId = (left: string, right: string | null): boolean => left.toLowerCase() === right?.toLowerCase()

export class ConfigProfileStore implements ConfigImportStore {
  readonly dialect: ConfigDialect
  readonly #files: SavedFolders
  readonly #options: ConfigProfileStoreOptions

  constructor(files: SavedFolders, dialect: ConfigDialect, options: ConfigProfileStoreOptions = {}) {
    this.#files = files
    this.dialect = dialect
    this.#options = options
  }

  /**
   * Chooses what the next game plays with on one server: this loadout, or a copy of it that has other values. A record
   * of the player's own choice stays behind until the game is over (Cod2Fs.settleConnection puts it back). Answers the
   * record's name, for the start that may use it.
   */
  stageConnection(
    id: string,
    expected: ConfigProfileVersion,
    values: ReadonlyMap<string, string>
  ): Promise<string> {
    return this.#change(async () => {
      const { document, metadata, version } = await this.#readExpected(id, expected)
      const { bytes } = await this.#selection()
      if (!bytes) {
        return fail("missingProfile")
      }
      if (await this.#files.read(connectionPath)) {
        return conflict()
      }
      const name = crypto.randomUUID()
      const copy = values.size > 0 ? `csconn${name.replaceAll("-", "")}` : null
      await this.#write(
        connectionPath,
        utf8Bytes(
          JSON.stringify({ schemaVersion: 1, id: name, before: base64(bytes), applied: copy ?? id, copy })
        )
      )
      if (copy !== null) {
        const changed = [...values].reduce(
          (edited, [setting, value]) => edited.setSetting(setting, value),
          document
        )
        const details = encodeMetadata({ ...metadata, origin: { kind: "copied", source: id } })
        await this.#create(
          copy,
          { config: this.#checked(changed).bytes, metadata: details, chain: version.chain },
          "you",
          "Copied loadout"
        )
      }
      await this.#write(activePath, utf8Bytes(copy ?? id))
      return name
    })
  }

  /** Every loadout, also one whose files cannot be read. */
  list(): Promise<Array<ConfigProfileListing>> {
    return this.#files.exclusive(async () => {
      const profileId = await this.#chosen()
      const result: Array<ConfigProfileListing> = []
      const order = new Intl.Collator(undefined, { numeric: true, sensitivity: "accent" })
      for (const id of (await this.#own()).sort(order.compare)) {
        const listing = { id, displayName: id, isActive: sameId(id, profileId), problem: null }
        try {
          await this.#recover(id)
          if (!(await this.#files.read(configPath(id)))) {
            continue
          }
          const { displayName } = decodeMetadata(await this.#files.read(metadataPath(id)), id)
          result.push({ ...listing, displayName })
        } catch (error) {
          if (!(error instanceof Error)) {
            throw error
          }
          result.push({
            ...listing,
            problem: error instanceof DOMException ? "This loadout can’t be read." : error.message,
          })
        }
      }
      return result
    })
  }

  read(id: string): Promise<ConfigProfileRead> {
    return this.#files.exclusive(() => this.#read(id))
  }

  selection(): Promise<ConfigSelection> {
    return this.#files.exclusive(() => this.#selection())
  }

  select(id: string, expected: Uint8Array | null): Promise<void> {
    return this.#change(async () => {
      await this.#read(id)
      if (!sameBytes((await this.#selection()).bytes, expected)) {
        conflict()
      }
      await this.#write(activePath, utf8Bytes(id))
    })
  }

  /**
   * Chooses a loadout when some are there and none is chosen, as after their folders were copied in.
   * The only one is taken; of several the player must name one. Answers null when there is nothing to do.
   */
  adopt(id: string | null = null): Promise<string | null> {
    return this.#change(async () => {
      if ((await this.#selection()).profileId !== null) {
        return null
      }
      const found: Array<string> = []
      for (const name of await this.#own()) {
        if (await this.#files.read(configPath(name))) {
          found.push(name)
        }
      }
      if (found.length === 0) {
        return null
      }
      const chosen = id ?? (found.length === 1 ? found[0] : fail("chooseLoadout"))
      await this.#read(chosen)
      await this.#write(activePath, utf8Bytes(chosen))
      return chosen
    })
  }

  create(
    id: string,
    displayName: string,
    document: ConfigDocument,
    metadata: ConfigMetadata = newMetadata(displayName)
  ): Promise<ConfigProfileRead> {
    return this.#change(async () => {
      const version = {
        config: this.#checked(document).bytes,
        metadata: encodeMetadata({ ...metadata, displayName }),
        chain: null,
      }
      await this.#create(id, version, "you", "Created loadout")
      return this.#read(id)
    })
  }

  duplicate(
    id: string,
    newId: string,
    displayName: string,
    expected: ConfigProfileVersion
  ): Promise<ConfigProfileRead> {
    return this.#change(async () => {
      const { version, metadata } = await this.#readExpected(id, expected)
      const copied = encodeMetadata({ ...metadata, displayName, origin: { kind: "copied", source: id } })
      await this.#create(newId, { ...version, metadata: copied }, "you", "Copied loadout")
      return this.#read(newId)
    })
  }

  /** Saves an edited config, and its details when they are given. */
  update(
    id: string,
    document: ConfigDocument,
    expected: ConfigProfileVersion,
    metadata: ConfigMetadata | null,
    summary: string,
    source: ConfigHistorySource = "you"
  ): Promise<ConfigHistoryEntry> {
    const details = metadata ? encodeMetadata(metadata) : expected.metadata
    return this.#change(() =>
      this.#update(
        id,
        expected,
        { ...expected, config: this.#checked(document).bytes, metadata: details },
        source,
        summary
      )
    )
  }

  /** Saves a version with its helper file, as `chainEditVersion` makes one. */
  updateVersion(
    id: string,
    version: ConfigProfileVersion,
    expected: ConfigProfileVersion,
    summary: string,
    source: ConfigHistorySource = "you"
  ): Promise<ConfigHistoryEntry> {
    return this.#change(() => this.#update(id, expected, version, source, summary))
  }

  commitReviewed({
    profileId,
    document,
    metadata,
    expected,
    summary,
    operationId,
  }: ConfigImportWrite): Promise<ConfigImportReceipt> {
    return this.#change(async () => {
      if (this.#options.hasDraft?.()) {
        conflict()
      }
      if (!isHistoryId(operationId)) {
        fail("invalidHistory")
      }
      const target = {
        config: this.#checked(document).bytes,
        metadata: encodeMetadata(metadata),
        chain: expected?.chain ?? null,
      }
      if (await this.#exists(profileId)) {
        await this.#recover(profileId)
        const entry = (await this.#history(folderOf(profileId))).find((item) => item.id === operationId)
        if (entry) {
          if (
            entry.source !== "import" ||
            entry.summary !== summary ||
            !sameVersion(entry.before, expected ?? target) ||
            !sameVersion(entry.after, target)
          ) {
            conflict()
          }
          return { profileId, entry }
        }
      }
      const entry = expected
        ? await this.#update(profileId, expected, target, "import", summary, operationId)
        : await this.#create(profileId, target, "import", summary, operationId)
      return { profileId, entry }
    })
  }

  /** Newest first. */
  history(id: string): Promise<Array<ConfigHistoryEntry>> {
    return this.#files.exclusive(async () => {
      await this.#recover(id)
      await this.#version(id)
      return this.#history(folderOf(id))
    })
  }

  saveSnapshot(id: string, expected: ConfigProfileVersion): Promise<ConfigHistoryEntry> {
    return this.#change(() => this.#update(id, expected, expected, "you", "Saved a snapshot"))
  }

  restore(
    id: string,
    entryId: string,
    expected: ConfigProfileVersion,
    revision: "before" | "after" = "after"
  ): Promise<ConfigHistoryEntry> {
    return this.#change(async () => {
      await this.#recover(id)
      const entry =
        (await this.#history(folderOf(id))).find((item) => item.id === entryId) ?? fail("invalidHistory")
      decodeMetadata(entry[revision].metadata, id)
      return this.#update(id, expected, entry[revision], "restore", "Restored snapshot")
    })
  }

  /** Notes what the game itself saved while it ran. Safe to call twice for one session. */
  recordGameSession(
    id: string,
    before: ConfigProfileVersion,
    sessionId: string,
    summary = "Game session"
  ): Promise<void> {
    return this.#change(async () => {
      if (!isHistoryId(sessionId)) {
        fail("invalidHistory")
      }
      const { version } = await this.#read(id)
      if (sameVersion(version, before)) {
        return
      }
      const recorded = (await this.#history(folderOf(id))).find((entry) => entry.id === sessionId)
      if (recorded) {
        if (recorded.source !== "gameSession" || !sameVersion(recorded.before, before)) {
          conflict()
        }
        return
      }
      await this.#write(
        historyPath(folderOf(id), sessionId),
        encodeHistory(this.#entry("gameSession", summary, before, version, sessionId))
      )
      await this.#prune(id)
    })
  }

  /** An interrupted change that cannot be finished, because the files changed since. */
  inspectRecovery(id: string): Promise<ConfigRecovery> {
    return this.#files.exclusive(async () => ({
      profileId: id,
      current: await this.#version(id),
      journal: (await this.#files.read(journalPath(id))) ?? conflict(),
    }))
  }

  /** Gives up the interrupted change for the files as they are. The change itself is kept under recovery/. */
  keepDiskVersion({ profileId: id, current, journal }: ConfigRecovery): Promise<void> {
    return this.#change(async () => {
      const check = async () => {
        if (
          !sameBytes(await this.#files.read(journalPath(id)), journal) ||
          !sameVersion(await this.#version(id), current)
        ) {
          conflict()
        }
      }
      await check()
      const { entry } = decodeTransaction(journal)
      const archive = `${folderOf(id)}/recovery/${entry.id}.json`
      const saved = await this.#files.read(archive)
      if (!saved) {
        await this.#write(archive, journal)
      } else if (!sameBytes(saved, journal)) {
        conflict()
      }
      await check()
      const staged = historyPath(folderOf(id), entry.id)
      const snapshot = await this.#files.read(staged)
      if (snapshot) {
        if (!sameHistory(decodeHistory(snapshot), entry)) {
          conflict()
        }
        await this.#remove(staged)
      }
      await check()
      await this.#remove(journalPath(id))
    })
  }

  /** Removes a loadout that is not the chosen one. A page has no bin, so what it returns is what brings it back. */
  remove(id: string, expected: ConfigProfileVersion): Promise<RemovedProfile> {
    return this.#change(async () => {
      const { version } = await this.#readExpected(id, expected)
      if (sameId(id, (await this.#selection()).profileId)) {
        fail("inUse")
      }
      const history = await this.#history(folderOf(id))
      // The helper file first moves in with the loadout, so a removal that stops halfway loses nothing.
      if (version.chain) {
        await this.#write(stashPath(id), version.chain)
        await this.#remove(chainPath(id))
      }
      this.#checkWritable()
      await this.#files.removeFolder(folderOf(id))
      return { id, version, history }
    })
  }

  restoreRemoved({ id, version, history }: RemovedProfile): Promise<ConfigProfileRead> {
    return this.#change(async () => {
      const details = version.metadata ?? encodeMetadata(decodeMetadata(null, id))
      await this.#create(
        id,
        { ...version, metadata: details },
        "restore",
        "Restored loadout",
        undefined,
        history
      )
      return this.#read(id)
    })
  }

  #change<Result>(run: () => Promise<Result>): Promise<Result> {
    return this.#files.exclusive(() => {
      this.#checkWritable()
      return run()
    })
  }

  #checkWritable(): void {
    if (this.#options.gameIsRunning?.()) {
      fail("gameRunning")
    }
  }

  #write(path: string, data: Uint8Array): Promise<void> {
    this.#checkWritable()
    return this.#files.write(path, data)
  }

  #remove(path: string): Promise<void> {
    this.#checkWritable()
    return this.#files.remove(path)
  }

  #replace(path: string, data: Uint8Array | null): Promise<void> {
    return data ? this.#write(path, data) : this.#remove(path)
  }

  #checked(document: ConfigDocument): ConfigDocument {
    return document.dialect === this.dialect ? document : conflict()
  }

  async #exists(id: string): Promise<boolean> {
    folderOf(id)
    return (await this.#files.folders(players)).some((name) => sameId(name, id))
  }

  async #own(): Promise<Array<string>> {
    return (await this.#files.folders(players)).filter((id) => isProfileId(id) && !isConnectionCopy(id))
  }

  /** The loadout in use. While a game plays with a copy it is the one the copy was made of. */
  async #chosen(): Promise<string | null> {
    const { profileId } = await this.#selection()
    if (profileId === null || !isConnectionCopy(profileId)) {
      return profileId
    }
    const metadata = await this.#files.read(metadataPath(profileId))
    return metadata && (decodeMetadata(metadata, profileId).origin.source ?? null)
  }

  async #selection(): Promise<ConfigSelection> {
    const bytes = await this.#files.read(activePath)
    const name = bytes && (tokenize(bytes, "stock").tokens[0]?.text ?? null)
    return { bytes, profileId: name !== null && isProfileId(name) ? name : null }
  }

  async #version(id: string): Promise<ConfigProfileVersion> {
    return {
      config: (await this.#files.read(configPath(id))) ?? fail("missingProfile"),
      metadata: await this.#files.read(metadataPath(id)),
      chain: await this.#files.read(chainPath(id)),
    }
  }

  async #read(id: string): Promise<ConfigProfileRead> {
    await this.#recover(id)
    const version = await this.#version(id)
    const metadata = decodeMetadata(version.metadata, id)
    return {
      profile: { id, displayName: metadata.displayName, isActive: sameId(id, await this.#chosen()) },
      document: new ConfigDocument(version.config, this.dialect),
      metadata,
      version,
    }
  }

  async #readExpected(id: string, expected: ConfigProfileVersion): Promise<ConfigProfileRead> {
    const read = await this.#read(id)
    return sameVersion(read.version, expected) ? read : conflict()
  }

  #entry(
    source: ConfigHistorySource,
    summary: string,
    before: ConfigProfileVersion,
    after: ConfigProfileVersion,
    id: string = crypto.randomUUID()
  ): ConfigHistoryEntry {
    return { id, date: historySeconds(this.#options.now?.() ?? new Date()), source, summary, before, after }
  }

  /** Builds the loadout under another name and moves it into place, so it is there whole or not at all. */
  async #create(
    id: string,
    version: ConfigProfileVersion,
    source: ConfigHistorySource,
    summary: string,
    entryId?: string,
    history: ReadonlyArray<ConfigHistoryEntry> = []
  ): Promise<ConfigHistoryEntry> {
    const target = folderOf(id)
    const companionPath = `${players}/.studio-companion-${chainFileName(id)}.json`
    const record = await this.#files.read(companionPath)
    const intent = record && decodeCompanion(record)
    if (
      intent &&
      (intent.profileId !== id ||
        !sameVersion(intent.version, version) ||
        intent.entry.source !== source ||
        intent.entry.summary !== summary)
    ) {
      conflict()
    }
    if (await this.#exists(id)) {
      if (!intent) {
        return fail("alreadyExists")
      }
      if (
        !sameVersion(await this.#version(id), version) ||
        !(await this.#history(target)).some((entry) => sameHistory(entry, intent.entry))
      ) {
        conflict()
      }
      await this.#remove(companionPath)
      return intent.entry
    }
    const priorChain = await this.#files.read(chainPath(id))
    if (priorChain && (!intent || !sameBytes(priorChain, version.chain))) {
      conflict()
    }

    const staging = `${players}/.studio-create-${crypto.randomUUID().replaceAll("-", "")}`
    const entry = intent?.entry ?? this.#entry(source, summary, version, version, entryId)
    try {
      for (const item of [entry, ...history]) {
        await this.#write(historyPath(staging, item.id), encodeHistory(item))
      }
      await this.#write(`${staging}/config_mp.cfg`, version.config)
      if (version.metadata) {
        await this.#write(`${staging}/studio.json`, version.metadata)
      }
      if (version.chain) {
        if (!intent) {
          await this.#write(companionPath, encodeCompanion({ profileId: id, version, entry }))
        }
        if (!priorChain) {
          await this.#write(chainPath(id), version.chain)
        }
      }
      this.#checkWritable()
      await this.#files.moveFolder(staging, target)
    } catch (error) {
      // The first problem is the one to report.
      await this.#files.removeFolder(staging).catch(() => undefined)
      throw error
    }
    if (version.chain) {
      await this.#remove(companionPath)
    }
    return entry
  }

  async #update(
    id: string,
    expected: ConfigProfileVersion,
    after: ConfigProfileVersion,
    source: ConfigHistorySource,
    summary: string,
    entryId?: string
  ): Promise<ConfigHistoryEntry> {
    await this.#readExpected(id, expected)
    await this.#history(folderOf(id))
    const transaction = {
      before: expected,
      after,
      entry: this.#entry(source, summary, expected, after, entryId),
    }
    await this.#write(journalPath(id), encodeTransaction(transaction))
    await this.#finish(id, transaction)
    return transaction.entry
  }

  async #recover(id: string): Promise<void> {
    const stash = await this.#files.read(stashPath(id))
    if (stash && !this.#options.gameIsRunning?.()) {
      const chain = await this.#files.read(chainPath(id))
      if (!chain) {
        await this.#write(chainPath(id), stash)
      } else if (!sameBytes(chain, stash)) {
        conflict()
      }
      await this.#remove(stashPath(id))
    }
    const journal = await this.#files.read(journalPath(id))
    if (!journal) {
      return
    }
    this.#checkWritable()
    const transaction = decodeTransaction(journal)
    checkRecoverable(await this.#version(id), transaction)
    await this.#finish(id, transaction)
  }

  async #finish(id: string, transaction: ConfigTransaction): Promise<void> {
    const { after, before, entry } = transaction
    const folder = folderOf(id)
    await this.#history(folder)
    const saved = await this.#files.read(historyPath(folder, entry.id))
    if (!saved) {
      await this.#write(historyPath(folder, entry.id), encodeHistory(entry))
    } else if (!sameHistory(decodeHistory(saved), entry)) {
      conflict()
    }

    // The helper file goes in before the config that runs it.
    const current = await this.#version(id)
    checkRecoverable(current, transaction)
    if (!sameBytes(current.chain, after.chain)) {
      await this.#replace(chainPath(id), after.chain)
    }
    if (!sameVersion(await this.#version(id), { ...current, chain: after.chain })) {
      conflict()
    }
    if (!sameBytes(current.config, after.config)) {
      await this.#write(configPath(id), after.config)
    }
    const written = await this.#version(id)
    if (
      !sameBytes(written.config, after.config) ||
      !sameBytes(written.chain, after.chain) ||
      (!sameBytes(written.metadata, before.metadata) && !sameBytes(written.metadata, after.metadata))
    ) {
      conflict()
    }
    if (!sameBytes(written.metadata, after.metadata)) {
      await this.#replace(metadataPath(id), after.metadata)
    }
    if (!sameVersion(await this.#version(id), after)) {
      conflict()
    }
    await this.#prune(id)
    await this.#remove(journalPath(id))
  }

  async #history(folder: string): Promise<Array<ConfigHistoryEntry>> {
    const history: Array<ConfigHistoryEntry> = []
    for (const name of await this.#files.files(`${folder}/history`)) {
      if (!name.endsWith(".json")) {
        continue
      }
      const id = name.slice(0, -5)
      const bytes = isHistoryId(id) ? await this.#files.read(historyPath(folder, id)) : null
      const entry = bytes ? decodeHistory(bytes) : fail("invalidHistory")
      history.push(entry.id === id ? entry : fail("invalidHistory"))
    }
    return history.sort((left, right) => right.date - left.date || compareText(right.id, left.id))
  }

  async #prune(id: string): Promise<void> {
    const folder = folderOf(id)
    for (const expired of (await this.#history(folder)).slice(historyRetention)) {
      await this.#remove(historyPath(folder, expired.id))
    }
  }
}

/** Each file must be as it was before the change or as it is after it. */
function checkRecoverable(current: ConfigProfileVersion, { before, after }: ConfigTransaction): void {
  for (const file of ["config", "metadata", "chain"] as const) {
    if (!sameBytes(current[file], before[file]) && !sameBytes(current[file], after[file])) {
      conflict()
    }
  }
}
