import { keyFromSdl } from "./bindings.ts"

// The game's key for a key pressed in the page. The game hears keys through SDL's browser part, which goes by the
// number the browser gives a key in the player's layout and only then by its place. This table is SDL's (2.32.8,
// SDL_emscriptenevents.c), so a key set here is the key the game hears.

/** What the rules need of a KeyboardEvent. */
export interface PageKey {
  readonly code: string
  readonly keyCode: number
  readonly location: number
}

const scan = (place: number): number => (1 << 30) + place
const keypad = { one: 89, zero: 98, period: 99, divide: 84, multiply: 85, minus: 86, plus: 87, enter: 88 }
const insert = 73
const [home, pageUp, end, pageDown, right, left, down, up] = [74, 75, 77, 78, 79, 80, 81, 82]
const [capsLock, firstFunction, pause, numLock] = [57, 58, 72, 83]
const [control, shift, alt, command] = [224, 225, 226, 227]

/** SDL’s symbols that are one after another: the first browser number, the last one, and the first symbol. */
const runs: ReadonlyArray<readonly [number, number, number]> = [
  [48, 57, 48],
  [65, 90, 97],
  [97, 105, scan(keypad.one)],
  [112, 123, scan(firstFunction)],
  // F13 to F24. The game has names for the first three.
  [124, 135, scan(104)],
]

const symbols: ReadonlyMap<number, number> = new Map([
  ...runs.flatMap(([first, last, symbol]) =>
    Array.from({ length: last - first + 1 }, (_, index): [number, number] => [first + index, symbol + index])
  ),
  [8, 8],
  [9, 9],
  [12, scan(keypad.one + 4)],
  [13, 13],
  [16, scan(shift)],
  [17, scan(control)],
  [18, scan(alt)],
  [19, scan(pause)],
  [20, scan(capsLock)],
  [27, 27],
  [32, 32],
  [33, scan(pageUp)],
  [34, scan(pageDown)],
  [35, scan(end)],
  [36, scan(home)],
  [37, scan(left)],
  [38, scan(up)],
  [39, scan(right)],
  [40, scan(down)],
  [45, scan(insert)],
  [46, 127],
  [59, 59],
  [60, 92],
  [61, 61],
  [63, 45],
  [91, scan(command)],
  [96, scan(keypad.zero)],
  [106, scan(keypad.multiply)],
  [107, scan(keypad.plus)],
  [109, scan(keypad.minus)],
  [110, scan(keypad.period)],
  [111, scan(keypad.divide)],
  [144, scan(numLock)],
  [160, 96],
  [170, scan(keypad.multiply)],
  [171, 93],
  [173, 45],
  [186, 59],
  [187, 61],
  [188, 44],
  [189, 45],
  [190, 46],
  [191, 47],
  [192, 96],
  [219, 91],
  [220, 92],
  [221, 93],
  [222, 39],
])

/** Numbers SDL knows for keys that the game has no name for: the menu key, Scroll Lock, sound and phone keys. */
const nameless: ReadonlySet<number> = new Set([3, 6, 93, 145, 163, 174, 175, 176, 177, 179, 181, 182, 183])

/** The number keys of the keypad without Num Lock, by what the browser calls them then. */
const keypadSymbols: ReadonlyMap<number, number> = new Map([
  ...Array.from({ length: 9 }, (_, index): [number, number] => [49 + index, scan(keypad.one + index)]),
  [48, scan(keypad.zero)],
  [13, scan(keypad.enter)],
  [127, scan(keypad.period)],
  ...[end, down, pageDown, left, 0, right, home, up, pageUp].map((place, index): [number, number] => [
    scan(place),
    scan(keypad.one + index),
  ]),
  [scan(insert), scan(keypad.zero)],
])

/** A key by its place on a US keyboard, for one whose number says nothing. */
const places: ReadonlyMap<string, number> = new Map<string, number>([
  ...Array.from("abcdefghijklmnopqrstuvwxyz", (letter): [string, number] => [
    `Key${letter.toUpperCase()}`,
    letter.charCodeAt(0),
  ]),
  ...Array.from("0123456789", (digit): [string, number] => [`Digit${digit}`, digit.charCodeAt(0)]),
  ...Array.from({ length: 9 }, (_, index): [string, number] => [
    `Numpad${index + 1}`,
    scan(keypad.one + index),
  ]),
  ...Array.from({ length: 12 }, (_, index): [string, number] => [
    `F${index + 1}`,
    scan(firstFunction + index),
  ]),
  ...Array.from({ length: 3 }, (_, index): [string, number] => [`F${index + 13}`, scan(104 + index)]),
  ["Escape", 27],
  ["Minus", 45],
  ["Equal", 61],
  ["Backspace", 8],
  ["Tab", 9],
  ["BracketLeft", 91],
  ["BracketRight", 93],
  ["Enter", 13],
  ["Semicolon", 59],
  ["Quote", 39],
  ["Backquote", 96],
  ["Backslash", 92],
  ["Comma", 44],
  ["Period", 46],
  ["Slash", 47],
  ["Space", 32],
  ["ControlLeft", scan(control)],
  ["ControlRight", scan(control)],
  ["ShiftLeft", scan(shift)],
  ["ShiftRight", scan(shift)],
  ["AltLeft", scan(alt)],
  ["AltRight", scan(alt)],
  ["MetaLeft", scan(command)],
  ["MetaRight", scan(command)],
  ["CapsLock", scan(capsLock)],
  ["Pause", scan(pause)],
  ["Numpad0", scan(keypad.zero)],
  ["NumpadDecimal", scan(keypad.period)],
  ["NumpadMultiply", scan(keypad.multiply)],
  ["NumpadSubtract", scan(keypad.minus)],
  ["NumpadAdd", scan(keypad.plus)],
  ["NumpadDivide", scan(keypad.divide)],
  ["NumpadEnter", scan(keypad.enter)],
  ["NumpadEqual", scan(103)],
  ["NumLock", scan(numLock)],
  ["Home", scan(home)],
  ["End", scan(end)],
  ["PageUp", scan(pageUp)],
  ["PageDown", scan(pageDown)],
  ["Insert", scan(insert)],
  ["Delete", 127],
  ["ArrowUp", scan(up)],
  ["ArrowDown", scan(down)],
  ["ArrowLeft", scan(left)],
  ["ArrowRight", scan(right)],
])

/** The game's key for a KeyboardEvent, or null for a key the game cannot hear. */
export function keyFromEvent({ code, keyCode, location }: PageKey): number | null {
  // SDL drops a key without a place, such as one from a screen keyboard.
  if (code === "" || code === "Unidentified" || nameless.has(keyCode)) {
    return null
  }
  const symbol = symbols.get(keyCode)
  if (symbol === undefined) {
    return keyFromSdl(places.get(code) ?? 0)
  }
  return keyFromSdl((location === 3 ? keypadSymbols.get(symbol) : undefined) ?? symbol)
}
