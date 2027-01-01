import { encodeConfigText } from "../core/config-document.ts"
import type { ConfigDialect } from "../core/config-document.ts"
import { gameKeyFiles, gameKeys } from "../core/game-keys.ts"
import { IwdDirectory } from "../core/iwd-directory.ts"
import { pageEnv } from "./env.ts"
import { mainArchives } from "./main-archives.ts"
import type { ArchivesEnvironment } from "./main-archives.ts"

// The keys the game sets by itself, read from the player's own game files. They are never part of this site.

export interface GameKeysState {
  /** `missing` when the game files are not in this browser, or can't be read now. */
  readonly phase: "looking" | "found" | "missing"
  readonly keys: ReadonlyMap<number, Uint8Array>
}

const nothing: ReadonlyMap<number, Uint8Array> = new Map()

/**
 * The archives in the order the game searches them: the last by name first, and the ones of a language after all others.
 * A build with CoD2x opens only the game's own archives there. The game in a browser starts in English.
 */
export function searched<Item extends { readonly name: string }>(
  items: ReadonlyArray<Item>,
  dialect: ConfigDialect
): ReadonlyArray<Item> {
  const upper = ({ name }: Item): string => name.toUpperCase()
  const language = ({ name }: Item): boolean => name.startsWith("localized_")
  return items
    .filter((item) =>
      language(item)
        ? /^localized_english_iw/i.test(item.name)
        : dialect === "stock" || /^iw_(?:[01]\d|2[0-4]|cod2x_01.*)\.iwd$/i.test(item.name)
    )
    .toSorted(
      (left, right) =>
        Number(language(left)) - Number(language(right)) || (upper(left) < upper(right) ? 1 : -1)
    )
}

async function readKeys(
  env: ArchivesEnvironment,
  dialect: ConfigDialect
): Promise<ReadonlyMap<number, Uint8Array>> {
  const found = new Map<string, Uint8Array>()
  for (const archive of searched(await mainArchives(env), dialect)) {
    if (gameKeyFiles.every((name) => found.has(name))) {
      break
    }
    const directory = await IwdDirectory.open(await archive.open())
    for (const name of gameKeyFiles) {
      const text = found.has(name) ? null : await directory?.text(name)
      if (text) {
        found.set(name, encodeConfigText(text))
      }
    }
  }
  return gameKeys(found, dialect)
}

/** The game's keys, read when Binds first needs them and again for the other edition. */
export class GameKeys {
  readonly #env: ArchivesEnvironment
  readonly #listeners = new Set<() => void>()
  #dialect: ConfigDialect | null = null
  state: GameKeysState = { phase: "looking", keys: nothing }

  constructor(env: ArchivesEnvironment = pageEnv) {
    this.#env = env
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  async look(dialect: ConfigDialect): Promise<void> {
    if (this.#dialect === dialect && this.state.phase !== "missing") {
      return
    }
    this.#dialect = dialect
    let keys = nothing
    try {
      keys = await readKeys(this.#env, dialect)
    } catch {
      // Without its files the page only knows what the loadout says itself.
    }
    if (this.#dialect !== dialect) {
      return
    }
    this.state = { phase: keys.size > 0 ? "found" : "missing", keys }
    for (const listener of this.#listeners) {
      listener()
    }
  }
}
