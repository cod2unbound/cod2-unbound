import { configChanges } from "../core/config-diff.ts"
import type { ConfigCatalog } from "../core/config-catalog.ts"
import { ConfigDocument } from "../core/config-document.ts"
import type { ConfigDialect } from "../core/config-document.ts"
import { copyName, profileIdentifier, profileNameProblem } from "../core/profile-names.ts"
import { ConfigProfileStore } from "../core/profile-store.ts"
import type { ConfigProfileListing, RemovedProfile } from "../core/profile-store.ts"
import type { ConfigImportReceipt, ConfigImportSession } from "../core/import-session.ts"
import { ConfigProfileError, encodeMetadata, sameVersion } from "../core/profile.ts"
import type {
  ConfigHistoryEntry,
  ConfigHistorySource,
  ConfigMetadata,
  ConfigProfileRead,
  ConfigProfileVersion,
} from "../core/profile.ts"
import type { SavedFolders } from "../core/saved-files.ts"
import type { CountConfigs } from "./usage-events.ts"
import { wordsOf } from "./storage-words.ts"

// The loadouts as the Configs page shows them. Every change goes through one queue: the page shows it at once, and it
// is applied again to the saved files when its turn comes.

const players = "main/players"

export interface ConfigsFiles extends SavedFolders {
  readonly gameIsRunning: boolean
  tidy(path: string): Promise<void>
}

export interface ConfigsFailure {
  readonly title: string
  readonly message: string
}

export interface ConfigsNotice {
  readonly text: string
  /** Whether Undo takes back what the text tells. */
  readonly undo: boolean
}

export interface ConfigsState {
  readonly status: "loading" | "ready" | "failed"
  readonly loadouts: ReadonlyArray<ConfigProfileListing>
  /** The loadout on the page, with changes that are still being saved. */
  readonly current: ConfigProfileRead | null
  /** Newest first. */
  readonly history: ReadonlyArray<ConfigHistoryEntry>
  readonly running: boolean
  readonly saving: boolean
  readonly failure: ConfigsFailure | null
  readonly notice: ConfigsNotice | null
}

export interface ConfigEdit {
  readonly document?: ConfigDocument
  readonly metadata?: ConfigMetadata
  /** The helper file of the advanced binds. Null takes it away. */
  readonly chain?: Uint8Array | null
}
export type ConfigEditor = (read: ConfigProfileRead) => ConfigEdit | null

type Undo =
  | {
      readonly kind: "version"
      readonly id: string
      readonly name: string
      readonly before: ConfigProfileVersion
      readonly after: ConfigProfileVersion
    }
  | { readonly kind: "removed"; readonly profile: RemovedProfile; readonly name: string }

const undoLimit = 50
const messageOf = (error: unknown): string => wordsOf(error, "Something went wrong. Try again.")

export class Configs {
  readonly #files: ConfigsFiles
  readonly #firstRun: Readonly<Record<string, string>>
  readonly #listeners = new Set<() => void>()
  #store: ConfigProfileStore
  /** The loadout as it is saved. */
  #saved: ConfigProfileRead | null = null
  #pending: Array<ConfigEditor> = []
  #undo: Array<Undo> = []
  #queue: Promise<void> = Promise.resolve()
  #wanted: string | null = null
  #clock = 0

  state: ConfigsState = {
    status: "loading",
    loadouts: [],
    current: null,
    history: [],
    running: false,
    saving: false,
    failure: null,
    notice: null,
  }

  /** `firstRun` is what the game sets when it makes a profile itself. A new loadout starts with the same. */
  constructor(files: ConfigsFiles, dialect: ConfigDialect, firstRun: Readonly<Record<string, string>> = {}) {
    this.#files = files
    this.#firstRun = firstRun
    this.#store = this.#open(dialect)
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  get dialect(): ConfigDialect {
    return this.#store.dialect
  }

  get canUndo(): boolean {
    return this.#undo.length > 0
  }

  /** Resolves when everything asked for so far is done. */
  settled(): Promise<void> {
    return this.#queue
  }

  /** Reads the loadouts. `catalog` lets it note what the game itself saved since the last visit. */
  open(id: string | null, catalog: ConfigCatalog | null = null): Promise<void | null> {
    return this.#run(
      "Couldn’t read your loadouts",
      async () => {
        await this.#files.tidy(players)
        if (!this.#files.gameIsRunning) {
          await this.#store.adopt().catch(expect("chooseLoadout"))
        }
        await this.#list()
        if (catalog && !this.#files.gameIsRunning) {
          await this.#noteGameSessions(catalog)
        }
        await this.#show(id)
        this.#set({ status: "ready" })
      },
      () => this.#set({ status: "failed" })
    )
  }

