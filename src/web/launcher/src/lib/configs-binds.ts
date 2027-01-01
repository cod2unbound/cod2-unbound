import { ConfigBindings, confirmBinding, isReservedKey } from "../core/bindings.ts"
import type {
  ConfigBindingEdit,
  ConfigBindingEntry,
  ConfigBindingGroup,
  ConfigBindingRow,
  ConfigBindingSlot,
} from "../core/bindings.ts"
import { latin1Bytes } from "../core/bytes.ts"
import type { ConfigCatalog } from "../core/config-catalog.ts"
import { ConfigDocument, keySpelling } from "../core/config-document.ts"
import type { ConfigProfileRead } from "../core/profile.ts"
import type { Change } from "./configs-settings.ts"

// The binds pages: how a key is called, in which order the actions come, and the changes a new key makes.

export type KeyRole = ConfigBindingGroup | "free" | "unusable"
export const roleNames: Readonly<Record<KeyRole, string>> = {
  movement: "Movement",
  communication: "Communication",
  combat: "Combat",
  gameUI: "Game & UI",
  free: "Not bound",
  unusable: "The game can’t use it",
}
export const actionGroups: ReadonlyArray<ConfigBindingGroup> = [
  "movement",
  "combat",
  "communication",
  "gameUI",
]

/** What is used most comes first in its group, and the rest follows by name. */
const order: ReadonlyArray<string> = [
  "+forward",
  "+back",
  "+moveleft",
  "+moveright",
  "+leanleft",
  "+leanright",
  "+gostand",
  "gocrouch",
  "goprone",
  "togglecrouch",
  "toggleprone",
  "+attack",
  "toggleads",
  "+speed",
  "+reload",
  "+melee",
  "+holdbreath",
  "+frag",
  "+smoke",
  "weapnext",
  "weapprev",
  "+activate",
  "+scores",
]
const rank = (name: string): number => {
  const place = order.indexOf(name.toLowerCase())
  return place < 0 ? order.length : place
}

export function actionRows(
  bindings: ConfigBindings,
  group: ConfigBindingGroup,
  query: string,
  mac: boolean
): Array<ConfigBindingRow> {
  const search = query.trim().toLocaleLowerCase()
  return bindings.actions
    .filter((action) => action.group === group)
    .flatMap(({ name }) => bindings.row(name) ?? [])
    .filter(
      ({ action, keys }) =>
        search === "" ||
        [action.title, ...keys.flatMap((key) => [keyName(key, mac), keySpelling(key)])].some((text) =>
          text.toLocaleLowerCase().includes(search)
        )
    )
    .sort(
      (left, right) =>
        rank(left.action.name) - rank(right.action.name) ||
        left.action.title.localeCompare(right.action.title)
    )
}

/** Keys that run something else than one action: scripts, several actions, commands of a mod. */
export function otherEntries(
  bindings: ConfigBindings,
  query: string,
  mac: boolean
): Array<ConfigBindingEntry> {
  const search = query.trim().toLocaleLowerCase()
  return bindings.entries
    .filter(({ action }) => action === null)
    .filter(
      (entry) =>
        search === "" ||
        [keyName(entry.key, mac), entry.text, bindings.titleOf(entry)].some((text) =>
          text.toLocaleLowerCase().includes(search)
        )
    )
}

/** Keys that run this action together with something else. They belong to no place of its own. */
export function sharedKeys(bindings: ConfigBindings, action: string): Array<number> {
  return bindings.entries
    .filter((entry) => entry.action === null && bindings.actionsOf(entry).some(({ name }) => name === action))
    .map(({ key }) => key)
}

const named: ReadonlyMap<number, string> = new Map([
  [32, "Space"],
  [9, "Tab"],
  [27, "Esc"],
  [151, "Caps Lock"],
  [160, "Shift"],
  [154, "↑"],
  [155, "↓"],
  [156, "←"],
  [157, "→"],
  [161, "Insert"],
  [163, "Page Down"],
  [164, "Page Up"],
  [165, "Home"],
  [166, "End"],
  [153, "Pause"],
  [205, "Wheel down"],
  [206, "Wheel up"],
  [182, "Num 7"],
  [183, "Num 8"],
  [184, "Num 9"],
  [185, "Num 4"],
  [186, "Num 5"],
  [187, "Num 6"],
  [188, "Num 1"],
  [189, "Num 2"],
  [190, "Num 3"],
  [191, "Num Enter"],
  [192, "Num 0"],
  [193, "Num ."],
  [194, "Num /"],
  [195, "Num -"],
  [196, "Num +"],
  [197, "Num Lock"],
  [198, "Num *"],
  [199, "Num ="],
])
const macNames: ReadonlyMap<number, string> = new Map([
  [13, "Return"],
  [127, "Delete"],
  [162, "Forward Delete"],
  [158, "Option"],
  [159, "Control"],
  [150, "Command"],
])
const pcNames: ReadonlyMap<number, string> = new Map([
  [13, "Enter"],
  [127, "Backspace"],
  [162, "Delete"],
  [158, "Alt"],
  [159, "Ctrl"],
  [150, "Windows"],
])

