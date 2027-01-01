import { lookup } from "../core/lookup.ts"
import { keyFromEvent } from "../core/page-keys.ts"
import { isSystemKey } from "./configs-binds.ts"

// The player's keyboard as the page draws it. A page is not told which one it is, so shape, size and layout start as a
// guess, and keys the player pressed to check are drawn as the browser reported them.

export const shapes = ["ansi", "iso", "jis"] as const
export const sizes = ["full", "tkl", "75", "65", "60"] as const
export const layouts = ["ABC", "British", "German", "French", "Spanish", "Nordic"] as const
export type KeyboardShape = (typeof shapes)[number]
export type KeyboardSize = (typeof sizes)[number]
export type KeyboardLayout = (typeof layouts)[number]

export interface Keyboard {
  readonly shape: KeyboardShape
  readonly size: KeyboardSize
  readonly layout: KeyboardLayout
  readonly mac: boolean
  /** What pressed keys were, by their place. */
  readonly pressed: Readonly<Record<string, { readonly key: number | null; readonly label: string | null }>>
}

export interface Cap {
  /** The browser's name for the place, or a name of our own for a key it never reports. */
  readonly code: string
  readonly label: string
  /** The width in quarters of a letter key. */
  readonly width: number
  /** The game's key, or null when the game cannot get this one. */
  readonly key: number | null
  /** The player's layout has another letter here, and what the game hears is known once it is pressed. */
  readonly unsure: boolean
  readonly shape: "plain" | "return" | "tall" | "gap"
}

export interface CapRow {
  readonly low: boolean
  readonly caps: ReadonlyArray<Cap | readonly [Cap, Cap]>
}

type Place = readonly [string, string, number]
const letters = (text: string): Array<Place> => [...text].map((letter) => [`Key${letter}`, letter, 4])
const digits: ReadonlyArray<Place> = [..."1234567890"].map((digit) => [`Digit${digit}`, digit, 4])

const swapped: Readonly<Record<KeyboardLayout, ReadonlyArray<readonly [string, string]>>> = {
  ABC: [],
  British: [],
  Spanish: [],
  Nordic: [],
  German: [
    ["KeyY", "KeyZ"],
    ["KeyZ", "KeyY"],
  ],
  French: [
    ["KeyQ", "KeyA"],
    ["KeyA", "KeyQ"],
    ["KeyW", "KeyZ"],
    ["KeyZ", "KeyW"],
    ["Semicolon", "KeyM"],
  ],
}
const printed: Readonly<Record<KeyboardLayout, ReadonlyArray<readonly [string, string]>>> = {
  ABC: [],
  British: [],
  German: [
    ["Minus", "ß"],
    ["Equal", "´"],
    ["BracketLeft", "Ü"],
    ["BracketRight", "+"],
    ["Semicolon", "Ö"],
    ["Quote", "Ä"],
    ["Backslash", "#"],
    ["Slash", "-"],
  ],
  French: [
    ["Minus", ")"],
    ["Equal", "="],
    ["BracketLeft", "^"],
    ["BracketRight", "$"],
    ["Quote", "Ù"],
    ["Backslash", "*"],
    ["KeyM", ","],
    ["Comma", ";"],
    ["Period", ":"],
    ["Slash", "!"],
  ],
  Spanish: [
    ["Minus", "'"],
    ["Equal", "¡"],
    ["BracketLeft", "`"],
    ["BracketRight", "+"],
    ["Semicolon", "Ñ"],
    ["Quote", "´"],
    ["Backslash", "Ç"],
    ["Slash", "-"],
  ],
  Nordic: [
    ["Minus", "+"],
    ["Equal", "´"],
    ["BracketLeft", "Å"],
    ["BracketRight", "¨"],
    ["Semicolon", "Ö"],
    ["Quote", "Ä"],
    ["Backslash", "'"],
    ["Slash", "-"],
  ],
}
const japanese: ReadonlyArray<readonly [string, string]> = [
  ["Equal", "^"],
  ["BracketLeft", "@"],
  ["BracketRight", "["],
  ["Quote", ":"],
  ["Backslash", "]"],
]

const never = new Set(["Fn", "Touch", "PrintScreen", "ScrollLock", "ContextMenu"])

function cap(
  [code, text, width]: Place,
  { layout, shape, pressed }: Keyboard,
  look: Cap["shape"] = "plain"
): Cap {
  const seen = pressed[code]
  if (seen) {
    return { code, label: seen.label?.trim() || text, width, key: seen.key, unsure: false, shape: look }
  }
  const other = swapped[layout].find(([place]) => place === code)?.[1]
  const own = [...printed[layout], ...(shape === "jis" ? japanese : [])].find(
    ([place]) => place === code
  )?.[1]
  const key = never.has(code) ? null : keyFromEvent({ code: other ?? code, keyCode: 0, location: 0 })
  return {
    code,
    width,
    shape: look,
    unsure: own !== undefined,
    label: own ?? (other ? other.slice(3) : text),
    key: key !== null && isSystemKey(key) ? null : key,
  }
}

