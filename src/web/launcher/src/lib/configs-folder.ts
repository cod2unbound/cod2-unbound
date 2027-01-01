import { latin1 } from "../core/bytes.ts"
import { ConfigDocument, maxConfigBytes } from "../core/config-document.ts"
import { ConfigImportError } from "../core/import-review.ts"
import { isCredentialFile } from "../core/import-source.ts"
import type { ConfigFolderReader } from "../core/import-source.ts"

// Finds the player profiles in a folder the player chose: an install, its players folder or one profile. Only the
// places where the game keeps profiles are looked at, and of a profile only its configs.

export interface FoundProfile {
  /** Its path in the chosen folder, which nothing else there has. */
  readonly id: string
  readonly name: string
  readonly file: string
  readonly inUse: boolean
  /** A copy the game or a tool put aside. */
  readonly backup: boolean
  readonly saved: Date
  readonly settings: number
  readonly binds: number
  readonly read: ConfigFolderReader
}

export interface FolderLook {
  readonly folder: string
  readonly profiles: ReadonlyArray<FoundProfile>
  /** The folder is so full that the search ended early. */
  readonly cut: boolean
}

/** A folder from either way a browser has to choose one. */
export interface ChosenFolder {
  readonly name: string
  folder(name: string): Promise<ChosenFolder | null>
  /** Null when there is no such file. */
  file(name: string): Promise<File | null>
  /** The names in it, at most this many. */
  names(limit: number): Promise<{
    readonly folders: ReadonlyArray<string>
    readonly files: ReadonlyArray<string>
    readonly cut: boolean
  }>
}

const maximumEntries = 256
const backupFolders = ["backup", "backups", "Raptr"]

async function orNull<Value>(value: Promise<Value>): Promise<Value | null> {
  try {
    return await value
  } catch (error) {
    if (
      error instanceof DOMException &&
      (error.name === "NotFoundError" || error.name === "TypeMismatchError")
    ) {
      return null
    }
    throw error
  }
}

export function handleFolder(handle: FileSystemDirectoryHandle): ChosenFolder {
  return {
    name: handle.name,
    async folder(name) {
      const found = await orNull(handle.getDirectoryHandle(name))
      return found && handleFolder(found)
    },
    async file(name) {
      const found = await orNull(handle.getFileHandle(name))
      return found && found.getFile()
    },
    async names(limit) {
      const folders: Array<string> = []
      const files: Array<string> = []
      for await (const [name, entry] of handle.entries()) {
        if (folders.length + files.length >= limit) {
          return { folders, files, cut: true }
        }
        ;(entry.kind === "directory" ? folders : files).push(name)
      }
      return { folders, files, cut: false }
    },
  }
}

/** The same from a file field, which hands over every file with its path. */
export function listedFolder(files: Iterable<File>): ChosenFolder | null {
  const all = [...files].map((file) => ({ file, path: file.webkitRelativePath.split("/") }))
  const name = all[0]?.path[0]
  if (name === undefined) {
    return null
  }
  const level = (
    title: string,
    inside: ReadonlyArray<{ file: File; path: ReadonlyArray<string> }>
  ): ChosenFolder => ({
    name: title,
    async folder(wanted) {
      const below = inside
        .filter(({ path }) => path.length > 1 && path[0] === wanted)
        .map(({ file, path }) => ({ file, path: path.slice(1) }))
      return below.length > 0 ? level(wanted, below) : null
    },
    file: async (wanted) => inside.find(({ path }) => path.length === 1 && path[0] === wanted)?.file ?? null,
    async names(limit) {
      const folders = [...new Set(inside.flatMap(({ path }) => (path.length > 1 ? path[0] : [])))]
      const own = inside.flatMap(({ path }) => (path.length === 1 ? path[0] : []))
      return {
        folders: folders.slice(0, limit),
        files: own.slice(0, Math.max(0, limit - folders.length)),
        cut: folders.length + own.length > limit,
      }
    },
  })
  return level(
    name,
    all.map(({ file, path }) => ({ file, path: path.slice(1) }))
  )
}

