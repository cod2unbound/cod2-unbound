import type { ConfigCatalog } from "../core/config-catalog.ts"
import { encodeConfigText } from "../core/config-document.ts"
import { catalogNames } from "../core/config-script.ts"
import type { ConfigImportBundle } from "../core/import-review.ts"
import { ConfigImportSession } from "../core/import-session.ts"
import type { ConfigImportMode, ConfigImportPlatform } from "../core/import-session.ts"
import {
  acceptsLink,
  importLimits,
  isCredentialFile,
  loadConfig,
  suggestedName,
} from "../core/import-source.ts"
import type { ConfigFolderReader, ConfigTextFetcher } from "../core/import-source.ts"
import { ConfigImportError } from "../core/import-review.ts"
import { profileIdentifier, profileNameProblem } from "../core/profile-names.ts"
import type { ConfigOrigin } from "../core/profile.ts"
import type { Configs } from "./configs.ts"
import { importProblem, isOffline, isSilence, reviewItems } from "./configs-review.ts"
import type { ReviewItem } from "./configs-review.ts"

// An import from the first question to the loadout. Whatever it comes from, it stops at the review, and only the
// review's own button writes anything.

/** Where an import comes from, as the head of the review tells it. */
export interface ImportFrom {
  readonly kind: "file" | "text" | "link" | "folder" | "checker" | "setup"
  readonly source: string
  /** A file name or an address. */
  readonly detail: string | null
  readonly credit: string | null
  readonly publishedBy: string | null
  /** From an entry whose signature was checked. */
  readonly signed: boolean
  readonly windows: boolean
}

export interface ImportReview {
  readonly from: ImportFrom
  /** The name the new loadout gets. */
  readonly name: string
  readonly phase: "loading" | "failed" | "ready" | "applying"
  readonly problem: string | null
  readonly mode: ConfigImportMode
  readonly items: ReadonlyArray<ReviewItem>
  /** The loadout it goes into, or null for a new one. */
  readonly into: { readonly id: string; readonly name: string } | null
}

export interface LinkStep {
  readonly text: string
  readonly phase: "asking" | "reading"
  /** `shut` is a server that keeps other web pages out: the player can still save the file by hand. */
  readonly problem: { readonly kind: "refused" | "shut" | "failed"; readonly text: string } | null
}

export interface ImportState {
  readonly step: "link" | "folder" | "review" | null
  readonly link: LinkStep
  readonly review: ImportReview | null
}

interface ImportPlan {
  readonly name: string
  readonly from: Partial<ImportFrom> & Pick<ImportFrom, "kind" | "source">
  readonly origin: ConfigOrigin
  readonly platform?: ConfigImportPlatform
  /** The setup of the public list that this is. */
  readonly setup?: string
  load(this: void): Promise<ConfigImportBundle>
}

const emptyLink: LinkStep = { text: "", phase: "asking", problem: null }
const badLink =
  "Use an https:// link, or a GitHub file or gist. Links with passwords in them aren’t accepted."

export class Importer {
  readonly #configs: Configs
  readonly #catalog: ConfigCatalog
  readonly #fetcher: ConfigTextFetcher
  readonly #mac: boolean
  readonly #listeners = new Set<() => void>()
  #session: ConfigImportSession | null = null
  #setup: string | null = null
  /** Counts the imports begun, so that an answer to an older one is dropped. */
  #turn = 0
  state: ImportState = { step: null, link: emptyLink, review: null }

