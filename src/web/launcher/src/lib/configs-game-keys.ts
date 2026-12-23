import { encodeConfigText } from "../core/config-document.ts"
import type { ConfigDialect } from "../core/config-document.ts"
import { gameKeyFiles, gameKeys } from "../core/game-keys.ts"
import { IwdDirectory } from "../core/iwd-directory.ts"
import { pageEnv } from "./env.ts"

// The keys the game sets by itself, read from the player's own game files. They are never part of this site.

export interface GameKeysEnvironment {
  readonly document: { readonly body: { readonly dataset: DOMStringMap } }
  readonly Cod2Fs: Pick<typeof Cod2Fs, "hasOpfs" | "getCacheMeta" | "readCached" | "getSavedHandle" | "queryHandlePermission" | "inspectInstall">
}

export interface GameKeysState {
  /** `missing` when the game files are not in this browser, or can't be read now. */
  readonly phase: "looking" | "found" | "missing"
  readonly keys: ReadonlyMap<number, Uint8Array>
}

interface Archive {
  readonly name: string
  open(): Promise<File>
}

const nothing: ReadonlyMap<number, Uint8Array> = new Map()

/** The archives in the game's main folder, in this browser's storage or in the folder the page reads itself. */
async function archives({ document, Cod2Fs }: GameKeysEnvironment): Promise<readonly Archive[]> {
  const own = (path: string): string | null => /^main\/([^/]+\.iwd)$/i.exec(path)?.[1] ?? null
  if (document.body.dataset.storage === "direct") {
    const handle = await Cod2Fs.getSavedHandle()
    if (!handle || await Cod2Fs.queryHandlePermission(handle) !== "granted") return []
    const { files } = await Cod2Fs.inspectInstall(handle)
    return files.flatMap(({ path, file }) => {
      const name = own(path)
      return name === null ? [] : [{ name, open: async () => file }]
    })
  }
  const meta = Cod2Fs.hasOpfs() ? await Cod2Fs.getCacheMeta() : null
  return (meta?.files ?? []).flatMap(entry => {
    const name = own(entry.path)
    return name === null ? [] : [{ name, open: () => Cod2Fs.readCached(entry) }]
  })
}

/**
 * The archives in the order the game searches them: the last by name first, and the ones of a language after all others.
 * A build with CoD2x opens only the game's own archives there. The game in a browser starts in English.
 */
export function searched<Item extends { readonly name: string }>(items: readonly Item[], dialect: ConfigDialect): readonly Item[] {
  const upper = ({ name }: Item): string => name.toUpperCase()
  const language = ({ name }: Item): boolean => name.startsWith("localized_")
  return items
    .filter(item => language(item) ? /^localized_english_iw/i.test(item.name) : dialect === "stock" || /^iw_(?:[01]\d|2[0-4]|cod2x_01.*)\.iwd$/i.test(item.name))
    .toSorted((left, right) => Number(language(left)) - Number(language(right)) || (upper(left) < upper(right) ? 1 : -1))
}

async function readKeys(env: GameKeysEnvironment, dialect: ConfigDialect): Promise<ReadonlyMap<number, Uint8Array>> {
  const found = new Map<string, Uint8Array>()
  for (const archive of searched(await archives(env), dialect)) {
    if (gameKeyFiles.every(name => found.has(name))) break
    const directory = await IwdDirectory.open(await archive.open())
    for (const name of gameKeyFiles) {
      const text = found.has(name) ? null : await directory?.text(name)
      if (text) found.set(name, encodeConfigText(text))
    }
  }
  return gameKeys(found, dialect)
}

/** The game's keys, read when Binds first needs them and again for the other edition. */
export class GameKeys {
  readonly #env: GameKeysEnvironment
  readonly #listeners = new Set<() => void>()
  #dialect: ConfigDialect | null = null
  state: GameKeysState = { phase: "looking", keys: nothing }

  constructor(env: GameKeysEnvironment = pageEnv) {
    this.#env = env
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  async look(dialect: ConfigDialect): Promise<void> {
    if (this.#dialect === dialect && this.state.phase !== "missing") return
    this.#dialect = dialect
    let keys = nothing
    try {
      keys = await readKeys(this.#env, dialect)
    } catch {
      // Without its files the page only knows what the loadout says itself.
    }
    if (this.#dialect !== dialect) return
    this.state = { phase: keys.size > 0 ? "found" : "missing", keys }
    for (const listener of this.#listeners) listener()
  }
}
