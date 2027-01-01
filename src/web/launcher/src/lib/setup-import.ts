import { latin1 } from "../core/bytes.ts"
import type { ConfigCatalog } from "../core/config-catalog.ts"
import { importLimits, isCredentialFile } from "../core/import-source.ts"
import { findProfiles, handleFolder, listedFolder } from "./configs-folder.ts"
import type { FoundProfile } from "./configs-folder.ts"
import { Importer } from "./configs-import.ts"
import type { Configs } from "./configs.ts"
import { configuredName } from "./setup.ts"
import type { GameFolder, OwnConfig, ProfileOffer, SetupConfigs } from "./setup.ts"

// Setup's own config: a file or a player profile, through the same review as an import in Configs. It becomes the
// loadout Main when setup ends; until then nothing is written.

const loadoutName = "Main"

export class SetupImport implements SetupConfigs {
  readonly configs: Configs
  readonly catalog: ConfigCatalog
  readonly importer: Importer
  #found: ReadonlyArray<FoundProfile> = []
  static is(configs: SetupConfigs): configs is SetupImport {
    return #found in configs
  }
  #source = ""
  #name = ""

  constructor(configs: Configs, catalog: ConfigCatalog, mac: boolean) {
    this.configs = configs
    this.catalog = catalog
    // Setup takes no links, so nothing is ever fetched.
    this.importer = new Importer(configs, catalog, () => Promise.reject(Error("Setup reads no links.")), mac)
  }

  subscribe(listener: () => void): () => void {
    return this.importer.subscribe(listener)
  }

  get own(): OwnConfig | null {
    const { review } = this.importer.state
    if (!review) {
      return null
    }
    const { phase, name, items } = review
    const base = {
      source: this.#source,
      into: name,
      playerName: this.#name,
      settings: 0,
      binds: 0,
      left: 0,
      problem: "",
    }
    if (phase === "loading") {
      return { ...base, phase: "reading" }
    }
    if (phase === "failed") {
      return { ...base, phase: "failed", problem: review.problem ?? "" }
    }
    if (!items.some(({ selectable }) => selectable)) {
      return {
        ...base,
        phase: "failed",
        problem: `${this.#source} has no settings or key bindings to bring in.`,
      }
    }
    const chosen = items.filter(({ selected }) => selected)
    const binds = chosen.filter(({ kind }) => kind === "bind").length
    return {
      ...base,
      phase: "ready",
      settings: chosen.length - binds,
      binds,
      left: items.length - chosen.length,
    }
  }

  async file(file: File): Promise<void> {
    const small = !isCredentialFile(file.name) && file.size <= importLimits.maximumFileBytes
    await this.#begin(file.name, small ? async () => new Uint8Array(await file.arrayBuffer()) : null, () =>
      this.importer.file(file, loadoutName)
    )
  }

  /** The player profiles in the chosen game folder, the one used last first. Copies put aside are left to Configs. */
  async look(folder: GameFolder): Promise<ReadonlyArray<ProfileOffer>> {
    const root = "handle" in folder ? handleFolder(folder.handle) : listedFolder(folder.files)
    const { profiles } = root ? await findProfiles(root) : { profiles: [] }
    this.#found = profiles.filter(({ backup, settings, binds }) => !backup && settings + binds > 0)
    return this.#found.map(({ id, name, inUse, settings, binds }) => ({ id, name, inUse, settings, binds }))
  }

  async profile(id: string): Promise<void> {
    const found = this.#found.find((profile) => profile.id === id)
    if (found) {
      await this.#begin(
        found.name,
        () => found.read(found.file, importLimits.maximumFileBytes),
        () => this.importer.profile(found.name, found.file, found.read, loadoutName)
      )
    }
  }

  clear(): void {
    this.#source = this.#name = ""
    this.importer.close()
  }

  /** Makes the loadout and chooses it for the next game. Answers why it couldn't, or null. */
  async apply(): Promise<string | null> {
    const id = await this.importer.apply()
    if (id === null) {
      return (
        this.importer.state.review?.problem ?? "The config couldn’t be written. Check your browser storage."
      )
    }
    await this.configs.use(id)
    const { failure } = this.configs.state
    return failure && `${failure.title}. ${failure.message}`
  }

  async #begin(
    source: string,
    bytes: (() => Promise<Uint8Array>) | null,
    begin: () => Promise<void>
  ): Promise<void> {
    this.#source = source
    this.#name = ""
    // The names of the loadouts there are, so that this one gets a name of its own.
    await this.configs.refresh()
    if (bytes) {
      this.#name = configuredName(latin1(await bytes().catch(() => new Uint8Array())))
    }
    await begin()
  }
}