/** Reads the files a config runs, from the folder the config is in. */
const readerOf =
  (folder: ChosenFolder): ConfigFolderReader =>
  async (path, maximumBytes) => {
    const parts = path.split("/")
    let inside: ChosenFolder | null = folder
    for (const part of parts.slice(0, -1)) {
      inside = inside && (await inside.folder(part))
    }
    const file = (await inside?.file(parts.at(-1)!)) ?? null
    if (!file) {
      throw new ConfigImportError("missingEntry")
    }
    if (file.size > maximumBytes) {
      throw new ConfigImportError("tooLarge")
    }
    return new Uint8Array(await file.arrayBuffer())
  }

export async function findProfiles(root: ChosenFolder): Promise<FolderLook> {
  const found = new Map<string, FoundProfile>()
  let left = maximumEntries
  let cut = false
  const names = async (folder: ChosenFolder) => {
    const listed = await folder.names(left)
    left -= listed.folders.length + listed.files.length
    cut ||= listed.cut
    return listed
  }

  const configs = async (
    folder: ChosenFolder,
    path: string,
    profile: string,
    inUse: boolean,
    aside: boolean
  ) => {
    for (const name of (await names(folder)).files) {
      const id = `${path}/${name}`
      if (!/^config_mp.*\.cfg(\.bak)?$/i.test(name) || isCredentialFile(name) || found.has(id)) {
        continue
      }
      const file = await folder.file(name)
      if (!file) {
        continue
      }
      const commands =
        file.size > maxConfigBytes
          ? []
          : new ConfigDocument(new Uint8Array(await file.arrayBuffer()), "stock").commands
      const count = (kind: "setting" | "bind") =>
        new Set(
          commands
            .filter((command) => command.kind === kind)
            .map(({ tokens }) => tokens[1]?.text.toLowerCase())
        ).size
      found.set(id, {
        id,
        name: profile,
        file: name,
        inUse,
        saved: new Date(file.lastModified),
        settings: count("setting"),
        binds: count("bind"),
        backup: aside || name.toLowerCase() !== "config_mp.cfg",
        read: readerOf(folder),
      })
    }
  }
  const profile = async (folder: ChosenFolder, path: string, name: string, inUse: boolean) => {
    await configs(folder, path, name, inUse, false)
    for (const aside of backupFolders) {
      const inside = await folder.folder(aside)
      if (inside) {
        await configs(inside, `${path}/${aside}`, name, inUse, true)
      }
    }
  }
  const players = async (folder: ChosenFolder, path: string) => {
    const selection = await folder.file("active.txt")
    const active =
      selection && selection.size <= 256 ? latin1(new Uint8Array(await selection.arrayBuffer())).trim() : ""
    for (const name of (await names(folder)).folders) {
      const inside = await folder.folder(name)
      if (inside) {
        await profile(
          inside,
          `${path}/${name}`,
          name,
          active !== "" && name.toLowerCase() === active.toLowerCase()
        )
      }
    }
  }

  const main = await root.folder("main")
  const [inMain, own] = [(await main?.folder("players")) ?? null, await root.folder("players")]
  if (inMain) {
    await players(inMain, "main/players")
  }
  if (own) {
    await players(own, "players")
  }
  // Not an install: the chosen folder may be the players folder or a profile.
  if (!inMain && !own) {
    await profile(root, ".", root.name, false)
    if (found.size === 0) {
      await players(root, ".")
    }
  }
  const byName = new Intl.Collator("en", { sensitivity: "base", numeric: true })
  const profiles = [...found.values()].sort(
    (left, right) =>
      Number(left.backup) - Number(right.backup) ||
      Number(right.inUse) - Number(left.inUse) ||
      byName.compare(left.name, right.name) ||
      right.saved.getTime() - left.saved.getTime()
  )
  return { folder: root.name, profiles, cut }
}
