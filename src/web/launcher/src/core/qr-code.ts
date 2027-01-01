// Draws a short text as a QR code, from the standard's published description (ISO/IEC 18004): bytes only, medium
// error correction, sizes 1 to 6. That holds 106 bytes, and Steam's address to scan has about 45.
import { utf8Bytes } from "./bytes.ts"

export interface QrCode {
  readonly size: number
  /** Row by row, true for a dark square. The four light ones around it are the picture's to leave. */
  readonly dark: ReadonlyArray<boolean>
}

/** For each size: bytes for error correction in a block, and the data bytes of each block. */
const shapes = [
  { correction: 10, blocks: [16] },
  { correction: 16, blocks: [28] },
  { correction: 26, blocks: [44] },
  { correction: 18, blocks: [32, 32] },
  { correction: 24, blocks: [43, 43] },
  { correction: 16, blocks: [27, 27, 27, 27] },
] as const

const powers = new Uint8Array(255)
const logs = new Uint8Array(256)
for (let index = 0, value = 1; index < 255; index++) {
  powers[index] = value
  logs[value] = index
  value = (value << 1) ^ (value & 128 ? 0x1_1d : 0)
}
const times = (left: number, right: number): number =>
  left && right ? powers[(logs[left] + logs[right]) % 255] : 0

function correction(data: ReadonlyArray<number>, count: number): Array<number> {
  let divisor = [1]
  for (let index = 0; index < count; index++) {
    divisor = [...divisor, 0].map((value, at) => value ^ (at ? times(divisor[at - 1], powers[index]) : 0))
  }
  const rest = [...data, ...Array.from({ length: count }, () => 0)]
  for (let at = 0; at < data.length; at++) {
    const factor = rest[at]
    divisor.forEach((value, index) => {
      rest[at + index] ^= times(value, factor)
    })
  }
  return rest.slice(data.length)
}

/** The data with its length in front, filled up, cut into blocks and woven together with their corrections. */
function codewords(text: Uint8Array, { correction: count, blocks }: (typeof shapes)[number]): Array<number> {
  const room = blocks.reduce((sum: number, size) => sum + size, 0)
  // Four bits "bytes", eight bits of length, the bytes, and four bits of end: always whole bytes together.
  const nibbles = [
    4,
    text.length >> 4,
    text.length & 15,
    ...Array.from(text).flatMap((byte) => [byte >> 4, byte & 15]),
    0,
  ]
  const data = Array.from(
    { length: nibbles.length / 2 },
    (_, at) => nibbles[at * 2] * 16 + nibbles[at * 2 + 1]
  )
  for (let fill = 0xec; data.length < room; fill ^= 0xec ^ 0x11) {
    data.push(fill)
  }
  let from = 0
  const parts = blocks.map((size) => data.slice(from, (from += size)))
  const corrections = parts.map((part) => correction(part, count))
  const woven = (rows: ReadonlyArray<Array<number>>): Array<number> =>
    rows[0].flatMap((_, column) => rows.map((row) => row[column]))
  return [...woven(parts), ...woven(corrections)]
}

const masks: ReadonlyArray<(row: number, column: number) => boolean> = [
  (row, column) => (row + column) % 2 === 0,
  (row) => row % 2 === 0,
  (_, column) => column % 3 === 0,
  (row, column) => (row + column) % 3 === 0,
  (row, column) => (Math.floor(row / 2) + Math.floor(column / 3)) % 2 === 0,
  (row, column) => ((row * column) % 2) + ((row * column) % 3) === 0,
  (row, column) => (((row * column) % 2) + ((row * column) % 3)) % 2 === 0,
  (row, column) => (((row + column) % 2) + ((row * column) % 3)) % 2 === 0,
]

class Grid {
  readonly size: number
  readonly dark: Array<boolean>
  readonly #fixed: Array<boolean>

  constructor(version: number) {
    this.size = 17 + version * 4
    this.dark = Array.from({ length: this.size ** 2 }, () => false)
    this.#fixed = this.dark.slice()
    const last = this.size - 1
    for (let at = 0; at < this.size; at++) {
      this.#set(6, at, at % 2 === 0)
      this.#set(at, 6, at % 2 === 0)
    }
    for (const [row, column] of [
      [3, 3],
      [3, last - 3],
      [last - 3, 3],
    ] as const) {
      this.#rings(row, column, 4, 2)
    }
    if (version > 1) {
      this.#rings(last - 6, last - 6, 2, 1)
    }
    this.format(0)
  }

