import { compareText, latin1, sameBytes } from "./bytes.ts"
import { ConfigDocument, keyNumber, keySpelling } from "./config-document.ts"
import type { ConfigDialect } from "./config-document.ts"
import type { ConfigCatalog } from "./config-catalog.ts"
import { ConfigProfileError, sameVersion } from "./profile.ts"
import type { ConfigProfileRead, ConfigProfileVersion } from "./profile.ts"
import { standingKeys } from "./game-keys.ts"

// Which key runs which action, and changes to one key at a time. A key is the game's own
// number, with capital letters folded into small ones.

/** The key a name stands for, or null when the game has no such key. */
export function parseKey(name: string): number | null {
  const number = keyNumber(name)
  return number !== null && number >= 1 ? number : null
}

/** The console key, which cannot be reassigned. */
export const isReservedKey = (key: number): boolean => key === 96 || key === 126

const scanCodeMask = 1 << 30
const scanCodes: ReadonlyMap<number, number> = new Map([
  [158, 13],
  [82, 154],
  [81, 155],
  [80, 156],
  [79, 157],
  [226, 158],
  [230, 158],
  [224, 159],
  [228, 159],
  [225, 160],
  [229, 160],
  [227, 150],
  [231, 150],
  [57, 151],
  [72, 153],
  [73, 161],
  [78, 163],
  [75, 164],
  [74, 165],
  [77, 166],
  [95, 182],
  [96, 183],
  [97, 184],
  [92, 185],
  [93, 186],
  [94, 187],
  [89, 188],
  [90, 189],
  [91, 190],
  [88, 191],
  [98, 192],
  [99, 193],
  [84, 194],
  [86, 195],
  [87, 196],
  [83, 197],
  [85, 198],
  [103, 199],
])

/** The game's key for an SDL key code. The browser build reports keys through SDL too. */
export function keyFromSdl(code: number): number | null {
  if (code >= scanCodeMask) {
    const scan = code ^ scanCodeMask
    if (scan >= 58 && scan <= 69) {
      return 167 + scan - 58
    }
    if (scan >= 104 && scan <= 106) {
      return 179 + scan - 104
    }
    return scanCodes.get(scan) ?? null
  }
  if (code === 8) {
    return 127
  }
  if (code === 127) {
    return 162
  }
  return code === 9 || code === 13 || code === 27 || (code >= 32 && code < 127) ? code : null
}

/** The game's key for a pointer button as a page numbers them: left, middle, right, back, forward. */
export const keyFromButton = (button: number): number | null => [200, 202, 201, 203, 204][button] ?? null
/** The game's key for a wheel step. A page counts scrolling down as positive. */
export const keyFromWheel = (deltaY: number): number | null =>
  !Number.isFinite(deltaY) || deltaY === 0 ? null : deltaY < 0 ? 206 : 205

export type ConfigBindingGroup = "movement" | "combat" | "communication" | "gameUI"
export type ConfigBindingSlot = "primary" | "secondary"

const bindingMessages = {
  unavailableAction: "This action is not available in this game build.",
  reservedKey: "This key opens the console and cannot be reassigned.",
  duplicateActionKey: "This key already runs this action.",
  conflictNeedsReview: "This key already has a binding. Review it before replacing it.",
  locked: "Unlock this binding before changing it.",
} as const
export type ConfigBindingFailure = keyof typeof bindingMessages

export class ConfigBindingError extends Error {
  readonly failure: ConfigBindingFailure
  constructor(failure: ConfigBindingFailure, lock?: string) {
    super(lock === undefined ? bindingMessages[failure] : `Unlock ${lock} before changing this binding.`)
    this.failure = failure
  }
}

export interface ConfigBindingAction {
  readonly name: string
  readonly title: string
  readonly summary: string
  readonly group: ConfigBindingGroup
}

export interface ConfigBindingEntry {
  readonly key: number
  readonly bytes: Uint8Array
  readonly text: string
  /** The action the key runs, or null when it runs something of the player's own. */
  readonly action: string | null
  /** Whether releasing the key runs commands too. */
  readonly hasReleaseTail: boolean
  /** The game sets this key by itself, and the player's file leaves it so. */
  readonly fromGame: boolean
}

export interface ConfigBindingRow {
  readonly action: ConfigBindingAction
  readonly keys: ReadonlyArray<number>
}

export interface ConfigBindingEdit {
  readonly profileId: string
  readonly action: ConfigBindingAction | null
  readonly oldKey: number | null
  readonly key: number | null
  readonly conflict: ConfigBindingEntry | null
  readonly before: ConfigProfileVersion
  readonly document: ConfigDocument
  readonly summary: string
}

