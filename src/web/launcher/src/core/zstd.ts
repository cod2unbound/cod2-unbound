// Unpacks one Zstandard frame whose size is known, as Steam packs newer pieces. Written from the format's published
// description (RFC 8878). Browsers have no unpacker of their own for it. The result is its own window.
import { PackedError } from "./lzma.ts"

const highest = (value: number): number => 31 - Math.clz32(value)
const broken = (what: string): PackedError => new PackedError(`The packed bytes are damaged: ${what}`)

/** Numbers of up to 25 bits at any bit of the bytes. What lies outside reads as zeros, as the format wants. */
function bitsAt(bytes: Uint8Array, start: number, at: number, count: number): number {
  if (count === 0) {
    return 0
  }
  if (at < 0) {
    const missing = -at
    return missing >= count ? 0 : bitsAt(bytes, start, 0, count - missing) << missing
  }
  const first = start + (at >> 3)
  const word =
    (bytes[first] ?? 0) |
    ((bytes[first + 1] ?? 0) << 8) |
    ((bytes[first + 2] ?? 0) << 16) |
    ((bytes[first + 3] ?? 0) << 24)
  return (word >>> (at & 7)) & ((1 << count) - 1)
}

/** Bits that are read from the end to the start, below a mark in the last byte. */
class BackwardBits {
  readonly bytes: Uint8Array
  readonly start: number
  left: number

  constructor(bytes: Uint8Array, start: number, end: number) {
    const last = end > start ? bytes[end - 1] : 0
    if (last === 0) {
      throw broken("no mark")
    }
    this.bytes = bytes
    this.start = start
    this.left = (end - start - 1) * 8 + highest(last)
  }

  read(count: number): number {
    this.left -= count
    return bitsAt(this.bytes, this.start, this.left, count)
  }
}

interface StateTable {
  readonly bits: number
  readonly symbols: Uint8Array
  readonly counts: Uint8Array
  readonly bases: Uint16Array
}

function stateTable(chances: ReadonlyArray<number>, bits: number): StateTable {
  const size = 1 << bits
  const symbols = new Uint8Array(size)
  const counts = new Uint8Array(size)
  const bases = new Uint16Array(size)
  const next = new Uint16Array(chances.length)
  let high = size
  chances.forEach((chance, symbol) => {
    if (chance === -1) {
      symbols[--high] = symbol
      next[symbol] = 1
    }
  })
  const step = (size >> 1) + (size >> 3) + 3
  let at = 0
  chances.forEach((chance, symbol) => {
    if (chance <= 0) {
      return
    }
    next[symbol] = chance
    for (let index = 0; index < chance; index++) {
      symbols[at] = symbol
      do {
        at = (at + step) & (size - 1)
      } while (at >= high)
    }
  })
  if (at !== 0) {
    throw broken("a table")
  }
  for (let index = 0; index < size; index++) {
    const state = next[symbols[index]]++
    const count = bits - highest(state)
    counts[index] = count
    bases[index] = (state << count) - size
  }
  return { bits, symbols, counts, bases }
}

/** Reads how often each symbol comes. Returns the table and where the bytes after it start. */
function readTable(
  bytes: Uint8Array,
  start: number,
  end: number,
  most: number,
  mostBits: number
): { table: StateTable; next: number } {
  let at = 0
  const read = (count: number): number => {
    const value = bitsAt(bytes, start, at, count)
    at += count
    return value
  }
  const bits = read(4) + 5
  if (bits > mostBits) {
    throw broken("a table is too large")
  }
  let remaining = 1 << bits
  const chances: Array<number> = []
  while (remaining > 0 && chances.length <= most) {
    const width = highest(remaining + 1) + 1
    let value = read(width)
    const low = (1 << (width - 1)) - 1
    const threshold = (1 << width) - 1 - (remaining + 1)
    if ((value & low) < threshold) {
      at--
      value &= low
    } else if (value > low) {
      value -= threshold
    }
    const chance = value - 1
    remaining -= Math.abs(chance)
    chances.push(chance)
    if (chance === 0) {
      let repeat: number
      do {
        repeat = read(2)
        for (let index = 0; index < repeat; index++) {
          chances.push(0)
        }
      } while (repeat === 3 && chances.length <= most)
    }
  }
  const next = start + Math.ceil(at / 8)
  if (remaining !== 0 || chances.length > most + 1 || next > end) {
    throw broken("a table")
  }
  return { table: stateTable(chances, bits), next }
}

interface LiteralTable {
  readonly bits: number
  readonly symbols: Uint8Array
  readonly counts: Uint8Array
}