  #set(row: number, column: number, dark: boolean): void {
    if (row < 0 || column < 0 || row >= this.size || column >= this.size) {
      return
    }
    this.dark[row * this.size + column] = dark
    this.#fixed[row * this.size + column] = true
  }

  /** A square of rings around a middle. The ring at `light` is light, and so is one outside at 4. */
  #rings(row: number, column: number, reach: number, light: number): void {
    for (let down = -reach; down <= reach; down++) {
      for (let across = -reach; across <= reach; across++) {
        const ring = Math.max(Math.abs(down), Math.abs(across))
        this.#set(row + down, column + across, ring !== light && ring !== 4)
      }
    }
  }

  /** Which mask is used, twice, with its own correction. Medium correction is written as 0. */
  format(mask: number): void {
    let rest = mask
    for (let index = 0; index < 10; index++) {
      rest = (rest << 1) ^ ((rest >> 9) * 0x5_37)
    }
    const bits = ((mask << 10) | rest) ^ 0x54_12
    const last = this.size - 1
    for (let index = 0; index < 15; index++) {
      const dark = ((bits >> index) & 1) === 1
      if (index < 8) {
        this.#set(8, last - index, dark)
      } else {
        this.#set(last - 14 + index, 8, dark)
      }
      if (index < 6) {
        this.#set(index, 8, dark)
      } else if (index < 8) {
        this.#set(index + 1, 8, dark)
      } else if (index === 8) {
        this.#set(8, 7, dark)
      } else {
        this.#set(8, 14 - index, dark)
      }
    }
    this.#set(last - 7, 8, true)
  }

  /** The bits go up and down in pairs of columns from the right, past everything that is fixed. */
  fill(words: ReadonlyArray<number>): void {
    let bit = 0
    for (let right = this.size - 1; right > 0; right -= 2) {
      if (right === 6) {
        right = 5
      }
      for (let step = 0; step < this.size; step++) {
        for (const column of [right, right - 1]) {
          const row = ((right + 1) & 2) === 0 ? this.size - 1 - step : step
          const at = row * this.size + column
          if (this.#fixed[at]) {
            continue
          }
          this.dark[at] = (((words[bit >> 3] ?? 0) >> (7 - (bit & 7))) & 1) === 1
          bit++
        }
      }
    }
  }

  mask(which: number): void {
    this.dark.forEach((dark, at) => {
      if (!this.#fixed[at] && masks[which](Math.floor(at / this.size), at % this.size)) {
        this.dark[at] = !dark
      }
    })
  }

  /** How hard the pattern is to read. The mask with the least is used. */
  trouble(): number {
    const { size, dark } = this
    const lines = Array.from({ length: size }, (_, line) => [
      dark
        .slice(line * size, (line + 1) * size)
        .map(Number)
        .join(""),
      Array.from({ length: size }, (_, at) => Number(dark[at * size + line])).join(""),
    ]).flat()
    let sum = 0
    for (const line of lines) {
      for (const [run] of line.matchAll(/0{5,}|1{5,}/g)) {
        sum += run.length - 2
      }
      sum += 40 * [...line.matchAll(/(?=10111010000|00001011101)/g)].length
    }
    for (let row = 0; row + 1 < size; row++) {
      for (let column = 0; column + 1 < size; column++) {
        const at = row * size + column
        if (dark[at] === dark[at + 1] && dark[at] === dark[at + size] && dark[at] === dark[at + size + 1]) {
          sum += 3
        }
      }
    }
    const share = dark.filter(Boolean).length / dark.length
    return sum + 10 * Math.floor(Math.abs(share * 100 - 50) / 5)
  }
}

export function qrCode(text: string): QrCode {
  const bytes = utf8Bytes(text)
  const version =
    shapes.findIndex(
      ({ blocks }) => blocks.reduce((sum: number, size) => sum + size, 0) >= bytes.length + 2
    ) + 1
  if (version === 0) {
    throw new RangeError("Too long for this code")
  }
  const words = codewords(bytes, shapes[version - 1])
  const grids = masks.map((_, which) => {
    const grid = new Grid(version)
    grid.fill(words)
    grid.mask(which)
    grid.format(which)
    return grid
  })
  const [best] = grids.toSorted((left, right) => left.trouble() - right.trouble())
  return { size: best.size, dark: best.dark }
}
