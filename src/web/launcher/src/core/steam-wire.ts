// The little of Protocol Buffers that Steam's messages need. Fields a message has and this page doesn't ask for are
// skipped, and a length that runs past the end is an error, never a guess.
import { concatBytes, utf8Bytes, utf8Text } from "./bytes.ts"

export type FieldValue = bigint | Uint8Array

export class WireError extends Error {
  override readonly name = "WireError"
}

function varint(value: bigint): Array<number> {
  const bytes: Array<number> = []
  let rest = BigInt.asUintN(64, value)
  while (rest > 127n) {
    bytes.push(Number(rest & 127n) | 128)
    rest >>= 7n
  }
  bytes.push(Number(rest))
  return bytes
}

const tag = (field: number, kind: number): Array<number> => varint(BigInt(field * 8 + kind))

/** One message being written. Every call appends a field, in the order of the calls. */
export class WireWriter {
  readonly #parts: Array<Uint8Array | Array<number>> = []

  number(field: number, value: number | bigint | boolean): this {
    this.#parts.push(tag(field, 0), varint(BigInt(value)))
    return this
  }

  fixed64(field: number, value: bigint): this {
    const bytes = new Uint8Array(8)
    new DataView(bytes.buffer).setBigUint64(0, value, true)
    this.#parts.push(tag(field, 1), bytes)
    return this
  }

  bytes(field: number, value: Uint8Array): this {
    this.#parts.push(tag(field, 2), varint(BigInt(value.length)), value)
    return this
  }

  text(field: number, value: string): this {
    return this.bytes(field, utf8Bytes(value))
  }

  message(field: number, value: WireWriter): this {
    return this.bytes(field, value.finish())
  }

  finish(): Uint8Array {
    return concatBytes(...this.#parts)
  }
}

/** A message that was read whole. A field that is missing reads as 0, "" or nothing, as in the format itself. */
export class WireMessage {
  readonly #fields = new Map<number, Array<FieldValue>>()

  constructor(bytes: Uint8Array) {
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength)
    let at = 0
    const readVarint = (): bigint => {
      let value = 0n
      for (let shift = 0n; shift < 70n; shift += 7n) {
        const byte = bytes[at++]
        if (byte === undefined) {
          throw new WireError("A number ends too early")
        }
        value |= BigInt(byte & 127) << shift
        if (byte < 128) {
          return BigInt.asUintN(64, value)
        }
      }
      throw new WireError("A number is too long")
    }
    const take = (length: number): number => {
      if (length > bytes.length - at) {
        throw new WireError("A field ends too early")
      }
      at += length
      return at - length
    }
    while (at < bytes.length) {
      const key = Number(readVarint())
      const field = Math.floor(key / 8)
      let value: FieldValue
      switch (key % 8) {
        case 0:
          value = readVarint()
          break
        case 1:
          value = view.getBigUint64(take(8), true)
          break
        case 2: {
          const length = Number(readVarint())
          const start = take(length)
          value = bytes.subarray(start, start + length)
          break
        }
        case 5:
          value = BigInt(view.getUint32(take(4), true))
          break
        default:
          throw new WireError("A field has an unknown form")
      }
      const known = this.#fields.get(field)
      if (known) {
        known.push(value)
      } else {
        this.#fields.set(field, [value])
      }
    }
  }

  has(field: number): boolean {
    return this.#fields.has(field)
  }

  all(field: number): ReadonlyArray<FieldValue> {
    return this.#fields.get(field) ?? []
  }

  big(field: number): bigint {
    const value = this.all(field).at(-1)
    return typeof value === "bigint" ? value : 0n
  }

  number(field: number): number {
    return Number(this.big(field))
  }

  /** A signed 32-bit number, as Steam's results are. */
  result(field: number, missing: number): number {
    return this.has(field) ? Number(BigInt.asIntN(32, this.big(field))) : missing
  }

  bytes(field: number): Uint8Array {
    const value = this.all(field).at(-1)
    return value instanceof Uint8Array ? value : new Uint8Array()
  }

  text(field: number): string {
    return utf8Text(this.bytes(field))
  }

  messages(field: number): Array<WireMessage> {
    return this.all(field)
      .filter((value) => value instanceof Uint8Array)
      .map((value) => new WireMessage(value))
  }
}
