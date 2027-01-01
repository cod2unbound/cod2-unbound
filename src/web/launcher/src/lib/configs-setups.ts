import type { ConfigCatalog } from "../core/config-catalog.ts"
import { ConfigDocument } from "../core/config-document.ts"
import { catalogNames } from "../core/config-script.ts"
import { dayWords } from "../core/day.ts"
import type {
  ConfigDirectoryEntry,
  ConfigDirectoryPopularity,
  ConfigSetupOrder,
} from "../core/directory-index.ts"
import { ConfigDirectory, ConfigDirectoryError, productionDirectory } from "../core/directory.ts"
import type { ConfigDirectorySnapshot, ConfigDirectoryTrust } from "../core/directory.ts"
import type { ConfigImportBundle } from "../core/import-review.ts"
import { ConfigImportSession } from "../core/import-session.ts"
import type { ConfigTextFetcher } from "../core/import-source.ts"
import { mapName } from "../core/maps.ts"
import { findSetups, orderSetups, setupOrders } from "../core/setup-lists.ts"
import type { ConfigSetupFilter } from "../core/setup-lists.ts"
import { shareCredit } from "../core/share-session.ts"
import type { Configs } from "./configs.ts"
import type { RecordFiles } from "./configs-files.ts"
import type { Importer } from "./configs-import.ts"
import { importProblem, isSilence, setupSummary } from "./configs-review.ts"
import type { SetupSummary } from "./configs-review.ts"
import type { Comparison } from "./configs-settings.ts"

// Player Setups: the published list, what the player saved of it, and one setup looked at more closely. The list is
// asked for when a page of Player Setups opens. The rest of Configs makes do with the copy of last time.

export const catalogueAddress = "https://github.com/cod2unbound/cod2-configs"
export const removalAddress = "https://github.com/cod2unbound/cod2-configs/issues/new"

export interface SetupDetail {
  readonly id: string
  readonly phase: "loading" | "failed" | "ready"
  readonly problem: string | null
  readonly summary: SetupSummary | null
}

export interface SetupsState {
  readonly phase: "idle" | "loading" | "ready" | "failed"
  readonly snapshot: ConfigDirectorySnapshot | null
  /** Whether the list is the copy of last time, because no server answered. */
  readonly stale: boolean
  readonly fetched: Date | null
  readonly problem: { readonly title: string; readonly text: string } | null
  readonly saved: ReadonlyArray<{ readonly id: string; readonly entry: ConfigDirectoryEntry | null }>
  readonly popularity: ConfigDirectoryPopularity | null
  readonly query: string
  readonly order: ConfigSetupOrder
  readonly detail: SetupDetail | null
}

export const filterWords: Readonly<
  Record<ConfigSetupFilter, { readonly label: string; readonly title: string; readonly note: string }>
> = {
  featured: { label: "Featured", title: "Featured setups", note: "Picked in the catalogue." },
  classic: {
    label: "Classic era",
    title: "Classic era",
    note: "From the game’s first years, around 2005 to 2008.",
  },
  cod2x: { label: "CoD2x era", title: "CoD2x era", note: "Made for CoD2x." },
  modern: { label: "Modern", title: "Modern", note: "From the game’s later years." },
  all: { label: "All", title: "All setups", note: "Every setup in the catalogue." },
}
export const orderWords: Readonly<Record<ConfigSetupOrder, string>> = {
  featuredFirst: "Featured First",
  mostImported: "Most Imported",
  mostViewed: "Most Viewed",
}

const setupsWord = (count: number): string => `${count} ${count === 1 ? "setup" : "setups"}`
const day = (date: Date, month: "short" | "long"): string =>
  date.toLocaleDateString("en-GB", { day: "numeric", month })
const period = (days: number): string => (days === 1 ? "day" : `${days} days`)

