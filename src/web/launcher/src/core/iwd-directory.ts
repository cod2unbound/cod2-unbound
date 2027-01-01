import { utf8Text } from "./bytes.ts"

// Only the list of an archive's files and a few short texts in it. The archive is never unpacked.

const directoryLimit = 32 * 1024 * 1024

interface Entry {
  readonly method: number
  readonly compressed: number
  readonly expanded: number
  readonly offset: number
}

export class IwdDirectory {
  /** The names as they are written, each once whatever its capital letters. */
  readonly names: ReadonlyArray<string>
  readonly #file: Blob
  readonly #entries: ReadonlyMap<string, Entry>

  private constructor(file: Blob, names: ReadonlyArray<string>, entries: ReadonlyMap<string, Entry>) {
    this.#file = file
    this.names = names
    this.#entries = entries
  }

  /** Null when the file is not an archive the game can open. */
  static async open(file: Blob): Promise<IwdDirectory | null> {
    if (file.size < 22 || file.size >= 0xff_ff_ff_ff) {
      return null
    }
    // As the game finds it: the last end record in the last 65,535 bytes, whatever stands after it.
    const tailStart = Math.max(0, file.size - 65_535)
    const tail = await view(file, tailStart, file.size)
    let end = tail.byteLength - 4
    while (end >= 0 && tail.getUint32(end, true) !== 0x06_05_4b_50) {
      end--
    }
    if (end < 0 || end + 22 > tail.byteLength || tail.getUint32(end + 4, true) !== 0) {
      return null
    }
    const count = tail.getUint16(end + 10, true)
    const size = tail.getUint32(end + 12, true)
    // The list ends at the end record. Bytes in front of the archive move every place in it by as much.
    const start = tailStart + end - size
    const front = start - tail.getUint32(end + 16, true)
    if (size > directoryLimit || start < 0 || front < 0) {
      return null
    }

    const directory = await view(file, start, start + size)
    const names: Array<string> = []
    const entries = new Map<string, Entry>()
    for (let index = 0, offset = 0; index < count; index++) {
      if (offset + 46 > size || directory.getUint32(offset, true) !== 0x02_01_4b_50) {
        return null
      }
      const nameSize = directory.getUint16(offset + 28, true)
      const next =
        offset +
        46 +
        nameSize +
        directory.getUint16(offset + 30, true) +
        directory.getUint16(offset + 32, true)
      if (nameSize === 0 || next > size) {
        return null
      }
      const name = utf8Text(new Uint8Array(directory.buffer, offset + 46, nameSize))
      if (!entries.has(name.toLowerCase())) {
        names.push(name)
        entries.set(name.toLowerCase(), {
          method: directory.getUint16(offset + 10, true),
          compressed: directory.getUint32(offset + 20, true),
          expanded: directory.getUint32(offset + 24, true),
          offset: front + directory.getUint32(offset + 42, true),
        })
      }
      offset = next
    }
    return new IwdDirectory(file, names, entries)
  }

  /** A short text, or null when it is missing, too long or damaged. */
  async text(name: string, limit = 65_536): Promise<string | null> {
    const packed = await this.#packed(name, limit)
    if (packed === null) {
      return null
    }
    if (packed.method === 0) {
      return utf8Text(new Uint8Array(await packed.body.arrayBuffer()))
    }
    const expanded = await inflated(packed.body, packed.expanded)
    return expanded && utf8Text(expanded)
  }

  /** A whole file, or null when it is missing, larger than the limit or damaged. */
  async file(name: string, limit: number): Promise<Blob | null> {
    const packed = await this.#packed(name, limit)
    if (packed === null || packed.method === 0) {
      return packed && packed.body
    }
    const expanded = await inflated(packed.body, packed.expanded)
    return expanded && new Blob([expanded as Uint8Array<ArrayBuffer>])
  }

  async #packed(
    name: string,
    limit: number
  ): Promise<{ method: number; body: Blob; expanded: number } | null> {
    const entry = this.#entries.get(name.toLowerCase())
    if (entry === undefined || (entry.method !== 0 && entry.method !== 8)) {
      return null
    }
    if (entry.expanded > limit || entry.compressed > limit || entry.offset + 30 > this.#file.size) {
      return null
    }
    const header = await view(this.#file, entry.offset, entry.offset + 30)
    if (header.getUint32(0, true) !== 0x04_03_4b_50 || (header.getUint16(6, true) & 1) !== 0) {
      return null
    }
    const start = entry.offset + 30 + header.getUint16(26, true) + header.getUint16(28, true)
    const body = this.#file.slice(start, start + entry.compressed)
    return body.size === entry.compressed ? { method: entry.method, body, expanded: entry.expanded } : null
  }
}

const view = async (file: Blob, start: number, end: number): Promise<DataView<ArrayBuffer>> =>
  new DataView(await file.slice(start, end).arrayBuffer())

/** Exactly as many bytes as the archive promised. More than that stops the unpacking at once. */
async function inflated(body: Blob, size: number): Promise<Uint8Array | null> {
  const result = new Uint8Array(size)
  const reader = body.stream().pipeThrough(new DecompressionStream("deflate-raw")).getReader()
  let length = 0
  try {
    for (;;) {
      const { done, value } = await reader.read()
      if (done) {
        return length === size ? result : null
      }
      if (length + value.length > size) {
        await reader.cancel()
        return null
      }
      result.set(value, length)
      length += value.length
    }
  } catch {
    return null
  }
}