function literalTable(bytes: Uint8Array, start: number, end: number): { table: LiteralTable; next: number } {
  const head = bytes[start]
  const weights: Array<number> = []
  let next: number
  if (head >= 128) {
    const count = head - 127
    next = start + 1 + Math.ceil(count / 2)
    if (next > end) {
      throw broken("the literals’ table")
    }
    for (let index = 0; index < count; index++) {
      const pair = bytes[start + 1 + (index >> 1)]
      weights.push(index % 2 ? pair & 15 : pair >> 4)
    }
  } else {
    next = start + 1 + head
    if (next > end) {
      throw broken("the literals’ table")
    }
    const { table, next: stream } = readTable(bytes, start + 1, next, 255, 6)
    const bits = new BackwardBits(bytes, stream, next)
    let one = bits.read(table.bits)
    let two = bits.read(table.bits)
    // The two take turns. When the bits run out in the middle, the other one still holds a last symbol.
    for (;;) {
      weights.push(table.symbols[one])
      one = table.bases[one] + bits.read(table.counts[one])
      if (bits.left < 0) {
        weights.push(table.symbols[two])
        break
      }
      weights.push(table.symbols[two])
      two = table.bases[two] + bits.read(table.counts[two])
      if (bits.left < 0) {
        weights.push(table.symbols[one])
        break
      }
      if (weights.length > 255) {
        throw broken("the literals’ table")
      }
    }
  }
  if (weights.length > 255) {
    throw broken("the literals’ table")
  }
  const sum = weights.reduce((total, weight) => total + (weight ? 1 << (weight - 1) : 0), 0)
  if (sum === 0) {
    throw broken("the literals’ table")
  }
  const bits = highest(sum) + 1
  const rest = (1 << bits) - sum
  if (bits > 11 || (rest & (rest - 1)) !== 0) {
    throw broken("the literals’ table")
  }
  weights.push(highest(rest) + 1)
  const symbols = new Uint8Array(1 << bits)
  const counts = new Uint8Array(1 << bits)
  let at = 0
  // The longest codes stand first.
  for (let weight = 1; weight <= bits; weight++) {
    weights.forEach((own, symbol) => {
      if (own !== weight) {
        return
      }
      symbols.fill(symbol, at, at + (1 << (weight - 1)))
      counts.fill(bits + 1 - weight, at, at + (1 << (weight - 1)))
      at += 1 << (weight - 1)
    })
  }
  if (at !== 1 << bits) {
    throw broken("the literals’ table")
  }
  return { table: { bits, symbols, counts }, next }
}

function readLiterals(
  table: LiteralTable,
  bytes: Uint8Array,
  start: number,
  end: number,
  target: Uint8Array
): void {
  const { left, start: first } = new BackwardBits(bytes, start, end)
  let at = left
  for (let index = 0; index < target.length; index++) {
    const code = bitsAt(bytes, first, at - table.bits, table.bits)
    target[index] = table.symbols[code]!
    at -= table.counts[code]
  }
  if (at !== 0) {
    throw broken("the literals")
  }
}

const literalBases = [
  ...Array.from({ length: 16 }, (_, index) => index),
  16,
  18,
  20,
  22,
  24,
  28,
  32,
  40,
  48,
  64,
  128,
  256,
  512,
  1024,
  2048,
  4096,
  8192,
  16_384,
  32_768,
  65_536,
]
const literalBits = [
  ...Array.from({ length: 16 }, () => 0),
  1,
  1,
  1,
  1,
  2,
  2,
  3,
  3,
  4,
  6,
  7,
  8,
  9,
  10,
  11,
  12,
  13,
  14,
  15,
  16,
]
const matchBases = [
  ...Array.from({ length: 32 }, (_, index) => index + 3),
  35,
  37,
  39,
  41,
  43,
  47,
  51,
  59,
  67,
  83,
  99,
  131,
  259,
  515,
  1027,
  2051,
  4099,
  8195,
  16_387,
  32_771,
  65_539,
]
const matchBits = [
  ...Array.from({ length: 32 }, () => 0),
  1,
  1,
  1,
  1,
  2,
  2,
  3,
  3,
  4,
  4,
  5,
  7,
  8,
  9,
  10,
  11,
  12,
  13,
  14,
  15,
  16,
]

const usualLiterals = stateTable(
  [
    4, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 2, 1, 1, 1, 1, 1, -1, -1,
    -1, -1,
  ],
  6
)
const usualMatches = stateTable(
  [1, 4, 3, 2, 2, 2, 2, 2, 2, ...Array.from({ length: 37 }, () => 1), -1, -1, -1, -1, -1, -1, -1],
  6
)
const usualOffsets = stateTable(
  [1, 1, 1, 1, 1, 1, 2, 2, 2, ...Array.from({ length: 15 }, () => 1), -1, -1, -1, -1, -1],
  5
)

