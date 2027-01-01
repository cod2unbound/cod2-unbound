import { compareText, sameBytes } from "./bytes.ts"
import type { ConfigCatalog } from "./config-catalog.ts"
import { ConfigDocument, keyNumber, keySpelling } from "./config-document.ts"
import type { ConfigDialect } from "./config-document.ts"
import { standingKeys } from "./game-keys.ts"
import { displaySetting, formatNumber, sameSetting, settingSpec } from "./config-values.ts"
import { ConfigProfileError, decodeMetadata } from "./profile.ts"
import type { ConfigMetadata, ConfigProfileVersion } from "./profile.ts"

// What changed between two versions of a loadout, in the words of the settings pages.

export interface ConfigChange {
  readonly id: string
  readonly label: string
  readonly setting: string | null
  /** Not among the settings that the pages show first. */
  readonly minor: boolean
  /** Empty when only the new state says something. */
  readonly before: string
  readonly after: string
}

const dpi = (value: number | null): string => (value === null ? unset : `${formatNumber(value)} DPI`)

/**
 * A setting without a line has the game's default, and a key without one keeps what the game gives it (`gameKeys`). The
 * game writes all of them out when it saves, so a line that says the same is no change.
 */
export function configChanges(
  before: ConfigProfileVersion,
  after: ConfigProfileVersion,
  dialect: ConfigDialect,
  catalog: ConfigCatalog,
  gameKeys: ReadonlyMap<number, Uint8Array> = new Map()
): Array<ConfigChange> {
  const old = new ConfigDocument(before.config, dialect)
  const changed = new ConfigDocument(after.config, dialect)
  const commands = [...old.commands, ...changed.commands].filter(({ tokens }) => tokens.length >= 2)
  const names = new Set(
    commands.filter(({ kind }) => kind === "setting").map(({ tokens }) => tokens[1].text.toLowerCase())
  )
  const changes: Array<ConfigChange> = []
  const add = (id: string, label: string, from: string, to: string, setting: string | null = null) =>
    changes.push({
      id,
      label,
      setting,
      minor: setting !== null && !catalog.setting(setting)?.guided,
      before: from,
      after: to,
    })

  let others = 0
  for (const name of [...names].sort(compareText)) {
    const from = old.effectiveSetting(name)
    const to = changed.effectiveSetting(name)
    if (from === to) {
      continue
    }
    const setting = catalog.setting(name)
    const spec = setting && settingSpec(setting, dialect)
    if (!setting) {
      others++
    } else if (spec) {
      const was = from ?? spec.defaultText
      const now = to ?? spec.defaultText
      const same = was === null || now === null ? was === now : sameSetting(spec, was, now)
      if (!same) {
        add(name, setting.title, displaySetting(spec, was), displaySetting(spec, now), setting.name)
      }
    } else {
      const shown = (value: string | null): string =>
        value === null ? unset : /password|cdkey|^codkey$/.test(name) ? "Hidden" : value
      add(name, setting.title, shown(from), shown(to), setting.name)
    }
  }
  const named = commands
    .filter(({ kind }) => kind === "bind" || kind === "unbind")
    .flatMap(({ tokens }) => keyNumber(tokens[1].text) ?? [])
  const keys = new Set([...gameKeys.keys(), ...named])
  const runs = (document: ConfigDocument): ((key: number) => Uint8Array) => {
    const standing = standingKeys(document, gameKeys)
    return (key) => document.effectiveBindBytes(keySpelling(key)) ?? standing.get(key) ?? none
  }
  const [ran, run] = [runs(old), runs(changed)]
  const binds = [...keys].filter((key) => !sameBytes(ran(key), run(key))).length
  if (binds > 0) {
    add("binds", "Key bindings", "", binds === 1 ? "1 key changed" : `${binds} keys changed`)
  }
  if (others > 0) {
    add("other", "Other lines", "", others === 1 ? "1 line changed" : `${others} lines changed`)
  }
  if (!sameBytes(before.chain, after.chain)) {
    add("chain", "Advanced binds", "", !before.chain ? "Added" : !after.chain ? "Removed" : "Changed")
  }

  const was = readable(before.metadata)
  const now = readable(after.metadata)
  if (!was || !now) {
    return changes
  }
  const list = (items: Iterable<string>): string =>
    [...items]
      .map((item) => catalog.setting(item)?.title ?? item)
      .sort(compareText)
      .join(", ") || "None"

  if (was.displayName !== now.displayName) {
    add("name", "Loadout name", was.displayName, now.displayName)
  }
  if (!sameItems(was.locks, now.locks)) {
    add("locks", "Locked settings", list(was.locks), list(now.locks))
  }
  const noted = sameItems([...was.notes.keys()], [...now.notes.keys()])
  if (!noted || [...was.notes].some(([name, text]) => now.notes.get(name) !== text)) {
    add("notes", noted ? "Edited notes" : "Notes", list(was.notes.keys()), list(now.notes.keys()))
  }
  if (was.dpi !== now.dpi) {
    add("dpi", "Mouse DPI", dpi(was.dpi), dpi(now.dpi))
  }
  return changes
}

export function changeSentence(changes: ReadonlyArray<ConfigChange>): string {
  if (changes.length === 0) {
    return "No settings changed."
  }
  // What the game wrote out for the first time, with a default nobody knows here, says the least.
  const weight = ({ before, minor }: ConfigChange): number => (before === unset ? 2 : Number(minor))
  const first = changes.toSorted((left, right) => weight(left) - weight(right))
  const shown = first
    .slice(0, 3)
    .map(({ label, before, after }) =>
      before === "" ? `${label}: ${after}` : `${label} ${before} → ${after}`
    )
  return `${shown.join(". ")}.${changes.length > 3 ? ` And ${changes.length - 3} more.` : ""}`
}

const none = new Uint8Array()
const unset = "Not set"

const sameItems = (left: ReadonlyArray<string>, right: ReadonlyArray<string>): boolean =>
  left.length === right.length && left.every((item) => right.includes(item))

function readable(bytes: Uint8Array | null): ConfigMetadata | null {
  try {
    return bytes && decodeMetadata(bytes, "snapshot")
  } catch (error) {
    if (error instanceof ConfigProfileError) {
      return null
    }
    throw error
  }
}