  constructor(configs: Configs, catalog: ConfigCatalog, fetcher: ConfigTextFetcher, mac: boolean) {
    this.#configs = configs
    this.#catalog = catalog
    this.#fetcher = fetcher
    this.#mac = mac
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  // Ways in. `as` names the new loadout where the player is not asked, as in Setup.

  file(file: File, as = suggestedName(file.name)): Promise<void> {
    return this.begin({
      name: as,
      from: { kind: "file", source: "File", detail: file.name },
      origin: { kind: "imported", source: file.name },
      load: async () => {
        // A file with the player's CD key is refused before it is read.
        if (isCredentialFile(file.name)) {
          throw Error("This looks like a CD key file. Configs never opens those.")
        }
        if (file.size > importLimits.maximumFileBytes) {
          throw new ConfigImportError("tooLarge")
        }
        return this.#load({ kind: "file", name: file.name, bytes: new Uint8Array(await file.arrayBuffer()) })
      },
    })
  }

  text(text: string, kind: "paste" | "drop" = "paste"): Promise<void> {
    return this.begin({
      name: kind === "paste" ? "Pasted config" : "Dropped config",
      from: { kind: "text", source: kind === "paste" ? "Pasted text" : "Dropped text" },
      origin: { kind: "imported", source: kind },
      load: async () => {
        if (text.trim() === "") {
          throw Error("There is no text to review. Copy a config first.")
        }
        return this.#load({ kind, bytes: encodeConfigText(text) })
      },
    })
  }

  /** A config that Check a Config has looked at, with the fixes the player made there. */
  checked(name: string, bytes: Uint8Array): Promise<void> {
    return this.begin({
      name: suggestedName(name),
      from: { kind: "checker", source: "Checked config" },
      origin: { kind: "imported", source: "paste" },
      load: () => this.#load({ kind: "paste", bytes }),
    })
  }

  /** One player profile of a folder the player chose. Files it runs come from the same place. */
  profile(name: string, entryPath: string, read: ConfigFolderReader, as = name): Promise<void> {
    return this.begin({
      name: as,
      platform: "windows",
      from: { kind: "folder", source: "Windows profile", detail: `${name}/${entryPath}`, windows: true },
      origin: { kind: "imported", source: `Windows profile ${name}` },
      load: () => this.#load({ kind: "folder", entryPath, read }),
    })
  }

  // The two questions before a review

  askLink(): void {
    this.#turn++
    this.#set({ step: "link", link: emptyLink, review: null })
  }

  askFolder(): void {
    this.#turn++
    this.#set({ step: "folder", review: null })
  }

  typeLink(text: string): void {
    this.#set({ link: { text, phase: "asking", problem: null } })
  }

  async openLink(): Promise<void> {
    const text = this.state.link.text.trim()
    if (text === "" || this.state.link.phase === "reading") {
      return
    }
    const refuse = (kind: "refused" | "shut" | "failed", words: string) =>
      this.#set({ link: { text, phase: "asking", problem: { kind, text: words } } })
    // The rules let a server on this computer through; a page that came over the internet can't ask one.
    if (!acceptsLink(text) || !text.startsWith("https://")) {
      return refuse("refused", badLink)
    }
    const turn = ++this.#turn
    const { hostname, pathname, href } = new URL(text)
    this.#set({ link: { text, phase: "reading", problem: null } })
    try {
      const bundle = await this.#load({ kind: "link", url: text })
      if (turn !== this.#turn) {
        return
      }
      await this.begin({
        name: suggestedName(pathname),
        from: {
          kind: "link",
          source: /(^|\.)github(usercontent)?\.com$/.test(hostname) ? "GitHub" : "Link",
          detail: hostname + pathname,
        },
        origin: { kind: "imported", source: href },
        load: async () => bundle,
      })
    } catch (error) {
      if (turn !== this.#turn) {
        return
      }
      if (isSilence(error) && !isOffline()) {
        refuse("shut", `${hostname} doesn’t let other web pages read its files.`)
      } else {
        refuse("failed", importProblem(error))
      }
    }
  }

  // The review

  /** Opens the review at once. The source is read while it says so. */
  async begin({ name, from, origin, platform = "native", setup, load }: ImportPlan): Promise<void> {
    const turn = ++this.#turn
    this.#session = null
    this.#setup = setup ?? null
    if (setup !== undefined) {
      this.#configs.count("player setup tried", { setup_id: setup })
    }
    const { loadouts } = this.#configs.state
    const free = freeName(
      name,
      loadouts.map(({ displayName }) => displayName)
    )
    const whole: ImportFrom = {
      detail: null,
      credit: null,
      publishedBy: null,
      signed: false,
      windows: false,
      ...from,
    }
    this.#set({
      step: "review",
      review: {
        from: whole,
        name: free,
        phase: "loading",
        problem: null,
        mode: "review",
        items: [],
        into: null,
      },
    })
    try {
      const bundle = await load()
      if (turn !== this.#turn) {
        return
      }
      const session = new ConfigImportSession(
        bundle,
        this.#configs.dialect,
        catalogNames(this.#catalog),
        free,
        { sourcePlatform: platform, origin }
      )
      session.renameNewTarget(
        profileIdentifier(
          free,
          loadouts.map(({ id }) => id)
        ),
        free
      )
      this.#session = session
      this.#show({ phase: "ready" })
    } catch (error) {
      if (turn !== this.#turn) {
        return
      }
      this.#configs.count("error shown", { kind: "a config could not be imported" })
      this.#show({ phase: "failed", problem: importProblem(error) })
    }
  }