/** What one block leaves for the next. */
interface Kept {
  literals: LiteralTable | null
  literalLengths: StateTable | null
  offsets: StateTable | null
  matches: StateTable | null
  recent: [number, number, number]
}

class Unpacker {
  readonly #bytes: Uint8Array
  readonly #result: Uint8Array<ArrayBuffer>
  readonly #kept: Kept = {
    literals: null,
    literalLengths: null,
    offsets: null,
    matches: null,
    recent: [1, 4, 8],
  }
  #written = 0

  constructor(bytes: Uint8Array, size: number) {
    this.#bytes = bytes
    this.#result = new Uint8Array(size)
  }

  run(): Uint8Array<ArrayBuffer> {
    const bytes = this.#bytes
    const number = (at: number, count: number): number => {
      if (at + count > bytes.length) {
        throw broken("it ends too early")
      }
      let value = 0
      for (let index = count - 1; index >= 0; index--) {
        value = value * 256 + bytes[at + index]
      }
      return value
    }
    if (number(0, 4) !== 0xfd_2f_b5_28) {
      throw broken("the start")
    }
    const how = number(4, 1)
    const single = (how & 32) !== 0
    if ((how & 3) !== 0 || (how & 8) !== 0) {
      throw broken("it needs something else")
    }
    let at = 5 + (single ? 0 : 1)
    const width = [single ? 1 : 0, 2, 4, 8][how >> 6]
    if (width) {
      const size = number(at, width) + (width === 2 ? 256 : 0)
      if (size !== this.#result.length) {
        throw broken("its size")
      }
    }
    at += width
    for (let last = false; !last;) {
      const head = number(at, 3)
      last = (head & 1) !== 0
      const size = head >> 3
      at += 3
      switch ((head >> 1) & 3) {
        case 0:
          if (at + size > bytes.length) {
            throw broken("it ends too early")
          }
          this.#write(bytes.subarray(at, at + size))
          at += size
          break
        case 1:
          this.#room(size)
          this.#result.fill(number(at, 1), this.#written, this.#written + size)
          this.#written += size
          at += 1
          break
        case 2:
          if (at + size > bytes.length || size > 131_072) {
            throw broken("a block")
          }
          this.#block(at, at + size)
          at += size
          break
        default:
          throw broken("a block")
      }
    }
    if (this.#written !== this.#result.length) {
      throw broken("its size")
    }
    return this.#result
  }

  #room(size: number): void {
    if (size > this.#result.length - this.#written) {
      throw broken("its size")
    }
  }

  #write(part: Uint8Array): void {
    this.#room(part.length)
    this.#result.set(part, this.#written)
    this.#written += part.length
  }

  #block(start: number, end: number): void {
    const { literals, next } = this.#literals(start, end)
    this.#sequences(literals, next, end)
  }

  #literals(start: number, end: number): { literals: Uint8Array; next: number } {
    const bytes = this.#bytes
    const kind = bytes[start] & 3
    const form = (bytes[start] >> 2) & 3
    const field = (skip: number, count: number): number => bitsAt(bytes, start, skip, count)
    if (kind < 2) {
      const [head, size] = form === 1 ? [2, field(4, 12)] : form === 3 ? [3, field(4, 20)] : [1, field(3, 5)]
      const from = start + head
      const next = from + (kind === 0 ? size : 1)
      if (next > end || size > 131_072) {
        throw broken("the literals")
      }
      return {
        literals: kind === 0 ? bytes.subarray(from, next) : new Uint8Array(size).fill(bytes[from]),
        next,
      }
    }
    const width = [10, 10, 14, 18][form]
    const size = field(4, width)
    const packed = field(4 + width, width)
    let from = start + [3, 3, 4, 5][form]
    const next = from + packed
    if (next > end || size > 131_072) {
      throw broken("the literals")
    }
    if (kind === 2) {
      const read = literalTable(bytes, from, next)
      this.#kept.literals = read.table
      from = read.next
    }
    const table = this.#kept.literals
    if (!table) {
      throw broken("the literals’ table is missing")
    }
    const literals = new Uint8Array(size)
    if (form === 0) {
      readLiterals(table, bytes, from, next, literals)
    } else {
      const part = Math.ceil(size / 4)
      if (from + 6 > next || size < 6) {
        throw broken("the literals")
      }
      let stream = from + 6
      for (let index = 0; index < 4; index++) {
        const stop = index < 3 ? stream + bitsAt(bytes, from, index * 16, 16) : next
        if (stop > next) {
          throw broken("the literals")
        }
        readLiterals(
          table,
          bytes,
          stream,
          stop,
          literals.subarray(index * part, index < 3 ? (index + 1) * part : size)
        )
        stream = stop
      }
    }
    return { literals, next }
  }

  #sequences(literals: Uint8Array, start: number, end: number): void {
    const bytes = this.#bytes
    const kept = this.#kept
    if (start >= end) {
      throw broken("the sequences")
    }
    let at = start
    let count = bytes[at++]
    if (count === 255) {
      count = bitsAt(bytes, at, 0, 16) + 0x7f_00
      at += 2
    } else if (count >= 128) {
      count = ((count - 128) << 8) + bytes[at++]
    }
    if (count === 0) {
      if (at !== end) {
        throw broken("the sequences")
      }
      this.#write(literals)
      return
    }
    const modes = bytes[at++]
    if (modes & 3) {
      throw broken("the sequences")
    }
    const choose = (
      mode: number,
      usual: StateTable,
      before: StateTable | null,
      most: number,
      mostBits: number
    ): StateTable => {
      if (mode === 0) {
        return usual
      }
      if (mode === 1) {
        const symbol = bytes[at++]
        if (symbol > most) {
          throw broken("a table")
        }
        return {
          bits: 0,
          symbols: Uint8Array.of(symbol),
          counts: new Uint8Array(1),
          bases: new Uint16Array(1),
        }
      }
      if (mode === 2) {
        const read = readTable(bytes, at, end, most, mostBits)
        at = read.next
        return read.table
      }
      if (!before) {
        throw broken("a table is missing")
      }
      return before
    }
    const lengths = (kept.literalLengths = choose(modes >> 6, usualLiterals, kept.literalLengths, 35, 9))
    const offsets = (kept.offsets = choose((modes >> 4) & 3, usualOffsets, kept.offsets, 31, 8))
    const matches = (kept.matches = choose((modes >> 2) & 3, usualMatches, kept.matches, 52, 9))
    const bits = new BackwardBits(bytes, at, end)
    let lengthState = bits.read(lengths.bits)
    let offsetState = bits.read(offsets.bits)
    let matchState = bits.read(matches.bits)
    const result = this.#result
    let used = 0
    for (let index = 0; index < count; index++) {
      const lengthCode = lengths.symbols[lengthState]
      const offsetCode = offsets.symbols[offsetState]
      const matchCode = matches.symbols[matchState]
      // A piece holds a megabyte at most, so an offset can't need more.
      if (offsetCode > 25) {
        throw broken("an offset")
      }
      const offsetValue = (1 << offsetCode) + bits.read(offsetCode)
      const matchLength = matchBases[matchCode] + bits.read(matchBits[matchCode])
      const literalLength = literalBases[lengthCode] + bits.read(literalBits[lengthCode])
      const offset = this.#offset(offsetValue, literalLength)
      if (index + 1 < count) {
        lengthState = lengths.bases[lengthState] + bits.read(lengths.counts[lengthState])
        matchState = matches.bases[matchState] + bits.read(matches.counts[matchState])
        offsetState = offsets.bases[offsetState] + bits.read(offsets.counts[offsetState])
      }
      if (bits.left < 0 || literalLength > literals.length - used) {
        throw broken("the sequences")
      }
      this.#write(literals.subarray(used, used + literalLength))
      used += literalLength
      this.#room(matchLength)
      let to = this.#written
      if (offset > to || offset < 1) {
        throw broken("an offset")
      }
      if (offset >= matchLength) {
        result.copyWithin(to, to - offset, to - offset + matchLength)
      } else {
        for (const stop = to + matchLength; to < stop; to++) {
          result[to] = result[to - offset]!
        }
      }
      this.#written += matchLength
    }
    if (bits.left !== 0) {
      throw broken("the sequences")
    }
    this.#write(literals.subarray(used))
  }

  #offset(value: number, literalLength: number): number {
    const recent = this.#kept.recent
    if (value > 3) {
      this.#kept.recent = [value - 3, recent[0], recent[1]]
      return value - 3
    }
    const which = value - 1 + (literalLength === 0 ? 1 : 0)
    if (which === 0) {
      return recent[0]
    }
    const offset = which === 3 ? recent[0] - 1 : recent[which]
    this.#kept.recent = [offset, recent[0], which === 1 ? recent[2] : recent[1]]
    return offset
  }
}

export const unpackZstd = (packed: Uint8Array, size: number): Uint8Array<ArrayBuffer> =>
  new Unpacker(packed, size).run()