export function keyName(key: number, mac: boolean): string {
  const name = named.get(key) ?? (mac ? macNames : pcNames).get(key)
  if (name !== undefined) {
    return name
  }
  if (key >= 200 && key <= 204) {
    return `Mouse ${key - 199}`
  }
  if (key >= 167 && key <= 181) {
    return `F${key - 166}`
  }
  if (key > 32 && key < 127) {
    return String.fromCharCode(key).toUpperCase()
  }
  return key > 127 && key < 148 ? String.fromCharCode(Number(keySpelling(key))) : keySpelling(key)
}

/** The system or the browser keeps this key for itself, so the game does not get it. */
export const isSystemKey = (key: number): boolean => key === 150

export function keyRole(bindings: ConfigBindings, key: number | null): KeyRole {
  if (key === null || isSystemKey(key)) {
    return "unusable"
  }
  if (isReservedKey(key)) {
    return "gameUI"
  }
  const entry = bindings.entry(key)
  if (!entry) {
    return "free"
  }
  const [first] = bindings.actionsOf(entry)
  return first?.group ?? "gameUI"
}

/** Why a pressed key cannot be bound, or null when it can. */
export function refusal(key: number | null, mac: boolean): string | null {
  if (key === null) {
    return "The game can’t hear this key."
  }
  if (isReservedKey(key)) {
    return "This key opens the console, so it can’t do anything else."
  }
  return isSystemKey(key)
    ? `Your system or your browser keeps ${keyName(key, mac)} for itself, so the game never sees it.`
    : null
}

// Changes

/** A key for one of an action's two places, or a new key for whatever another key runs now. */
export type KeyPlace =
  | { readonly kind: "slot"; readonly action: string; readonly slot: ConfigBindingSlot }
  | { readonly kind: "move"; readonly key: number }

/** What the rules need beside the loadout: the list of actions, and the keys that the game sets by itself. */
export interface BindRules {
  readonly catalog: ConfigCatalog
  readonly gameKeys: ReadonlyMap<number, Uint8Array>
}

export const bindingsOf = (document: ConfigDocument, { catalog, gameKeys }: BindRules): ConfigBindings =>
  new ConfigBindings(document, catalog, document.dialect, undefined, gameKeys)

function prepare(
  read: ConfigProfileRead,
  rules: BindRules,
  place: KeyPlace,
  key: number | null
): ConfigBindingEdit {
  const bindings = bindingsOf(read.document, rules)
  if (place.kind === "slot") {
    return bindings.prepare(read, place.action, place.slot, key)
  }
  return key === null
    ? bindings.prepareKey(read, place.key, null)
    : bindings.prepareMove(read, place.key, key)
}

export interface KeyChange extends Change {
  /** What the key runs already, when it runs something else. */
  readonly conflict: ConfigBindingEntry | null
  /** Whether one press can do both. */
  readonly canShare: boolean
}

// On release the game turns only the first "+" of a key's text into "-" and runs the rest once more. An action that is
// held would stay down for good when it is not alone, so only actions that are done at once can share a key.
function holds(text: string, { dialect }: ConfigDocument): boolean {
  const bytes = latin1Bytes(text)
  return (
    bytes === null || new ConfigDocument(bytes, dialect).commands.some(({ name }) => name.startsWith("+"))
  )
}

/** Throws the rules' own words when the key cannot go there. `both` keeps what the key ran and adds the action. */
export function changeKey(
  read: ConfigProfileRead,
  rules: BindRules,
  place: KeyPlace,
  key: number | null,
  both = false
): KeyChange {
  const { summary, conflict } = prepare(read, rules, place, key)
  const mine =
    place.kind === "slot" ? place.action : (bindingsOf(read.document, rules).entry(place.key)?.text ?? "")
  const canShare = conflict !== null && !holds(conflict.text, read.document) && !holds(mine, read.document)
  return {
    summary,
    conflict,
    canShare,
    editor: (now) => {
      const edit = prepare(now, rules, place, key)
      const document = confirmBinding(edit, now, true)
      const added = edit.key === null ? null : document.effectiveBind(keySpelling(edit.key))
      const together =
        both && canShare && edit.conflict && added !== null
          ? latin1Bytes(`${edit.conflict.text}; ${added}`)
          : null
      return {
        document:
          together && edit.key !== null ? document.setBind(keySpelling(edit.key), together) : document,
      }
    },
  }
}

/** Puts one action on a key that is free or runs something else. */
export function giveAction(rules: BindRules, key: number, action: string): Change {
  return {
    summary: `Changed ${keySpelling(key)} binding`,
    editor: (now) => ({
      document: confirmBinding(
        bindingsOf(now.document, rules).prepareKey(now, key, latin1Bytes(action)),
        now,
        true
      ),
    }),
  }
}