/** The rows of the drawing. Every row of the main block is 58 quarters wide, 14 and a half letter keys. */
export function keyboardRows(keyboard: Keyboard): Array<CapRow> {
  const { shape, size, mac } = keyboard
  const [iso, jis] = [shape === "iso", shape === "jis"]
  const draw = (places: ReadonlyArray<Place>) => places.map((place) => cap(place, keyboard))
  const modifiers = mac
    ? { control: "⌃", alt: "⌥", system: "⌘" }
    : { control: "Ctrl", alt: "Alt", system: "Win" }
  // Beside the left Shift an Apple keyboard has the key that other makers put left of 1.
  const [corner, beside]: ReadonlyArray<Place> = mac
    ? [
        ["IntlBackslash", "§", 4],
        ["Backquote", "`", 4],
      ]
    : [
        ["Backquote", "`", 4],
        ["IntlBackslash", "\\", 4],
      ]
  const back: Place = ["Backspace", mac ? "delete" : "⌫", jis ? 4 : 6]
  const enter = (place: Place) => cap(place, keyboard, "return")
  const compact = size === "75" || size === "65"

  const top: Array<Place> = [
    ["Escape", "esc", 6],
    ...Array.from({ length: 12 }, (_, index): Place => [`F${index + 1}`, `F${index + 1}`, 4]),
    ["Touch", "", 4],
  ]
  const numbers: Array<Place> = jis
    ? [
        ["Digit1", "1", 6],
        ...digits.slice(1),
        ["Minus", "-", 4],
        ["Equal", "=", 4],
        ["IntlYen", "¥", 4],
        back,
      ]
    : [iso ? corner : ["Backquote", "`", 4], ...digits, ["Minus", "-", 4], ["Equal", "=", 4], back]
  const upper: Array<Place> = [
    ["Tab", "tab", 6],
    ...letters("QWERTYUIOP"),
    ["BracketLeft", "[", 4],
    ["BracketRight", "]", 4],
  ]
  const home: Array<Place> = [
    ["CapsLock", "caps", 7],
    ...letters("ASDFGHJKL"),
    ["Semicolon", ";", 4],
    ["Quote", "'", 4],
  ]
  const lower: Array<Place> = [
    ...letters("ZXCVBNM"),
    ["Comma", ",", 4],
    ["Period", ".", 4],
    ["Slash", "/", 4],
  ]
  const arrows: readonly [Cap, Cap] = [
    cap(["ArrowUp", "↑", 4], keyboard),
    cap(["ArrowDown", "↓", 4], keyboard),
  ]

  const main: Array<CapRow["caps"]> = [
    draw(top),
    draw(numbers),
    iso || jis ? [...draw(upper), enter(["Enter", "↩", 4])] : draw([...upper, ["Backslash", "\\", 4]]),
    draw(iso || jis ? [...home, ["Backslash", "\\", 4]] : [...home, ["Enter", "return", 7]]),
    draw(
      jis
        ? [["ShiftLeft", "shift", 7], ...lower, ["IntlRo", "_", 4], ["ShiftRight", "shift", 7]]
        : iso
          ? [["ShiftLeft", "shift", 5], beside, ...lower, ["ShiftRight", "shift", 9]]
          : [["ShiftLeft", "shift", 9], ...lower, ["ShiftRight", "shift", 9]]
    ),
    compact
      ? [
          ...draw([
            ["Fn", "fn", 4],
            ["ControlLeft", modifiers.control, 4],
            ["AltLeft", modifiers.alt, 4],
            ["MetaLeft", modifiers.system, 5],
            ["Space", "", 20],
            ["MetaRight", modifiers.system, 5],
            ["AltRight", modifiers.alt, 4],
            ["ArrowLeft", "←", 4],
          ]),
          arrows,
          ...draw([["ArrowRight", "→", 4]]),
        ]
      : draw([
          ["ControlLeft", modifiers.control, 6],
          ["MetaLeft", modifiers.system, 5],
          ["AltLeft", modifiers.alt, 5],
          ["Space", "", 26],
          ["AltRight", modifiers.alt, 5],
          ["MetaRight", modifiers.system, 5],
          ["ControlRight", modifiers.control, 6],
        ]),
  ]
  const sides = size === "full" || size === "tkl" ? sideRows(keyboard, size === "full") : []
  // Below a tall Return the row ends where its narrow half stands.
  const rest: Cap = { code: "gap", label: "", width: 3, key: null, unsure: false, shape: "gap" }
  const rows = main.map((caps, index) => ({
    low: index === 0,
    caps: [...caps, ...((iso || jis) && index === 3 ? [rest] : []), ...(sides[index] ?? [])],
  }))
  return size === "65" || size === "60" ? rows.slice(1) : rows
}

const num = (code: string, text: string, width = 4): Place => [`Numpad${code}`, text, width]