export class Setups {
  readonly #directory: ConfigDirectory
  readonly #records: RecordFiles
  readonly #configs: Configs
  readonly #catalog: ConfigCatalog
  readonly #mac: boolean
  readonly #listeners = new Set<() => void>()
  #loading: Promise<void> | null = null
  /** The setup on the page, downloaded and compared with its digest. */
  #bundle: { readonly id: string; readonly dialect: string; readonly bundle: ConfigImportBundle } | null =
    null
  #turn = 0
  #viewed: string | null = null
  state: SetupsState = {
    phase: "idle",
    snapshot: null,
    stale: false,
    fetched: null,
    problem: null,
    saved: [],
    popularity: null,
    query: "",
    order: "featuredFirst",
    detail: null,
  }

  constructor(
    configs: Configs,
    catalog: ConfigCatalog,
    records: RecordFiles,
    fetcher: ConfigTextFetcher,
    mac: boolean,
    trust: ConfigDirectoryTrust = productionDirectory
  ) {
    this.#directory = new ConfigDirectory(trust, records, fetcher)
    this.#records = records
    this.#configs = configs
    this.#catalog = catalog
    this.#mac = mac
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  get entries(): ReadonlyArray<ConfigDirectoryEntry> {
    return this.state.snapshot?.index.entries ?? []
  }

  entry(id: string): ConfigDirectoryEntry | null {
    return this.entries.find((entry) => entry.id === id) ?? null
  }

  isSaved(id: string): boolean {
    return this.state.saved.some((saved) => saved.id === id)
  }

  /** Reads the copy of last time and asks nobody. */
  async remember(): Promise<void> {
    if (this.state.phase !== "idle") {
      return
    }
    try {
      const snapshot = await this.#directory.cachedSnapshot()
      if (!snapshot || this.state.phase !== "idle") {
        return
      }
      this.#set({ snapshot, saved: await this.#directory.saved(snapshot), fetched: await this.#written() })
    } catch {
      // The pages of Player Setups load it properly and say what is wrong.
    }
  }

  /** Gets the list unless this visit already has it. */
  open(): Promise<void> {
    return this.state.phase === "ready" ? Promise.resolve() : this.reload()
  }

  reload(): Promise<void> {
    this.#loading ??= this.#load().finally(() => {
      this.#loading = null
    })
    return this.#loading
  }

  search(query: string): void {
    this.#set({ query })
  }

  sort(order: ConfigSetupOrder): void {
    this.#set({ order })
  }

  async save(id: string, saved: boolean): Promise<void> {
    const { snapshot } = this.state
    if (!snapshot) {
      return
    }
    try {
      await this.#directory.setSaved(id, saved, snapshot)
      this.#set({ saved: await this.#directory.saved(snapshot) })
    } catch (error) {
      this.#configs.fail("Couldn’t change Saved", error)
    }
  }

  /** Downloads a setup and works out what it would change in the loadout in use. Nothing is written. */
  async look(id: string): Promise<void> {
    const turn = ++this.#turn
    const show = (detail: Partial<SetupDetail> & Pick<SetupDetail, "phase">) => {
      if (turn === this.#turn) {
        this.#set({ detail: { id, problem: null, summary: null, ...detail } })
      }
    }
    if (!this.entry(id)) {
      return this.#set({ detail: null })
    }
    if (this.#viewed !== id) {
      this.#configs.count("player setup viewed", { setup_id: id })
    }
    this.#viewed = id
    show({ phase: "loading" })
    try {
      const session = await this.#session(id)
      const inUse = this.#configs.state.loadouts.find(({ isActive, problem }) => isActive && problem === null)
      if (inUse) {
        session.setTarget({ kind: "existing", read: await this.#configs.peek(inUse.id) })
      }
      show({ phase: "ready", summary: setupSummary(session, this.#catalog, this.#mac) })
    } catch (error) {
      show({ phase: "failed", problem: importProblem(error) })
    }
  }

  /** Opens the review with a setup of the list. */
  try(id: string, importer: Importer): void {
    const entry = this.entry(id)
    if (!entry) {
      return
    }
    const { credit, provenance, player, sourceUrl, platform } = entry
    void importer.begin({
      name: player,
      platform,
      setup: id,
      from: {
        kind: "setup",
        source: "Player Setups",
        signed: true,
        credit,
        publishedBy: provenance.publishedBy,
        windows: platform === "windows",
      },
      origin: { kind: "imported", source: sourceUrl, credit },
      load: () => this.#download(id),
    })
  }

  /** Their values as a loadout to compare with. What the setup leaves out says nothing. */
  comparison(id: string): Comparison | null {
    const { detail } = this.state
    const entry = this.entry(id)
    if (!entry || detail?.id !== id || !detail.summary) {
      return null
    }
    let document = new ConfigDocument(new Uint8Array(), this.#configs.dialect)
    for (const [name, value] of detail.summary.values) {
      try {
        document = document.setSetting(name, value)
      } catch {
        // A value that no loadout can hold has nothing to compare.
      }
    }
    return { id: `setup:${id}`, name: entry.player, document, partial: true }
  }

  async #session(id: string): Promise<ConfigImportSession> {
    const entry = this.entry(id) ?? fail()
    return new ConfigImportSession(
      await this.#download(id),
      this.#configs.dialect,
      catalogNames(this.#catalog),
      entry.player,
      { sourcePlatform: entry.platform }
    )
  }

  async #download(id: string): Promise<ConfigImportBundle> {
    const { dialect } = this.#configs
    if (this.#bundle?.id !== id || this.#bundle.dialect !== dialect) {
      this.#bundle = {
        id,
        dialect,
        bundle: await this.#directory.loadProfile(
          id,
          this.state.snapshot ?? fail(),
          dialect,
          catalogNames(this.#catalog)
        ),
      }
    }
    return this.#bundle.bundle
  }

  #written(): Promise<Date | null> {
    return this.#records.written("player-setups.json")
  }

  async #load(): Promise<void> {
    this.#set({ phase: "loading", problem: null })
    // How often setups are used is only an order more, so it is not waited for.
    const popularity = this.#directory.popularity().catch(() => null)
    try {
      const { snapshot, refreshError } = await this.#directory.load()
      if (refreshError !== null) {
        this.#unread()
      }
      if (!snapshot) {
        return this.#set({ phase: "failed", snapshot: null, saved: [], problem: unreachable })
      }
      const stale = refreshError !== null
      this.#set({
        phase: "ready",
        snapshot,
        stale,
        saved: await this.#directory.saved(snapshot),
        fetched: stale ? await this.#written() : new Date(),
      })
      this.#set({ popularity: await popularity })
    } catch (error) {
      this.#unread()
      const text =
        error instanceof ConfigDirectoryError && !isSilence(error) ? error.message : importProblem(error)
      this.#set({
        phase: "failed",
        snapshot: null,
        saved: [],
        problem: { title: "Player Setups couldn’t be checked", text },
      })
    }
  }

  #unread(): void {
    this.#configs.count("error shown", { kind: "the player catalogue could not be loaded" })
  }

  #set(patch: Partial<SetupsState>): void {
    this.state = { ...this.state, ...patch }
    for (const listener of this.#listeners) {
      listener()
    }
  }
}