const groups: ReadonlyMap<string, ConfigBindingGroup> = new Map([
  ...[
    "+forward",
    "+back",
    "+moveleft",
    "+moveright",
    "+leanleft",
    "+leanright",
    "+gostand",
    "+stance",
    "+left",
    "+right",
    "+strafe",
    "+mlook",
    "+lookup",
    "+lookdown",
    "gocrouch",
    "goprone",
    "togglecrouch",
    "toggleprone",
  ].map((name) => [name, "movement"] as const),
  ...[
    "+attack",
    "+speed",
    "+reload",
    "+frag",
    "+smoke",
    "+melee",
    "+holdbreath",
    "+binoculars",
    "toggleads",
    "weapnext",
    "weapprev",
  ].map((name) => [name, "combat"] as const),
  ...["chatmodepublic", "chatmodeteam", "say", "say_team", "mp_quickmessage", "+talk"].map(
    (name) => [name, "communication"] as const
  ),
])

export class ConfigBindings {
  readonly document: ConfigDocument
  readonly actions: ReadonlyArray<ConfigBindingAction>
  readonly entries: ReadonlyArray<ConfigBindingEntry>
  readonly #actions: ReadonlyMap<string, ConfigBindingAction>
  readonly #gameKeys: ReadonlyMap<number, Uint8Array>

  /**
   * `titles` gives an action another name than the game's own menu does. `gameKeys` is what the game sets before it
   * runs the player's file.
   */
  constructor(
    document: ConfigDocument,
    catalog: ConfigCatalog,
    dialect: ConfigDialect = document.dialect,
    titles: ReadonlyMap<string, string> = new Map(),
    gameKeys: ReadonlyMap<number, Uint8Array> = new Map()
  ) {
    this.document = document
    this.#gameKeys = gameKeys
    const standing = standingKeys(document, gameKeys)
    this.actions = catalog.data.commands
      .flatMap((command) => {
        const title = titles.get(command.name.toLowerCase()) ?? command.menuLabel
        if (!title || !command.bindable || !command.variants[dialect] || command.name.startsWith("-")) {
          return []
        }
        return [
          {
            name: command.name,
            title,
            summary: command.summary,
            group: groups.get(command.name.toLowerCase()) ?? "gameUI",
          } as const,
        ]
      })
      .sort((left, right) => compareText(left.name, right.name))
    this.#actions = new Map(this.actions.map((action) => [action.name.toLowerCase(), action]))
    const entries: Array<ConfigBindingEntry> = []
    for (let key = 1; key < 256; key++) {
      if (key >= 65 && key <= 90) {
        continue
      }
      const bytes = standing.get(key) ?? document.effectiveBindBytes(keySpelling(key))
      if (!bytes || bytes.length === 0) {
        continue
      }
      const text = latin1(bytes)
      entries.push({
        key,
        bytes,
        text,
        action: this.action(text)?.name ?? null,
        hasReleaseTail: bytes[0] === 43 && bytes.includes(59),
        fromGame: standing.has(key),
      })
    }
    this.entries = entries
  }

  action(name: string): ConfigBindingAction | null {
    return this.#actions.get(name.toLowerCase()) ?? null
  }

  entry(key: number): ConfigBindingEntry | null {
    return this.entries.find((entry) => entry.key === key) ?? null
  }

  row(name: string): ConfigBindingRow | null {
    const action = this.action(name)
    return (
      action && {
        action,
        keys: this.entries.filter((entry) => entry.action === action.name).map((entry) => entry.key),
      }
    )
  }

  /** The actions a key's own script runs, each once. */
  actionsOf(entry: ConfigBindingEntry): ReadonlyArray<ConfigBindingAction> {
    const commands = new ConfigDocument(entry.bytes, this.document.dialect).commands.filter(
      ({ tokens }) => tokens.length === 1
    )
    return [...new Set(commands.flatMap(({ name }) => this.action(name) ?? []))]
  }

  titleOf(entry: ConfigBindingEntry): string {
    return (
      this.actionsOf(entry)
        .map((action) => action.title)
        .join(" and ") || entry.text
    )
  }

  /** Puts a key into an action's first or second place, or empties that place. */
  prepare(
    profile: ConfigProfileRead,
    name: string,
    slot: ConfigBindingSlot,
    key: number | null
  ): ConfigBindingEdit {
    this.#checkSource(profile)
    const row = this.row(name)
    if (!row) {
      throw new ConfigBindingError("unavailableAction")
    }
    return this.#prepareRow(profile, row, row.keys[slot === "primary" ? 0 : 1] ?? null, key)
  }

