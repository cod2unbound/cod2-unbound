import { concatBytes } from "./bytes.ts"
import { ConfigDocument, keyNumber, keySpelling } from "./config-document.ts"
import type { ConfigDialect } from "./config-document.ts"

// The keys the game sets by itself. At a start it runs default_localize_mp.cfg, or default_mp.cfg when that is missing,
// then language.cfg, and the player's own file after them. So a file without "unbindall" leaves the game's keys as they
// are, and only the ones it names itself are its own.

const choices = [["default_localize_mp.cfg", "default_mp.cfg"], ["language.cfg"]] as const
/** Every file that can hold the game's keys. */
export const gameKeyFiles: ReadonlyArray<string> = choices.flat()

/** What each key runs before the player's own file, by the texts of the files that were found. */
export function gameKeys(
  files: ReadonlyMap<string, Uint8Array>,
  dialect: ConfigDialect
): ReadonlyMap<number, Uint8Array> {
  const run = choices.flatMap((names) => {
    // An empty file counts as missing.
    const found = names.find((name) => (files.get(name)?.length ?? 0) > 0)
    const text = found === undefined ? undefined : files.get(found)
    return text ? [text, [10]] : []
  })
  const document = new ConfigDocument(concatBytes(...run), dialect)
  const keys = new Map<number, Uint8Array>()
  for (let key = 1; key < 256; key++) {
    if (key >= 65 && key <= 90) {
      continue
    }
    const bytes = document.effectiveBindBytes(keySpelling(key))
    if (bytes && bytes.length > 0) {
      keys.set(key, bytes)
    }
  }
  return keys
}

/** The game's keys that stay as they are with this file. */
export function standingKeys(
  document: ConfigDocument,
  keys: ReadonlyMap<number, Uint8Array>
): ReadonlyMap<number, Uint8Array> {
  if (keys.size === 0) {
    return keys
  }
  const named = new Set<number | null>()
  for (const { kind, tokens } of document.commands) {
    if (kind === "unbindall") {
      return new Map()
    }
    if (kind === "unbind" && tokens.length === 2) {
      named.add(keyNumber(tokens[1].text, false))
    }
    if (kind === "bind" && tokens.length >= 3) {
      named.add(keyNumber(tokens[1].text))
    }
  }
  return new Map([...keys].filter(([key]) => !named.has(key)))
}
