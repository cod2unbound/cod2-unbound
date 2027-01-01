import { parseJson, isObject } from "../core/json.ts"
/* The maps and mods of hosted servers, copied into this browser's own storage (Cod2Fs.hosted). What may be added, and
 * under which name, is decided by the shared rules in core/hosting-files.ts. */
import type { HostedContent, HostedFile } from "../core/hosted-content.ts"
import { hostedFileId } from "../core/hosted-content.ts"
import type { HostedServer } from "../core/hosted-server.ts"
import type { FolderFile } from "../core/hosting-files.ts"
import {
  HostingFileError,
  inspectArchive,
  inspectMod,
  readHostedContent,
  withFile,
  withoutFile,
  writeHostedContent,
} from "../core/hosting-files.ts"
import { storedZip } from "../core/zip.ts"
import { saving } from "./storage-words.ts"
import type { StorageEnvironment } from "./storage-words.ts"
import type { pageEnv } from "./env.ts"

/** What the player chose: archives with maps, or a mod's folder. */
export type HostingSource =
  | { kind: "map"; name: string; file: File }
  | { kind: "mod"; name: string; files: AsyncIterable<FolderFile> | Iterable<FolderFile> }

/** A chosen file or folder, looked at. Each part has its path in a game folder, such as main/old_mill.iwd. */
export interface Chosen {
  file: HostedFile
  parts: Array<{ path: string; file: Blob }>
}
/** The name in storage of every path. */
export type StoredFiles = Readonly<Record<string, string>>
export interface ServerFiles {
  content: HostedContent
  stored: StoredFiles
}
/** What Cod2Fs keeps for a server. `content` is the shared record of its files. */
export interface HostedRecord {
  content: Uint8Array
  stored: Record<string, string>
  saved: number
}

export const mapSources = (files: Iterable<File>): Array<HostingSource> =>
  Array.from(files, (file) => ({ kind: "map", name: file.name, file }))

async function* walk(directory: FileSystemDirectoryHandle, prefix: string): AsyncGenerator<FolderFile> {
  for await (const entry of directory.values()) {
    if (entry.kind === "directory") {
      yield* walk(entry, prefix + entry.name + "/")
    } else {
      yield { path: prefix + entry.name, file: await entry.getFile() }
    }
  }
}

/** A folder chosen in a picker that gives a handle. Its files are only read as far as the rules allow. */
export function folderSource(folder: FileSystemDirectoryHandle): HostingSource {
  return { kind: "mod", name: folder.name, files: walk(folder, "") }
}
/** The same from a file field that takes a folder. Null when the folder was empty. */
export function folderFieldSource(files: ArrayLike<File>): HostingSource | null {
  const list = Array.from(files)
  if (!list.length) {
    return null
  }
  return {
    kind: "mod",
    name: list[0].webkitRelativePath.split("/", 1)[0],
    files: list.map((file) => ({ path: file.webkitRelativePath.split("/").slice(1).join("/"), file })),
  }
}

/* Browsers refuse to read a file that another program changed since it was chosen. */
const changedMeanwhile = (error: unknown) =>
  error instanceof Error && ["NotReadableError", "NotFoundError"].includes(error.name)

export async function inspectSource(source: HostingSource): Promise<Chosen> {
  try {
    if (source.kind === "map") {
      return {
        file: await inspectArchive(source.name, source.file),
        parts: [{ path: "main/" + source.name, file: source.file }],
      }
    }
    const seen = new Map<string, Blob>()
    const { files } = source
    const file = await inspectMod(
      source.name,
      (async function* () {
        for await (const part of files) {
          seen.set(part.path, part.file)
          yield part
        }
      })()
    )
    return {
      file,
      parts: file.copied.map((path) => {
        const part = seen.get(path)
        if (!part) {
          throw new HostingFileError("changed", source.name)
        }
        return { path: `${source.name}/${path}`, file: part }
      }),
    }
  } catch (error) {
    throw changedMeanwhile(error) ? new HostingFileError("changed", source.name) : error
  }
}

const pathsOf = (file: HostedFile) =>
  file.copied.map((path) => `${file.kind === "map" ? "main" : file.name}/${path}`)
const zpamKey = (line: 3 | 4) => `zpam-${line}`
const day = 24 * 60 * 60 * 1000

export interface ZpamFiles {
  version: string
  /** zPAM's own server.cfg. */
  template: string
  stored: StoredFiles
}

export class HostedFiles {
  readonly env
  constructor(env: { Cod2Fs: Pick<typeof pageEnv.Cod2Fs, "hosted"> & StorageEnvironment["Cod2Fs"] }) {
    this.env = env
  }
  private get store() {
    return this.env.Cod2Fs.hosted
  }

  /* One change alone. What the browser refuses comes out as a sentence to show. */
  private change<Result>(task: Parameters<typeof this.store.change<Result>>[0]) {
    return saving(() => this.store.change(task), this.env)
  }

