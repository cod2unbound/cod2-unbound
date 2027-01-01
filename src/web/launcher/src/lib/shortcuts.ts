import { isElement } from "./targets.ts"
import { lookup } from "../core/lookup.ts"
import { hasPage, pageLabels, pages } from "./pages.ts"
import type { PageName } from "./pages.ts"

// The keys of the launcher. Most are single keys, because a browser keeps the ones with Command or Control for itself.
// None works while the player types in a field, in a sheet or menu, or while the game has the page.

export type Action =
  | PageName
  | "settings"
  | "jump"
  | "find"
  | "refresh"
  | "connect"
  | "favorite"
  | "join"
  | "launch"
  | "shortcuts"

const pageKeys = { 1: "home", 2: "servers", 3: "library", 4: "configs" } as const satisfies Readonly<
  Record<string, PageName>
>
export const pageKey = (page: PageName): string =>
  Object.keys(pageKeys).find((key) => lookup(pageKeys, key) === page) ?? ""
const single = {
  ",": "settings",
  "/": "find",
  r: "refresh",
  l: "connect",
  f: "favorite",
  enter: "join",
  "?": "shortcuts",
} as const satisfies Readonly<Record<string, Action>>

export interface PressedKey {
  readonly key: string
  readonly altKey: boolean
  readonly ctrlKey: boolean
  readonly metaKey: boolean
  readonly shiftKey: boolean
  readonly repeat: boolean
  readonly isComposing: boolean
}

/** What a pressed key asks for, or null when the launcher has nothing for it. */
export function actionFor(event: PressedKey, mac: boolean): Action | null {
  if (event.repeat || event.isComposing || event.altKey) {
    return null
  }
  const command = mac ? event.metaKey : event.ctrlKey
  const other = mac ? event.ctrlKey : event.metaKey
  if (other) {
    return null
  }
  const key = event.key.toLowerCase()
  if (command) {
    return event.shiftKey ? null : key === "k" ? "jump" : key === "enter" ? "launch" : null
  }
  const page = lookup(pageKeys, key)
  if (page) {
    return !event.shiftKey && hasPage(page) ? page : null
  }
  // Some keyboards need Shift for the slash or the question mark, so only letters insist on none.
  return event.shiftKey && /^[a-z]+$/.test(key) ? null : (lookup(single, key) ?? null)
}

const typed = "input, textarea, select, [contenteditable]:not([contenteditable=false]), [role=textbox]"
const covering = ":is([role=dialog], [role=alertdialog], [role=menu]):not([data-closed])"

/** Whether the key belongs to something else: a field, or a sheet or menu that is open. */
export const keyIsTaken = (target: EventTarget | null, page: Document): boolean =>
  (isElement(target) && target.closest(typed) !== null) ||
  page.querySelector(covering) !== null ||
  page.body.inert

/** Return joins the selected server, except on a button or link that has a use for it. */
export const returnIsTaken = (target: EventTarget | null): boolean =>
  isElement(target) &&
  target.closest("a, button, [tabindex]") !== null &&
  target.closest("[data-server-row]") === null

export const isMac = (platform: string): boolean => /mac/i.test(platform)

/** The keys as the page writes them: ⌘ on a Mac, Ctrl elsewhere. */
export const commandKey = (mac: boolean): string => (mac ? "⌘" : "Ctrl")
export const launchKeys = (mac: boolean): string => (mac ? "⌘↩" : "Ctrl ↩")

export interface ShortcutRow {
  readonly title: string
  readonly keys: ReadonlyArray<string>
}

export function shortcutRows(mac: boolean): Array<ShortcutRow> {
  const command = commandKey(mac)
  return [
    ...pages.map((page) => ({ title: pageLabels[page], keys: [pageKey(page)] })),
    { title: "Settings", keys: [","] },
    { title: "Jump to…", keys: [command, "K"] },
    { title: "Launch", keys: [command, "↩"] },
    { title: "Find", keys: ["/"] },
    { title: "Refresh servers", keys: ["R"] },
    { title: "Join the selected server", keys: ["↩"] },
    { title: "Connect to address", keys: ["L"] },
    { title: "Add to Favorites", keys: ["F"] },
    { title: "Keyboard shortcuts", keys: ["?"] },
  ]
}
