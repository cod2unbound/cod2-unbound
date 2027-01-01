import { concatBytes, utf8Bytes } from "./bytes.ts"

// A small ZIP for files that the page hands out: every entry packed, names in UTF-8.

export interface ZipEntry {
  readonly name: string
  readonly data: Uint8Array
  readonly modified: Date
  /** A script: a Mac or a Linux computer may run it once it is unpacked. */
  readonly executable?: boolean
}

const table = Uint32Array.from({ length: 256 }, (_, index) => {
  let value = index
  for (let bit = 0; bit < 8; bit++) {
    value = value & 1 ? (value >>> 1) ^ 0xed_b8_83_20 : value >>> 1
  }
  return value
})

/** The checksum so far, over these bytes too. */
function added(value: number, data: Uint8Array): number {
  for (const byte of data) {
    value = (value >>> 8) ^ table[(value ^ byte) & 0xff]
  }
  return value
}
const finished = (value: number): number => (value ^ 0xff_ff_ff_ff) >>> 0
const checksum = (data: Uint8Array): number => finished(added(0xff_ff_ff_ff, data))

async function deflated(data: Uint8Array): Promise<Uint8Array> {
  const packed = new Blob([data as Uint8Array<ArrayBuffer>])
    .stream()
    .pipeThrough(new CompressionStream("deflate-raw"))
  return new Uint8Array(await new Response(packed).arrayBuffer())
}

const word = (value: number): ReadonlyArray<number> => [value & 0xff, (value >>> 8) & 0xff]
const long = (value: number): ReadonlyArray<number> => [...word(value), ...word(value >>> 16)]

/** The player's own clock, as a ZIP keeps it. It cannot hold a year before 1980. */
function timestamp(date: Date): ReadonlyArray<number> {
  if (!(date.getFullYear() >= 1980 && date.getFullYear() <= 2107)) {
    return [0, 0, 0x21, 0]
  }
  const time = (date.getHours() << 11) | (date.getMinutes() << 5) | (date.getSeconds() >> 1)
  return [
    ...word(time),
    ...word(((date.getFullYear() - 1980) << 9) | ((date.getMonth() + 1) << 5) | date.getDate()),
  ]
}

type Part = Uint8Array | ReadonlyArray<number>

/** The lists of a ZIP as its entries are written one after the other. */
class Directory {
  readonly #listed: Array<Part> = []
  #count = 0
  #offset = 0
  #size = 0

  /** The head to write before an entry's bytes. */
  add(
    name: string,
    modified: Date,
    method: number,
    sum: number,
    packed: number,
    size: number,
    executable = false
  ): ReadonlyArray<Part> {
    const title = utf8Bytes(name)
    // Version 2.0, UTF-8 name; no extra fields.
    const facts = [
      ...word(20),
      ...word(0x8_00),
      ...word(method),
      ...timestamp(modified),
      ...long(sum),
      ...long(packed),
      ...long(size),
      ...word(title.length),
      ...word(0),
    ]
    // A file's rights are written the way Unix keeps them, and only where they matter.
    const [system, rights] = executable ? [3, 0o10_0755] : [0, 0]
    const listed = [
      0x50,
      0x4b,
      1,
      2,
      20,
      system,
      ...facts,
      ...word(0),
      ...word(0),
      ...word(0),
      ...word(0),
      ...word(rights),
      ...long(this.#offset),
    ]
    this.#listed.push(listed, title)
    this.#count++
    this.#size += listed.length + title.length
    this.#offset += 4 + facts.length + title.length + packed
    return [[0x50, 0x4b, 3, 4, ...facts], title]
  }

  /** What stands after the last entry. */
  end(): ReadonlyArray<Part> {
    const count = word(this.#count)
    return [
      ...this.#listed,
      [
        0x50,
        0x4b,
        5,
        6,
        ...word(0),
        ...word(0),
        ...count,
        ...count,
        ...long(this.#size),
        ...long(this.#offset),
        ...word(0),
      ],
    ]
  }
}

export async function zipFile(entries: ReadonlyArray<ZipEntry>): Promise<Uint8Array> {
  const parts: Array<Part> = []
  const directory = new Directory()
  for (const { name, data, modified, executable } of entries) {
    const packed = await deflated(data)
    parts.push(
      ...directory.add(name, modified, 8, checksum(data), packed.length, data.length, executable),
      packed
    )
  }
  return concatBytes(...parts, ...directory.end())
}

export interface StoredEntry {
  readonly name: string
  readonly file: Blob
  readonly modified: Date
}

/** Whether `storedZip` can hold these: a plain ZIP counts its bytes in 32 bits and its files in 16. */
export const fitsStoredZip = (entries: ReadonlyArray<StoredEntry>): boolean =>
  entries.length < 0xff_ff &&
  entries.reduce((sum, { name, file }) => sum + file.size + 2 * utf8Bytes(name).length + 76, 22) <
    0xff_ff_ff_ff

/** A ZIP of files that are packed already, such as game archives. It reads each once and copies none into memory. */
export async function storedZip(entries: ReadonlyArray<StoredEntry>): Promise<Blob> {
  if (!fitsStoredZip(entries)) {
    throw new RangeError("Too much for one ZIP.")
  }
  const parts: Array<BlobPart> = []
  const directory = new Directory()
  const bytes = (part: Part): Uint8Array<ArrayBuffer> => Uint8Array.from(part)
  for (const { name, file, modified } of entries) {
    let sum = 0xff_ff_ff_ff
    const reader = file.stream().getReader()
    for (let { done, value } = await reader.read(); !done; { done, value } = await reader.read()) {
      sum = added(sum, value!)
    }
    parts.push(...directory.add(name, modified, 0, finished(sum), file.size, file.size).map(bytes), file)
  }
  return new Blob([...parts, ...directory.end().map(bytes)], { type: "application/zip" })
}
