// Unpacks one run of LZMA whose size is known, as Steam packs the pieces of older games. Written from the format's
// published description. The result is its own window, so nothing larger than it is ever set aside.

const stateBits = 11
const half = 1 << (stateBits - 1)
const top = 1 << 24

export class PackedError extends Error {
  override readonly name = "PackedError"
}

const chances = (count: number): Uint16Array => new Uint16Array(count).fill(half)

class RangeReader {
  readonly #bytes: Uint8Array
  #at = 5
  #range = 0xff_ff_ff_ff
  #code = 0

  constructor(bytes: Uint8Array) {
    if (bytes.length < 5 || bytes[0] !== 0) {
      throw new PackedError("The packed bytes have a wrong start")
    }
    this.#bytes = bytes
    for (let index = 1; index < 5; index++) {
      this.#code = ((this.#code << 8) | bytes[index]) >>> 0
    }
  }

  #fill(): void {
    if (this.#at >= this.#bytes.length) {
      throw new PackedError("The packed bytes end too early")
    }
    this.#range = (this.#range << 8) >>> 0
    this.#code = ((this.#code << 8) | this.#bytes[this.#at++]) >>> 0
  }

  bit(table: Uint16Array, index: number): number {
    if (this.#range < top) {
      this.#fill()
    }
    const chance = table[index]
    const bound = (this.#range >>> stateBits) * chance
    if (this.#code < bound) {
      this.#range = bound
      table[index] = chance + (((1 << stateBits) - chance) >> 5)
      return 0
    }
    this.#range -= bound
    this.#code -= bound
    table[index] = chance - (chance >> 5)
    return 1
  }

  direct(count: number): number {
    let value = 0
    for (let left = count; left > 0; left--) {
      if (this.#range < top) {
        this.#fill()
      }
      this.#range >>>= 1
      const one = this.#code >= this.#range ? 1 : 0
      if (one) {
        this.#code -= this.#range
      }
      value = value * 2 + one
    }
    return value
  }

  tree(table: Uint16Array, start: number, bits: number): number {
    let node = 1
    for (let left = bits; left > 0; left--) {
      node = node * 2 + this.bit(table, start + node)
    }
    return node - (1 << bits)
  }

  reverseTree(table: Uint16Array, start: number, bits: number): number {
    let node = 1
    let value = 0
    for (let index = 0; index < bits; index++) {
      const one = this.bit(table, start + node)
      node = node * 2 + one
      value |= one << index
    }
    return value
  }
}

class LengthReader {
  readonly #choice = chances(2)
  readonly #low = chances(16 << 3)
  readonly #middle = chances(16 << 3)
  readonly #high = chances(256)

  read(range: RangeReader, position: number): number {
    if (range.bit(this.#choice, 0) === 0) {
      return 2 + range.tree(this.#low, position << 3, 3)
    }
    if (range.bit(this.#choice, 1) === 0) {
      return 10 + range.tree(this.#middle, position << 3, 3)
    }
    return 18 + range.tree(this.#high, 0, 8)
  }
}

/** `properties` are the five bytes in front of every LZMA run: how it was packed, and the size of its window. */
export function unpackLzma(
  properties: Uint8Array,
  packed: Uint8Array,
  size: number
): Uint8Array<ArrayBuffer> {
  const how = properties[0]
  if (properties.length !== 5 || how >= 225) {
    throw new PackedError("The packed bytes name no known way")
  }
  const lc = how % 9
  const lp = Math.floor(how / 9) % 5
  const pb = Math.floor(how / 45)
  const range = new RangeReader(packed)
  const result = new Uint8Array(size)
  const literals = chances(0x3_00 << (lc + lp))
  const isMatch = chances(12 << 4)
  const isRepeat = chances(12)
  const isRepeat0 = chances(12)
  const isRepeat1 = chances(12)
  const isRepeat2 = chances(12)
  const isLongRepeat0 = chances(12 << 4)
  const slots = chances(4 << 6)
  const middle = chances(128)
  const align = chances(16)
  const lengths = new LengthReader()
  const repeatLengths = new LengthReader()
  let state = 0
  let distance = 1
  let second = 1
  let third = 1
  let fourth = 1
  let at = 0
  while (at < size) {
    const position = at & ((1 << pb) - 1)
    if (range.bit(isMatch, (state << 4) + position) === 0) {
      const before = at ? result[at - 1] : 0
      const table = 0x3_00 * (((at & ((1 << lp) - 1)) << lc) + (before >> (8 - lc)))
      let symbol = 1
      if (state >= 7) {
        let matched = at >= distance ? result[at - distance] : 0
        while (symbol < 0x1_00) {
          const expected = (matched >> 7) & 1
          matched <<= 1
          const one = range.bit(literals, table + ((1 + expected) << 8) + symbol)
          symbol = symbol * 2 + one
          if (one !== expected) {
            break
          }
        }
      }
      while (symbol < 0x1_00) {
        symbol = symbol * 2 + range.bit(literals, table + symbol)
      }
      result[at++] = symbol
      state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6
      continue
    }
    let length: number
    if (range.bit(isRepeat, state) === 1) {
      if (range.bit(isRepeat0, state) === 0) {
        if (range.bit(isLongRepeat0, (state << 4) + position) === 0) {
          if (distance > at) {
            throw new PackedError("The packed bytes point before their start")
          }
          result[at] = result[at - distance]!
          at++
          state = state < 7 ? 9 : 11
          continue
        }
      } else {
        let chosen: number
        if (range.bit(isRepeat1, state) === 0) {
          chosen = second
        } else {
          if (range.bit(isRepeat2, state) === 0) {
            chosen = third
          } else {
            chosen = fourth
            fourth = third
          }
          third = second
        }
        second = distance
        distance = chosen
      }
      length = repeatLengths.read(range, position)
      state = state < 7 ? 8 : 11
    } else {
      fourth = third
      third = second
      second = distance
      length = lengths.read(range, position)
      state = state < 7 ? 7 : 10
      const slot = range.tree(slots, Math.min(length - 2, 3) << 6, 6)
      let away = slot
      if (slot >= 4) {
        const bits = (slot >> 1) - 1
        away = (2 | (slot & 1)) * 2 ** bits
        if (slot < 14) {
          away += range.reverseTree(middle, away - slot, bits)
        } else {
          away += range.direct(bits - 4) * 16 + range.reverseTree(align, 0, 4)
        }
      }
      // The mark of an end. The size is known, so it can only come too early here.
      if (away === 0xff_ff_ff_ff) {
        throw new PackedError("The packed bytes end too early")
      }
      distance = away + 1
    }
    if (distance > at || length > size - at) {
      throw new PackedError("The packed bytes point outside their file")
    }
    if (distance >= length) {
      result.copyWithin(at, at - distance, at - distance + length)
      at += length
    } else {
      for (const end = at + length; at < end; at++) {
        result[at] = result[at - distance]!
      }
    }
  }
  return result
}