const unreachable = {
  title: "The catalogue couldn’t be reached",
  text: "Player setups come from the catalogue on GitHub. Check your connection and try again.",
}

function fail(): never {
  throw new ConfigDirectoryError("missingEntry")
}

// Words

/** "59 setups · updated today", in the bar over the page. */
export function setupsStatus({ phase, snapshot, stale, fetched }: SetupsState, today = new Date()): string {
  if (phase === "failed") {
    return "Catalogue not loaded"
  }
  if (phase !== "ready" || !snapshot) {
    return "Getting the catalogue…"
  }
  const count = setupsWord(snapshot.index.entries.length)
  if (!fetched) {
    return count
  }
  return !stale && fetched.toDateString() === today.toDateString()
    ? `${count} · updated today`
    : `${count} · saved ${day(fetched, "short")}`
}

export const staleWords = ({ fetched }: SetupsState): string =>
  `Couldn’t reach the catalogue just now. Showing the copy saved ${fetched ? `on ${day(fetched, "long")}` : "in this browser"}.`

export interface SetupsList {
  readonly title: string
  readonly detail: string
  readonly entries: ReadonlyArray<ConfigDirectoryEntry>
}

/** The order that counts: the chosen one while there are figures for it. */
export const orderIn = ({ order, popularity }: SetupsState): ConfigSetupOrder =>
  setupOrders(popularity).includes(order) ? order : "featuredFirst"