function sideRows(keyboard: Keyboard, pad: boolean): Array<Array<Cap>> {
  let gaps = 0
  const gap = (width: number): Cap => ({
    code: `gap${++gaps}`,
    label: "",
    width,
    key: null,
    unsure: false,
    shape: "gap",
  })
  const draw = (...places: Array<Place>) => places.map((place) => cap(place, keyboard))
  const tall = (place: Place) => cap(place, keyboard, "tall")

  const nav = [
    draw(["PrintScreen", "prt", 4], ["ScrollLock", "scr", 4], ["Pause", "pau", 4]),
    draw(["Insert", "ins", 4], ["Home", "hm", 4], ["PageUp", "pg↑", 4]),
    draw(["Delete", "del", 4], ["End", "end", 4], ["PageDown", "pg↓", 4]),
    [gap(12)],
    [gap(4), ...draw(["ArrowUp", "↑", 4]), gap(4)],
    draw(["ArrowLeft", "←", 4], ["ArrowDown", "↓", 4], ["ArrowRight", "→", 4]),
  ]
  const numbers = [
    [gap(16)],
    draw(["NumLock", "num", 4], num("Divide", "/"), num("Multiply", "*"), num("Subtract", "-")),
    [...draw(num("7", "7"), num("8", "8"), num("9", "9")), tall(num("Add", "+"))],
    [...draw(num("4", "4"), num("5", "5"), num("6", "6")), gap(4)],
    [...draw(num("1", "1"), num("2", "2"), num("3", "3")), tall(num("Enter", "↩"))],
    [...draw(num("0", "0", 8), num("Decimal", ".")), gap(4)],
  ]
  return nav.map((caps, index) => [gap(1), ...caps, ...(pad ? [gap(1), ...numbers[index]] : [])])
}

export const rowWidth = ({ caps }: CapRow): number =>
  caps.reduce((sum, item) => sum + ("code" in item ? item.width : item[0].width), 0)

const layoutByLanguage = {
  de: "German",
  fr: "French",
  es: "Spanish",
  sv: "Nordic",
  fi: "Nordic",
  da: "Nordic",
  nb: "Nordic",
  no: "Nordic",
  "en-gb": "British",
} as const satisfies Readonly<Record<string, KeyboardLayout>>

/** A first guess, from the layout where the browser tells it and from the language where it does not. */
export function guessKeyboard(
  map: ReadonlyMap<string, string> | null,
  language: string,
  mac: boolean
): Keyboard {
  const tag = language.toLowerCase()
  const said =
    map &&
    (map.get("KeyQ") === "a"
      ? "French"
      : map.get("KeyY") === "z"
        ? "German"
        : map.get("Semicolon") === "ñ"
          ? "Spanish"
          : /^[öæø]$/.test(map.get("Semicolon") ?? "")
            ? "Nordic"
            : null)
  const layout =
    said ??
    (map && tag !== "en-gb"
      ? "ABC"
      : (lookup(layoutByLanguage, tag) ?? lookup(layoutByLanguage, tag.split("-")[0] ?? "") ?? "ABC"))
  const shape = tag.startsWith("ja") ? "jis" : map?.has("IntlBackslash") || layout !== "ABC" ? "iso" : "ansi"
  return { shape, size: mac ? "75" : "full", layout, mac, pressed: {} }
}

/** A drawing with one more key the player pressed. A key that only some keyboards have settles the shape. */
export function withPress(
  keyboard: Keyboard,
  code: string,
  key: number | null,
  label: string | null
): Keyboard {
  const shape =
    code === "IntlBackslash" ? "iso" : code === "IntlYen" || code === "IntlRo" ? "jis" : keyboard.shape
  return { ...keyboard, shape, pressed: { ...keyboard.pressed, [code]: { key, label } } }
}

const isRecord = (value: unknown): value is Record<string, unknown> =>
  typeof value === "object" && value !== null

/** The keyboard the page kept, or null when it kept none that can be read. */
export function readKeyboard(text: string | null): Keyboard | null {
  try {
    const value: unknown = JSON.parse(text ?? "null")
    if (!isRecord(value)) {
      return null
    }
    const shape = shapes.find((known) => known === value.shape)
    const size = sizes.find((known) => known === value.size)
    const layout = layouts.find((known) => known === value.layout)
    if (!shape || !size || !layout || typeof value.mac !== "boolean") {
      return null
    }
    const pressed = Object.entries(isRecord(value.pressed) ? value.pressed : {}).flatMap(([code, seen]) => {
      if (!isRecord(seen) || !/^\w{1,20}$/.test(code)) {
        return []
      }
      const key =
        typeof seen.key === "number" && Number.isInteger(seen.key) && seen.key > 0 && seen.key < 256
          ? seen.key
          : null
      return [[code, { key, label: typeof seen.label === "string" ? seen.label.slice(0, 2) : null }] as const]
    })
    return { shape, size, layout, mac: value.mac, pressed: Object.fromEntries(pressed) }
  } catch {
    return null
  }
}