  /** Reads again what another tab or the game may have changed. */
  refresh(): Promise<void | null> {
    return this.#run("Couldn’t read your loadouts", async () => {
      await this.#list()
      await this.#show(this.state.current?.profile.id ?? null)
    })
  }

  setDialect(dialect: ConfigDialect): Promise<void | null> {
    if (dialect === this.dialect) {
      return Promise.resolve()
    }
    return this.#run("Couldn’t read your loadouts", async () => {
      this.#store = this.#open(dialect)
      this.#undo = []
      await this.#show(this.state.current?.profile.id ?? null)
    })
  }

  show(id: string | null): Promise<void | null> {
    if (id !== null && id === this.#wanted) {
      return this.#queue
    }
    return this.#run("Couldn’t open this loadout", () => this.#show(id))
  }

  /** Reads another loadout without showing it, to compare with it or to start a new one from it. */
  peek(id: string): Promise<ConfigProfileRead> {
    return this.#store.read(id)
  }

  use(id: string): Promise<void | null> {
    return this.#run("Couldn’t choose this loadout", async () => {
      await this.#store.select(id, (await this.#store.selection()).bytes)
      await this.#list()
      if (this.#saved) {
        await this.#show(this.#saved.profile.id)
      }
    })
  }

  /** Makes a loadout, from the game's own defaults or as a copy, and shows it. Answers its folder name. */
  create(name: string, from: string | null = null): Promise<string | null> {
    return this.#run("Couldn’t create this loadout", async () => {
      const displayName = this.#checkedName(name, null)
      const id = profileIdentifier(
        displayName,
        await this.#files.exclusive(() => this.#files.folders(players))
      )
      if (from === null) {
        await this.#store.create(id, displayName, this.#firstDocument())
      } else {
        await this.#store.duplicate(from, id, displayName, (await this.#store.read(from)).version)
      }
      this.count("loadout made", {})
      await this.#store.adopt().catch(expect("chooseLoadout"))
      await this.#list()
      await this.#show(id)
      return id
    })
  }

  duplicate(id: string): Promise<string | null> {
    const names = this.state.loadouts.map(({ displayName }) => displayName)
    const source = this.state.loadouts.find((loadout) => loadout.id === id)
    return this.create(copyName(source?.displayName ?? id, names), id)
  }

  rename(id: string, name: string): Promise<void | null> {
    return this.#run("Couldn’t rename this loadout", async () => {
      const displayName = this.#checkedName(name, id)
      const { document, metadata, version } = await this.#store.read(id)
      if (displayName === metadata.displayName) {
        return
      }
      const entry = await this.#store.update(
        id,
        document,
        version,
        { ...metadata, displayName },
        `Renamed to ${displayName}`
      )
      this.#remember(entry, id)
      await this.#list()
      if (this.#saved) {
        await this.#show(this.#saved.profile.id)
      }
    })
  }

  /** Removes a loadout. Undo brings it back until the page is closed. */
  remove(id: string): Promise<void | null> {
    return this.#run("Couldn’t delete this loadout", async () => {
      const { version, metadata } = await this.#store.read(id)
      const profile = await this.#store.remove(id, version)
      this.#push({ kind: "removed", profile, name: metadata.displayName })
      await this.#list()
      if (this.#saved?.profile.id === id) {
        await this.#show(null)
      }
      this.#set({ notice: { text: `“${metadata.displayName}” was deleted.`, undo: true } })
    })
  }

  /** Changes the loadout on the page. The editor may run twice: on what is shown and on what is saved. */
  edit(summary: string, editor: ConfigEditor, source: ConfigHistorySource = "you"): Promise<void | null> {
    const id = this.state.current?.profile.id
    if (id === undefined) {
      return Promise.resolve()
    }
    this.#pending.push(editor)
    this.#draw()
    return this.#run(`Couldn’t save: ${summary}`, async () => {
      try {
        const saved = this.#saved
        const edit = saved?.profile.id === id ? editor(saved) : null
        if (!saved || !edit) {
          return
        }
        if (edit.document && edit.document.dialect !== this.dialect) {
          throw new ConfigProfileError("conflict")
        }
        const entry = await this.#store.updateVersion(
          id,
          edited(saved, edit).version,
          saved.version,
          summary,
          source
        )
        this.#remember(entry, id)
        await this.#read(id)
      } finally {
        this.#pending = this.#pending.filter((other) => other !== editor)
        this.#draw()
      }
    })
  }

  /**
   * Writes a reviewed import as one change and shows the loadout it went into. What goes wrong is thrown, not shown on
   * the page: the review stays open and says it.
   */
  import(session: ConfigImportSession): Promise<ConfigImportReceipt> {
    const result = this.#queue.then(async () => {
      const { target } = session
      // Another tab may have made a loadout under this folder name since.
      if (target.kind === "newLoadout") {
        session.renameNewTarget(
          profileIdentifier(
            target.displayName,
            await this.#files.exclusive(() => this.#files.folders(players))
          ),
          target.displayName
        )
      }
      const receipt = await session.apply(this.#store)
      const { profileId, entry } = receipt
      if (target.kind === "existing") {
        this.#remember(entry, profileId)
      } else {
        await this.#store.adopt().catch(expect("chooseLoadout"))
      }
      await this.#list()
      await this.#show(profileId)
      this.#set({
        failure: null,
        notice:
          target.kind === "existing"
            ? {
                text: `Imported into ${target.read.metadata.displayName}. History has the version from before.`,
                undo: true,
              }
            : { text: `Imported as a new loadout, ${target.displayName}.`, undo: false },
      })
      return receipt
    })
    this.#queue = result.then(
      () => undefined,
      () => undefined
    )
    return result
  }

  restore(entry: ConfigHistoryEntry, revision: "before" | "after" = "after"): Promise<void | null> {
    return this.#run("Couldn’t restore this snapshot", async () => {
      if (!this.#saved) {
        return
      }
      const {
        profile: { id },
        version,
      } = this.#saved
      this.#remember(await this.#store.restore(id, entry.id, version, revision), id)
      await this.#list()
      await this.#read(id)
    })
  }

  saveSnapshot(): Promise<void | null> {
    return this.#run("Couldn’t save a snapshot", async () => {
      if (!this.#saved) {
        return
      }
      const {
        profile: { id },
        version,
      } = this.#saved
      await this.#store.saveSnapshot(id, version)
      await this.#read(id)
    })
  }

  /** Takes back the last change of this visit. */
  undo(): Promise<void | null> {
    return this.#run("Couldn’t undo", async () => {
      const last = this.#undo.pop()
      if (!last) {
        return
      }
      if (last.kind === "removed") {
        await this.#store.restoreRemoved(last.profile)
        await this.#list()
        await this.#show(last.profile.id)
        this.#set({ notice: { text: `“${last.name}” is back.`, undo: false } })
        return
      }
      const { version } = await this.#store.read(last.id)
      if (!sameVersion(version, last.after)) {
        throw Error("This loadout changed since. Pick a snapshot in History instead.")
      }
      await this.#store.updateVersion(last.id, last.before, version, `Undid: ${last.name}`)
      await this.#list()
      await this.#show(last.id)
      this.#set({ notice: { text: `Undid: ${last.name}.`, undo: false } })
    })
  }

  dismiss(): void {
    this.#set({ failure: null, notice: null })
  }

  /** Tells usage data what was done here. Without a yes it does nothing. */
  count: CountConfigs = () => undefined

  fail(title: string, error: unknown): void {
    this.#set({ failure: { title, message: messageOf(error) } })
  }

  tell(text: string): void {
    this.#set({ notice: { text, undo: false } })
  }

  #firstDocument(): ConfigDocument {
    return Object.entries(this.#firstRun).reduce(
      (document, [name, value]) => document.setSetting(name, value),
      new ConfigDocument(new Uint8Array(), this.dialect)
    )
  }

  #open(dialect: ConfigDialect): ConfigProfileStore {
    return new ConfigProfileStore(this.#files, dialect, {
      gameIsRunning: () => this.#files.gameIsRunning,
      // Snapshots are ordered by their time alone, so two changes never get the same one.
      now: () => new Date((this.#clock = Math.max(Date.now(), this.#clock + 1))),
    })
  }

  #checkedName(name: string, own: string | null): string {
    const problem = profileNameProblem(
      name,
      this.state.loadouts.filter(({ id }) => id !== own).map(({ displayName }) => displayName)
    )
    if (problem !== null) {
      throw Error(problem)
    }
    return name.trim()
  }

  async #list(): Promise<void> {
    this.#set({ loadouts: await this.#store.list(), running: this.#files.gameIsRunning })
  }

  /** Shows a loadout, or the one in use when that one is not there. */
  async #show(id: string | null): Promise<void> {
    const { loadouts } = this.state
    const chosen =
      loadouts.find((loadout) => loadout.id === id) ??
      loadouts.find(({ isActive }) => isActive) ??
      loadouts[0]
    this.#wanted = chosen?.id ?? null
    if (chosen && chosen.problem === null) {
      return this.#read(chosen.id)
    }
    this.#saved = null
    this.#set({ history: [] })
    this.#draw()
    if (chosen?.problem) {
      throw Error(chosen.problem)
    }
  }

  async #read(id: string): Promise<void> {
    const saved = await this.#store.read(id)
    const history = await this.#store.history(id)
    this.#saved = saved
    this.#set({ history, running: this.#files.gameIsRunning })
    this.#draw()
  }

  /** The saved loadout with the changes that wait for their turn. */
  #draw(): void {
    let shown = this.#saved
    for (const editor of this.#pending) {
      if (!shown) {
        break
      }
      try {
        const edit = editor(shown)
        if (edit) {
          shown = edited(shown, edit)
        }
      } catch (error) {
        // The same change fails again when it is saved, and the page says so then.
        if (!(error instanceof Error)) {
          throw error
        }
      }
    }
    this.#set({ current: shown, saving: this.#pending.length > 0 })
  }

  /** A loadout whose files moved on from its last snapshot was changed by the game while it ran. */
  async #noteGameSessions(catalog: ConfigCatalog): Promise<void> {
    for (const { id, problem } of this.state.loadouts) {
      const last = problem === null ? (await this.#store.history(id))[0] : undefined
      if (!last) {
        continue
      }
      const { version } = await this.#store.read(id)
      if (configChanges(last.after, version, this.dialect, catalog).length > 0) {
        await this.#store.recordGameSession(id, last.after, crypto.randomUUID())
      }
    }
  }

  #remember({ before, after, summary }: ConfigHistoryEntry, id: string): void {
    this.#push({ kind: "version", id, name: summary, before, after })
  }

  #push(undo: Undo): void {
    this.#undo = [...this.#undo.slice(1 - undoLimit), undo]
  }

  #run<Result>(
    title: string,
    action: () => Promise<Result>,
    failed: () => void = () => undefined
  ): Promise<Result | null> {
    const result = this.#queue.then(async () => {
      try {
        return await action()
      } catch (error) {
        this.count("error shown", { kind: "a loadout could not be saved" })
        this.#set({ failure: { title, message: messageOf(error) }, running: this.#files.gameIsRunning })
        failed()
        return null
      }
    })
    this.#queue = result.then(() => undefined)
    return result
  }

  #set(patch: Partial<ConfigsState>): void {
    this.state = { ...this.state, ...patch }
    for (const listener of this.#listeners) {
      listener()
    }
  }
}

function edited(
  read: ConfigProfileRead,
  { document = read.document, metadata, chain = read.version.chain }: ConfigEdit
): ConfigProfileRead {
  return {
    ...read,
    document,
    metadata: metadata ?? read.metadata,
    version: {
      config: document.bytes,
      metadata: metadata ? encodeMetadata(metadata) : read.version.metadata,
      chain,
    },
  }
}

/** Lets one known answer of the rules pass. */
const expect =
  (failure: ConfigProfileError["failure"]) =>
  (error: unknown): null => {
    if (error instanceof ConfigProfileError && error.failure === failure) {
      return null
    }
    throw error
  }
