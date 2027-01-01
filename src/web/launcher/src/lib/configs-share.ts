import { catalogNames } from "../core/config-script.ts"
import type { ConfigCatalog } from "../core/config-catalog.ts"
import type { ConfigDirectorySnapshot } from "../core/directory.ts"
import type { SavedFiles } from "../core/saved-files.ts"
import { ConfigShareRecords } from "../core/share-records.ts"
import { ConfigShareSession, shareNotice } from "../core/share-session.ts"
import type { ConfigShareNotice, ConfigShareStatus } from "../core/share-session.ts"
import { loadoutText, prepareShare } from "../core/share.ts"
import type { ConfigSharePrepared, ConfigShareTransport } from "../core/share.ts"
import type { Configs } from "./configs.ts"
import { isOffline } from "./configs-review.ts"

// Sharing a loadout to Player Setups. What is sent, what is left out and what an answer means comes from core.

export interface ShareSheet {
  readonly id: string
  readonly loadout: string
  readonly phase: "form" | "sending" | "sent"
  /** Null when the loadout can't be read. */
  readonly prepared: ConfigSharePrepared | null
  readonly name: string
  readonly notice: ConfigShareNotice | null
  /** The public request, once it is sent. */
  readonly url: string | null
  /** False when this browser could not note down how to take it back. */
  readonly recorded: boolean
}

export interface SharingState {
  readonly sheet: ShareSheet | null
  /** Goes up whenever a loadout's standing may have changed. */
  readonly changes: number
}

/** What to say when nothing came back though there is a connection. A browser doesn't tell a page why. */
const silence =
  "cod2unbound.com doesn’t answer this page, so nothing was sent. It may not take setups from a web page yet. Share it from the CoD2 Unbound app for Mac or Windows, or try again later."
const stopSilence =
  "cod2unbound.com doesn’t answer this page, so the setup is still shared. Try again later, or use Ask to remove or correct this setup on its page in Player Setups."

export class Sharing {
  readonly #configs: Configs
  readonly #catalog: ConfigCatalog
  readonly #records: SavedFiles
  readonly #post: ConfigShareTransport
  readonly #app: string
  readonly #listeners = new Set<() => void>()
  #session: ConfigShareSession | null = null
  #silent = false
  state: SharingState = { sheet: null, changes: 0 }

  constructor(
    configs: Configs,
    catalog: ConfigCatalog,
    records: SavedFiles,
    post: ConfigShareTransport,
    app: string
  ) {
    this.#configs = configs
    this.#catalog = catalog
    this.#records = records
    this.#app = app
    this.#post = async (method, payload) => {
      try {
        return await post(method, payload)
      } catch (error) {
        this.#silent = true
        throw error
      }
    }
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  /** Reads what was shared before. */
  async remember(): Promise<void> {
    if (this.#session) {
      return
    }
    this.#session = await ConfigShareSession.open(new ConfigShareRecords(this.#records), this.#post)
    this.#set({})
  }

  status(id: string, snapshot: ConfigDirectorySnapshot | null): ConfigShareStatus {
    return this.#session?.status(id, snapshot) ?? { phase: "notShared" }
  }

  /** Opens the sheet with the loadout as it would be sent. */
  async open(id: string): Promise<void> {
    try {
      await this.remember()
      const read = await this.#configs.peek(id)
      const loadout = read.metadata.displayName
      let prepared: ConfigSharePrepared | null = null
      try {
        prepared = prepareShare(loadoutText(read), catalogNames(this.#catalog))
      } catch {
        // The sheet says that it can't be read.
      }
      const notice = shareNotice(loadout, prepared ? prepared.problem : "unreadable")
      this.#set({
        sheet: {
          id,
          loadout,
          phase: "form",
          prepared,
          notice,
          name: this.#session?.lastName ?? "",
          url: null,
          recorded: true,
        },
      })
    } catch (error) {
      this.#configs.fail("Couldn’t open sharing", error)
    }
  }

  rename(name: string): void {
    const { sheet } = this.state
    if (sheet) {
      this.#set({ sheet: { ...sheet, name } })
    }
  }

  async send(): Promise<void> {
    const { sheet } = this.state
    if (!sheet?.prepared || !this.#session || sheet.phase !== "form") {
      return
    }
    this.#set({ sheet: { ...sheet, phase: "sending", notice: null } })
    this.#silent = false
    const result = await this.#session.share(
      sheet.id,
      sheet.prepared,
      sheet.name,
      this.#configs.dialect,
      this.#app
    )
    const now = this.state.sheet ?? sheet
    if (!result) {
      return this.#set({ sheet: { ...now, phase: "form" } })
    }
    if (result.outcome === "sent") {
      this.#configs.count("setup shared", {})
      return this.#set({ sheet: { ...now, phase: "sent", url: result.url, recorded: result.saved } })
    }
    this.#configs.count("error shown", { kind: "a setup could not be shared" })
    const notice = shareNotice(sheet.loadout, result.outcome)
    this.#set({
      sheet: {
        ...now,
        phase: "form",
        notice:
          notice && result.outcome === "unreachable" && this.#shut ? { ...notice, message: silence } : notice,
      },
    })
  }

  async stop(id: string, loadout: string): Promise<void> {
    if (!this.#session) {
      return
    }
    this.#silent = false
    const asked = this.#session.stop(id, loadout)
    this.#set({})
    const notice = await asked
    this.#set({})
    if (!notice) {
      return
    }
    if (notice.level === "success") {
      this.#configs.count("setup withdrawn", {})
      return this.#configs.tell(notice.title)
    }
    this.#configs.count("error shown", { kind: "sharing could not be stopped" })
    this.#configs.fail(notice.title, Error(this.#shut ? stopSilence : notice.message))
  }

  close(): void {
    // What is on its way can't be called back, so the sheet stays until the answer is there.
    if (this.state.sheet?.phase !== "sending") {
      this.#set({ sheet: null })
    }
  }

  /** No answer at all, though the browser has a connection. */
  get #shut(): boolean {
    return this.#silent && !isOffline()
  }

  #set(patch: Partial<SharingState>): void {
    this.state = { ...this.state, ...patch, changes: this.state.changes + 1 }
    for (const listener of this.#listeners) {
      listener()
    }
  }
}