/** A group, or what the search finds in the whole list. */
export function setupsList(state: SetupsState, filter: ConfigSetupFilter): SetupsList {
  const all = state.snapshot?.index.entries ?? []
  const query = state.query.trim()
  const order = orderIn(state)
  const entries = orderSetups(findSetups(all, filter, query), order, state.popularity)
  const total = setupsWord(all.length)
  if (query !== "") {
    return {
      title: "Results",
      entries,
      detail:
        entries.length === 0
          ? `None of ${total}`
          : `${entries.length} of ${total} ${entries.length === 1 ? "matches" : "match"} “${query}”`,
    }
  }
  const some = filter === "all" ? total : `${entries.length} of ${total}`
  const detail =
    order === "featuredFirst" || !state.popularity
      ? filter === "all"
        ? `All ${total}`
        : some
      : `${some}, the most ${order === "mostImported" ? "imported" : "viewed"} in the last ${period(state.popularity.periodDays)} first`
  return { title: filterWords[filter].title, entries, detail }
}

/** The last line of a card: how often it is used when the list is in that order, or where it was published. */
export function cardNote(
  { popularity, ...state }: SetupsState,
  { id, provenance }: ConfigDirectoryEntry
): string {
  const order = orderIn({ popularity, ...state })
  const figures = popularity?.setups.get(id)
  const count = order === "mostImported" ? figures?.imports : order === "mostViewed" ? figures?.views : null
  return popularity && typeof count === "number"
    ? `${order === "mostImported" ? "Imported" : "Viewed"} ${count} ${count === 1 ? "time" : "times"} in the last ${period(popularity.periodDays)}`
    : `As published by ${provenance.publishedBy}`
}

/** Two letters or a digit for the round badge: "Iron Larks 2" is IL. */
export function initials(name: string): string {
  const words = name.match(/[\p{L}\p{N}]+/gu)?.slice(0, 2) ?? []
  return (
    words
      .map((word) => (/^\d+$/.test(word) ? word : Array.from(word)[0]))
      .join("")
      .toUpperCase() || "?"
  )
}

/** Which drawn map stands behind a setup: its favourite one, or always the same for the same setup. It is only a picture. */
export const setupMap = ({ favoriteMap, id }: ConfigDirectoryEntry): string =>
  favoriteMap ?? id.replaceAll("-", "_")

const attributions = {
  "self-published": "The player published it there.",
  listed: "That page lists it under this name; the catalogue can’t confirm who made it.",
  uploaded: "It was uploaded there under this name; the catalogue can’t confirm who made it.",
} as const

export function provenanceWords(entry: ConfigDirectoryEntry): string {
  const { attribution, retrievedAt, changes } = entry.provenance
  const shared = shareCredit(entry)
  return [
    ...(shared ? [`${shared}.`] : [`Copied on ${dayWords(retrievedAt, "long")}.`, attributions[attribution]]),
    changes,
    "The signature shows this entry came from the catalogue unchanged; it doesn’t make a config safe, so you still review every line.",
  ].join(" ")
}

export function setupFacts({
  era,
  team,
  role,
  favoriteMap,
}: ConfigDirectoryEntry): Array<{ label: string; value: string }> {
  return [
    { label: "Era", value: era },
    { label: "Team", value: team ?? "None listed" },
    ...(role ? [{ label: "Role", value: role }] : []),
    ...(favoriteMap ? [{ label: "Favorite map", value: mapName(favoriteMap) }] : []),
  ]
}