  /* A file whose copy is gone is no longer one of the server's. */
  private read(record: HostedRecord | undefined): ServerFiles {
    if (!record) {
      return { content: [], stored: {} }
    }
    const content = readHostedContent(record.content).filter((file) =>
      pathsOf(file).every((path) => record.stored[path])
    )
    return {
      content,
      stored: Object.fromEntries(content.flatMap(pathsOf).map((path) => [path, record.stored[path]])),
    }
  }
  /** The files of every server, by its id. What belonged to a server that was never saved is deleted after a day. */
  async all(known: ReadonlySet<string>): Promise<Map<string, ServerFiles>> {
    const records = await this.store.records()
    const lost = records.filter(
      ([id, { saved }]) => !known.has(id) && !id.startsWith("zpam-") && Date.now() - saved > day
    )
    if (lost.length) {
      this.store
        .change(async (change) => {
          for (const [id] of lost) {
            await change.delete(id)
          }
        })
        .catch(() => {})
    }
    return new Map(records.filter(([id]) => known.has(id)).map(([id, record]) => [id, this.read(record)]))
  }
  async of(id: string): Promise<ServerFiles> {
    return this.read((await this.store.records()).find(([key]) => key === id)?.[1])
  }

  /** Room first, then the copy, then the record that makes it the server's. */
  private async copy(
    name: string,
    parts: Chosen["parts"],
    add: (file: Blob) => Promise<string>,
    onBytes?: (bytes: number) => void
  ) {
    const needed = parts.reduce((sum, { file }) => sum + file.size, 0)
    const free = await this.store.space()
    if (needed > free) {
      throw new HostingFileError("room", name, needed, free)
    }
    const stored: Record<string, string> = {}
    let copied = 0
    try {
      for (const { path, file } of parts) {
        stored[path] = await add(file)
        onBytes?.((copied += file.size))
      }
    } catch (error) {
      if (error instanceof Error && error.name === "QuotaExceededError") {
        throw new HostingFileError("room", name, needed, await this.store.space())
      }
      throw changedMeanwhile(error) ? new HostingFileError("changed", name) : error
    }
    return stored
  }
  /** Copy a chosen file into a server, in the place of one with the same name. */
  add(server: HostedServer, { file, parts }: Chosen): Promise<HostedContent> {
    return this.change(async (change) => {
      const there = this.read((await change.records()).find(([id]) => id === server.id)?.[1])
      const copied = await this.copy(file.name, parts, (file) => change.add(file))
      const { content } = withFile(server, there.content, file)
      await change.set(server.id, this.record(content, { ...there.stored, ...copied }))
      return content
    })
  }
  remove(server: HostedServer, file: HostedFile): Promise<HostedContent> {
    return this.change(async (change) => {
      const there = this.read((await change.records()).find(([id]) => id === server.id)?.[1])
      const { content } = withoutFile(
        server,
        there.content,
        there.content.find((item) => hostedFileId(item) === hostedFileId(file)) ?? file
      )
      await change.set(server.id, this.record(content, there.stored))
      return content
    })
  }
  /* Only what the files name: the rest goes with the next sweep. */
  private record(content: HostedContent, stored: StoredFiles): HostedRecord {
    return {
      content: writeHostedContent(content),
      saved: Date.now(),
      stored: Object.fromEntries(content.flatMap(pathsOf).map((path) => [path, stored[path]])),
    }
  }
  /** Give another server the same files. Storage keeps each only once. */
  duplicate(from: string, to: string) {
    return this.change(async (change) => {
      const there = this.read((await change.records()).find(([id]) => id === from)?.[1])
      if (there.content.length) {
        await change.set(to, this.record(there.content, there.stored))
      }
      return there.content
    })
  }
  /** Delete a server's files and its log. */
  forget(id: string) {
    return this.change((change) => change.delete(id))
  }

  async zpam(line: 3 | 4): Promise<ZpamFiles | null> {
    const record = (await this.store.records()).find(([id]) => id === zpamKey(line))?.[1]
    if (!record) {
      return null
    }
    const stored = parseJson(record.content)
    if (!isObject(stored)) {
      return null
    }
    const { version, template } = stored
    return typeof version === "string" && typeof template === "string"
      ? { version, template, stored: record.stored }
      : null
  }
  keepZpam(
    line: 3 | 4,
    { version, template, parts }: { version: string; template: string; parts: Chosen["parts"] }
  ) {
    return this.change(async (change) => {
      const stored = await this.copy("zPAM", parts, (file) => change.add(file))
      await change.set(zpamKey(line), {
        content: new TextEncoder().encode(JSON.stringify({ version, template })),
        stored,
        saved: Date.now(),
      })
    })
  }

  /** One .zip with a server's files in the folders a game or a web server has them in. For players, only what
   *  their games ask for: a mod's folder can hold settings that are the host's own. */
  async zip(id: string, forPlayers: boolean): Promise<Blob> {
    const { content, stored } = await this.of(id)
    const paths = content.flatMap((file) =>
      forPlayers && file.kind === "mod" ? file.archives.map((name) => `${file.name}/${name}`) : pathsOf(file)
    )
    return storedZip(
      await Promise.all(
        paths.map(async (path) => {
          const file = await this.store.read(stored[path])
          return { name: path, file, modified: new Date(file.lastModified) }
        })
      )
    )
  }
}
