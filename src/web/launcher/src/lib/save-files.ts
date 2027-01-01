import { utf8Bytes } from "../core/bytes.ts"
import { mediaFolders } from "../core/media.ts"
import { pageEnv } from "./env.ts"

// The player's own files as one ZIP for the computer. The files stay on disk while it is put together, so a long
// recording doesn't have to fit in memory. Recordings and pictures hardly get smaller, so nothing is packed.

interface SavingEnvironment {
  readonly Cod2Fs: Pick<typeof Cod2Fs, "opfsHomeDir">
}

export type SavedKind = "loadouts" | "media"
const folders: Readonly<Record<SavedKind, readonly string[]>> = {
  loadouts: ["main/players"],
  media: [mediaFolders.demo, mediaFolders.screenshot],
}
/** A plain ZIP counts in 32 bits. */
const longest = 0xffffffff

interface FoundFile {
  readonly path: string
  readonly file: File
}

const missing = (error: unknown): boolean => error instanceof DOMException && error.name === "NotFoundError"

async function filesIn(folder: FileSystemDirectoryHandle, path: string): Promise<FoundFile[]> {
  const found: FoundFile[] = []
  for await (const [name, entry] of folder.entries()) {
    if (name.startsWith(".")) continue
    const inner = `${path}/${name}`
    if (entry.kind === "directory") found.push(...(await filesIn(entry as FileSystemDirectoryHandle, inner)))
    else found.push({ path: inner, file: await (entry as FileSystemFileHandle).getFile() })
  }
  return found
}

/** The files of these kinds in the game's folder. A folder that isn't there has none. */
export async function savedFiles(
  kinds: readonly SavedKind[],
  env: SavingEnvironment = pageEnv
): Promise<readonly FoundFile[]> {
  const found: FoundFile[] = []
  for (const path of kinds.flatMap((kind) => folders[kind])) {
    try {
      let folder = await env.Cod2Fs.opfsHomeDir(false)
      for (const name of path.split("/")) folder = await folder.getDirectoryHandle(name)
      found.push(...(await filesIn(folder, path)))
    } catch (error) {
      if (!missing(error)) throw error
    }
  }
  return found
}

const table = Uint32Array.from({ length: 256 }, (_, index) => {
  let value = index
  for (let bit = 0; bit < 8; bit++) value = value & 1 ? (value >>> 1) ^ 0xedb88320 : value >>> 1
  return value
})

async function checksum(file: Blob): Promise<number> {
  let value = 0xffffffff
  const reader = file.stream().getReader()
  for (let part = await reader.read(); !part.done; part = await reader.read())
    for (const byte of part.value) value = (value >>> 8) ^ (table[(value ^ byte) & 0xff] ?? 0)
  return (value ^ 0xffffffff) >>> 0
}

const word = (value: number): readonly number[] => [value & 0xff, (value >>> 8) & 0xff]
const long = (value: number): readonly number[] => [...word(value), ...word(value >>> 16)]

function timestamp(time: number): readonly number[] {
  const date = new Date(time)
  if (!(date.getFullYear() >= 1980 && date.getFullYear() <= 2107)) return [0, 0, 0x21, 0]
  return [
    ...word((date.getHours() << 11) | (date.getMinutes() << 5) | (date.getSeconds() >> 1)),
    ...word(((date.getFullYear() - 1980) << 9) | ((date.getMonth() + 1) << 5) | date.getDate()),
  ]
}

export async function bundle(files: readonly FoundFile[]): Promise<Blob> {
  const parts: BlobPart[] = []
  const directory: BlobPart[] = []
  let [offset, directorySize] = [0, 0]
  for (const { path, file } of files) {
    const title = utf8Bytes(path) as Uint8Array<ArrayBuffer>
    // Version 2.0, a UTF-8 name, stored as it is.
    const facts = [
      ...word(20),
      ...word(0x800),
      ...word(0),
      ...timestamp(file.lastModified),
      ...long(await checksum(file)),
      ...long(file.size),
      ...long(file.size),
      ...word(title.length),
      ...word(0),
    ]
    const listed = [
      0x50,
      0x4b,
      1,
      2,
      ...word(20),
      ...facts,
      ...word(0),
      ...word(0),
      ...word(0),
      ...long(0),
      ...long(offset),
    ]
    parts.push(new Uint8Array([0x50, 0x4b, 3, 4, ...facts]), title, file)
    directory.push(new Uint8Array(listed), title)
    directorySize += listed.length + title.length
    offset += 4 + facts.length + title.length + file.size
    if (offset + directorySize > longest || files.length > 0xffff)
      throw Error("These files are too large for one ZIP. Save the longest recordings one by one.")
  }
  const count = word(files.length)
  const end = new Uint8Array([
    0x50,
    0x4b,
    5,
    6,
    ...word(0),
    ...word(0),
    ...count,
    ...count,
    ...long(directorySize),
    ...long(offset),
    ...word(0),
  ])
  return new Blob([...parts, ...directory, end], { type: "application/zip" })
}

/** Hands a file to the browser's own downloads. */
export function saveToComputer(file: Blob, name: string): void {
  const link = document.createElement("a")
  link.download = name
  link.href = URL.createObjectURL(file)
  link.click()
  setTimeout(() => URL.revokeObjectURL(link.href), 60_000)
}

/** Each file as a download of its own. Browsers drop one that starts together with another. */
export async function saveEach(files: readonly File[]): Promise<void> {
  for (const [index, file] of files.entries()) {
    if (index > 0) await new Promise((resolve) => setTimeout(resolve, 300))
    saveToComputer(file, file.name)
  }
}

/** One ZIP with the player's files, named after today. Answers how many went into it. */
export async function saveAll(kinds: readonly SavedKind[]): Promise<number> {
  const files = await savedFiles(kinds)
  if (files.length > 0)
    saveToComputer(await bundle(files), `CoD2 Unbound files ${new Date().toLocaleDateString("en-CA")}.zip`)
  return files.length
}