  /** Moves what a key runs to another key. */
  prepareMove(profile: ConfigProfileRead, old: number, key: number): ConfigBindingEdit {
    this.#checkSource(profile)
    checkKey(key)
    const previous = this.entry(old)
    if (!previous) {
      throw new ConfigProfileError("conflict")
    }
    const row = previous.action === null ? null : this.row(previous.action)
    if (row) {
      return this.#prepareRow(profile, row, old, key)
    }
    const document = key === old ? this.document : this.#clear(old).setBind(keySpelling(key), previous.bytes)
    return this.#edit(profile, null, old, key, key === old ? null : this.entry(key), document)
  }

  /** Gives a key text of the player's own, or clears it. */
  prepareKey(profile: ConfigProfileRead, key: number, binding: Uint8Array | null): ConfigBindingEdit {
    this.#checkSource(profile)
    checkKey(key)
    const value = binding && binding.length > 0 ? binding : null
    const name = keySpelling(key)
    const existing = this.entry(key)
    const conflict = value && existing && !sameBytes(value, existing.bytes) ? existing : null
    return this.#edit(
      profile,
      value && this.action(latin1(value)),
      key,
      value ? key : null,
      conflict,
      value ? this.document.setBind(name, value) : this.#clear(key)
    )
  }

  #prepareRow(
    profile: ConfigProfileRead,
    { action, keys }: ConfigBindingRow,
    old: number | null,
    key: number | null
  ): ConfigBindingEdit {
    checkKey(key)
    if (key !== null && key !== old && keys.includes(key)) {
      throw new ConfigBindingError("duplicateActionKey")
    }
    let { document } = this
    if (key !== old) {
      if (old !== null) {
        document = this.#clear(old)
      }
      if (key !== null) {
        document = document.setBind(keySpelling(key), action.name)
      }
    }
    return this.#edit(
      profile,
      action,
      old,
      key,
      key === old || key === null ? null : this.entry(key),
      document
    )
  }

  /** Without the player's own line the game's key would be back, so an empty one takes its place. */
  #clear(key: number): ConfigDocument {
    const name = keySpelling(key)
    const without = this.document.removeBind(name)
    return standingKeys(without, this.#gameKeys).has(key) ? without.setBind(name, "") : without
  }

  #edit(
    profile: ConfigProfileRead,
    action: ConfigBindingAction | null,
    oldKey: number | null,
    key: number | null,
    conflict: ConfigBindingEntry | null,
    document: ConfigDocument
  ): ConfigBindingEdit {
    const summary = action
      ? `Changed ${action.title} binding`
      : key !== null
        ? `Changed ${keySpelling(key)} binding`
        : `Cleared ${oldKey === null ? "key" : keySpelling(oldKey)} binding`
    const edit = {
      profileId: profile.profile.id,
      action,
      oldKey,
      key,
      conflict,
      before: profile.version,
      document,
      summary,
    }
    checkBindingLocks(edit, profile)
    return edit
  }

  #checkSource(profile: ConfigProfileRead): void {
    if (
      profile.document.dialect !== this.document.dialect ||
      !sameBytes(profile.version.config, this.document.bytes)
    ) {
      throw new ConfigProfileError("conflict")
    }
  }
}

/** Makes sure an edit still fits the loadout as it is now. Its document is then ready to be saved. */
export function confirmBinding(
  edit: ConfigBindingEdit,
  current: ConfigProfileRead,
  replaceConflict = false
): ConfigDocument {
  if (!sameVersion(current.version, edit.before) || current.document.dialect !== edit.document.dialect) {
    throw new ConfigProfileError("conflict")
  }
  checkBindingLocks(edit, current)
  if (edit.conflict && !replaceConflict) {
    throw new ConfigBindingError("conflictNeedsReview")
  }
  return edit.document
}

function checkKey(key: number | null): void {
  if (key !== null && isReservedKey(key)) {
    throw new ConfigBindingError("reservedKey")
  }
}

function checkBindingLocks(edit: ConfigBindingEdit, profile: ConfigProfileRead): void {
  if (profile.metadata.locks.length === 0) {
    return
  }
  const keys = [edit.oldKey, edit.key].filter((key) => key !== null)
  const names = new Set<string>(edit.action ? [edit.action.name.toLowerCase()] : [])
  const texts = keys.flatMap((key) =>
    [profile.document, edit.document].map((document) => document.effectiveBindBytes(keySpelling(key)))
  )
  for (const bytes of [...texts, edit.conflict?.bytes]) {
    const first = bytes && new ConfigDocument(bytes, edit.document.dialect).commands[0]
    if (first && first.tokens.length > 0) {
      names.add(first.name)
    }
  }
  for (const lock of [...profile.metadata.locks].sort(compareText)) {
    const name = lock.toLowerCase()
    const key = name.startsWith("bind:") ? parseKey(name.slice(5)) : null
    if (
      (key !== null && keys.includes(key)) ||
      names.has(name.startsWith("action:") ? name.slice(7) : name)
    ) {
      throw new ConfigBindingError("locked", lock)
    }
  }
}