  setMode(mode: ConfigImportMode): void {
    this.#change((session) => session.setMode(mode))
  }

  toggle(id: string): void {
    this.#change((session) => {
      // Leaving one line out of Import Everything goes back to Review with all the others still ticked.
      if (session.mode === "everything") {
        session.replaceSelection([...session.selected].filter((other) => other !== id))
      } else {
        session.select(id, !session.selected.has(id))
      }
    })
  }

  /** Chooses the loadout it goes into, or a new one. What is ticked starts afresh, because the rows compare with it. */
  async into(id: string | null): Promise<void> {
    const session = this.#session
    const { review } = this.state
    if (!session || !review) {
      return
    }
    try {
      const read = id === null ? null : await this.#configs.peek(id)
      if (session !== this.#session) {
        return
      }
      const { loadouts } = this.#configs.state
      session.setTarget(
        read
          ? { kind: "existing", read }
          : {
              kind: "newLoadout",
              id: profileIdentifier(
                review.name,
                loadouts.map((loadout) => loadout.id)
              ),
              displayName: review.name,
            }
      )
      this.#show({ into: read && { id: read.profile.id, name: read.metadata.displayName }, problem: null })
    } catch (error) {
      if (session === this.#session) {
        this.#show({ problem: importProblem(error) })
      }
    }
  }

  /** Writes what is ticked. Answers the loadout it went into, or null when nothing was written. */
  async apply(): Promise<string | null> {
    const session = this.#session
    if (!session || this.state.review?.phase !== "ready") {
      return null
    }
    const { into } = this.state.review
    const setup = this.#setup
    this.#show({ phase: "applying", problem: null })
    try {
      const { profileId } = await this.#configs.import(session)
      if (setup !== null) {
        this.#configs.count("player setup imported", { setup_id: setup })
      }
      if (into === null) {
        this.#configs.count("loadout made", {})
      }
      this.close()
      return profileId
    } catch (error) {
      if (session === this.#session) {
        this.#show({ phase: "ready", problem: importProblem(error) })
      }
      return null
    }
  }

  close(): void {
    this.#turn++
    this.#session = null
    this.#set({ step: null, link: emptyLink, review: null })
  }

  #load(input: Parameters<typeof loadConfig>[0]): Promise<ConfigImportBundle> {
    return loadConfig(input, this.#configs.dialect, catalogNames(this.#catalog), { fetcher: this.#fetcher })
  }

  #change(change: (session: ConfigImportSession) => void): void {
    if (!this.#session || this.state.review?.phase !== "ready") {
      return
    }
    try {
      change(this.#session)
      this.#show({ problem: null })
    } catch (error) {
      this.#show({ problem: importProblem(error) })
    }
  }

  #show(patch: Partial<ImportReview>): void {
    const { review } = this.state
    if (!review) {
      return
    }
    const session = this.#session
    const read = session ? { mode: session.mode, items: reviewItems(session, this.#catalog, this.#mac) } : {}
    this.#set({ review: { ...review, ...read, ...patch } })
  }

  #set(patch: Partial<ImportState>): void {
    this.state = { ...this.state, ...patch }
    for (const listener of this.#listeners) {
      listener()
    }
  }
}

/** The name itself, or with a number when there is a loadout called that. */
function freeName(name: string, taken: ReadonlyArray<string>): string {
  let result = name
  for (let suffix = 2; profileNameProblem(result, taken) !== null; suffix++) {
    result = `${name} ${suffix}`
  }
  return result
}
