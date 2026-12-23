import { concatBytes, utf8Bytes } from "./bytes.ts"

// A small ZIP for files that the page hands out: every entry packed, names in UTF-8.

export interface ZipEntry {
  readonly name: string
  readonly data: Uint8Array
  readonly modified: Date
}

const table = Uint32Array.from({ length: 256 }, (_, index) => {
  let value = index
  for (let bit = 0; bit < 8; bit++) value = value & 1 ? (value >>> 1) ^ 0xedb88320 : value >>> 1
  return value
})

function checksum(data: Uint8Array): number {
  let value = 0xffffffff
  for (const byte of data) value = (value >>> 8) ^ table[(value ^ byte) & 0xff]!
  return (value ^ 0xffffffff) >>> 0
}

async function deflated(data: Uint8Array): Promise<Uint8Array> {
  const packed = new Blob([data as Uint8Array<ArrayBuffer>]).stream().pipeThrough(new CompressionStream("deflate-raw"))
  return new Uint8Array(await new Response(packed).arrayBuffer())
}

const word = (value: number): readonly number[] => [value & 0xff, (value >>> 8) & 0xff]
const long = (value: number): readonly number[] => [...word(value), ...word(value >>> 16)]

/** The player's own clock, as a ZIP keeps it. It cannot hold a year before 1980. */
function timestamp(date: Date): readonly number[] {
  if (!(date.getFullYear() >= 1980 && date.getFullYear() <= 2107)) return [0, 0, 0x21, 0]
  const time = (date.getHours() << 11) | (date.getMinutes() << 5) | (date.getSeconds() >> 1)
  return [...word(time), ...word(((date.getFullYear() - 1980) << 9) | ((date.getMonth() + 1) << 5) | date.getDate())]
}

export async function zipFile(entries: readonly ZipEntry[]): Promise<Uint8Array> {
  const parts: (Uint8Array | readonly number[])[] = []
  const directory: (Uint8Array | readonly number[])[] = []
  let [offset, directorySize] = [0, 0]
  for (const { name, data, modified } of entries) {
    const packed = await deflated(data)
    const title = utf8Bytes(name)
    // Version 2.0, UTF-8 name, deflate; no extra fields.
    const facts = [...word(20), ...word(0x800), ...word(8), ...timestamp(modified), ...long(checksum(data)), ...long(packed.length), ...long(data.length), ...word(title.length), ...word(0)]
    parts.push([0x50, 0x4b, 3, 4, ...facts], title, packed)
    const listed = [0x50, 0x4b, 1, 2, ...word(20), ...facts, ...word(0), ...word(0), ...word(0), ...long(0), ...long(offset)]
    directory.push(listed, title)
    directorySize += listed.length + title.length
    offset += 4 + facts.length + title.length + packed.length
  }
  const count = word(entries.length)
  return concatBytes(...parts, ...directory, [0x50, 0x4b, 5, 6, ...word(0), ...word(0), ...count, ...count, ...long(directorySize), ...long(offset), ...word(0)])
}
