import type { SavedFiles, SavedFolders } from "../core/saved-files.ts"
import { ConfigProfileError } from "../core/profile.ts"
import { recordsFolder } from "./configs-door.ts"
import { pageEnv } from "./env.ts"
import { saving } from "./storage-words.ts"
import type { StorageEnvironment } from "./storage-words.ts"

// The game's own folder in this browser, for the rules that keep loadouts. The game holds one lock for as long as it
// runs; without it the page can look at the files but not change them.

const gameLock = "cod2-player-home"
const pageLock = "cod2-launcher-loadouts"
// Another part of the page can hold the game's lock for a moment, such as the download cleanup.
const patience = 400
// Browsers cannot rename a folder. One that is still being copied carries this file and does not count yet.
const unfinished = ".moving"
const staging = ".studio-create-"

export interface FilesEnvironment {
  readonly navigator: { readonly locks: LockManager }
  readonly Cod2Fs: Pick<typeof Cod2Fs, "opfsHomeDir"> & StorageEnvironment["Cod2Fs"]
}

/** Not in every browser yet, nor in the type library. */
interface MovableFile extends FileSystemFileHandle {
  move?(name: string): Promise<void>
}

const missing = (error: unknown): boolean => error instanceof DOMException && error.name === "NotFoundError"

async function orNull<Value>(value: Promise<Value>): Promise<Value | null> {
  try {
    return await value
  } catch (error) {
    if (missing(error)) {
      return null
    }
    throw error
  }
}

function split(path: string): { folder: string; name: string } {
  const at = path.lastIndexOf("/")
  return { folder: path.slice(0, Math.max(at, 0)), name: path.slice(at + 1) }
}

async function writeFile(
  folder: FileSystemDirectoryHandle,
  name: string,
  data: Uint8Array | Blob
): Promise<void> {
  // The browser writes a copy and puts it in place on close, so a page that goes away leaves the old contents.
  const stream = await (await folder.getFileHandle(name, { create: true })).createWritable()
  try {
    await stream.write(data instanceof Blob ? data : data.slice())
    await stream.close()
  } catch (error) {
    await stream.abort().catch(() => undefined)
    throw error
  }
}

export class ProfileFiles implements SavedFolders {
  readonly #env: FilesEnvironment
  #running = false

  constructor(env: FilesEnvironment = pageEnv) {
    this.#env = env
  }

  /** Whether the game had the files when the page last asked for them. */
  get gameIsRunning(): boolean {
    return this.#running
  }

  exclusive<Result>(run: () => Promise<Result>): Promise<Result> {
    const { locks } = this.#env.navigator
    if (!locks) {
      throw Error("This browser can’t protect saved loadouts. Update it, then try again.")
    }
    return locks.request(pageLock, async () => {
      if (await this.#busy()) {
        this.#running = true
        return run()
      }
      const outcome = await locks.request(gameLock, { ifAvailable: true }, async (lock) => {
        this.#running = !lock
        return lock ? { value: await run() } : null
      })
      return outcome ? outcome.value : run()
    })
  }

  /** Resolves when the game gives the files back, or when the signal ends the wait. */
  async whenFree(signal: AbortSignal): Promise<boolean> {
    try {
      return await this.#env.navigator.locks.request(gameLock, { signal }, async () => true)
    } catch (error) {
      if (signal.aborted) {
        return false
      }
      throw error
    }
  }

  /** Waits a moment for a short holder, then calls whoever still has the lock the game. */
  async #busy(): Promise<boolean> {
    const { locks } = this.#env.navigator
    if (this.#running) {
      return locks.request(gameLock, { ifAvailable: true }, async (lock) => !lock)
    }
    try {
      return await locks.request(gameLock, { signal: AbortSignal.timeout(patience) }, async () => false)
    } catch (error) {
      if (error instanceof DOMException && (error.name === "AbortError" || error.name === "TimeoutError")) {
        return true
      }
      throw error
    }
  }

  async read(path: string): Promise<Uint8Array | null> {
    const { folder, name } = split(path)
    const handle = await orNull(this.#folder(folder))
    const file = handle && (await orNull(handle.getFileHandle(name)))
    return file ? new Uint8Array(await (await file.getFile()).arrayBuffer()) : null
  }

  /** A File is copied piece by piece, so its size doesn't matter. */
  write(path: string, data: Uint8Array | Blob): Promise<void> {
    return saving(async () => {
      this.#checkWritable()
      const { folder, name } = split(path)
      await writeFile(await this.#folder(folder, true), name, data)
    }, this.#env)
  }

  /** Gives a file another name in its folder. The caller has made sure that the name is free. */
  rename(folder: string, name: string, newName: string): Promise<void> {
    return saving(async () => {
      this.#checkWritable()
      const file: MovableFile = await (await this.#folder(folder)).getFileHandle(name)
      if (file.move) {
        await file.move(newName)
        return
      }
      await this.write(`${folder}/${newName}`, await file.getFile())
      await this.remove(`${folder}/${name}`)
    }, this.#env)
  }

  remove(path: string): Promise<void> {
    return saving(async () => {
      this.#checkWritable()
      const { folder, name } = split(path)
      const handle = await orNull(this.#folder(folder))
      if (handle) {
        await orNull(handle.removeEntry(name))
      }
    }, this.#env)
  }

  async folders(path: string): Promise<ReadonlyArray<string>> {
    const names: Array<string> = []
    for (const [name, handle] of await this.#entries(path)) {
      if (isFolder(handle) && !(await orNull(handle.getFileHandle(unfinished)))) {
        names.push(name)
      }
    }
    return names
  }

  async files(path: string): Promise<ReadonlyArray<string>> {
    return (await this.#entries(path)).flatMap(([name, handle]) => (handle.kind === "file" ? [name] : []))
  }

  /** The files of a folder themselves: names, sizes and dates now, what is in them when somebody reads it. */
  async open(path: string): Promise<ReadonlyArray<File>> {
    const opened = await Promise.all(
      (await this.#entries(path)).map(([, handle]) => (isFile(handle) ? orNull(handle.getFile()) : null))
    )
    return opened.filter((file) => file !== null)
  }

  moveFolder(from: string, to: string): Promise<void> {
    return saving(async () => {
      this.#checkWritable()
      const { folder, name } = split(to)
      const parent = await this.#folder(folder, true)
      const old = await orNull(parent.getDirectoryHandle(name))
      if (old) {
        if (!(await orNull(old.getFileHandle(unfinished)))) {
          throw new ConfigProfileError("alreadyExists")
        }
        await parent.removeEntry(name, { recursive: true })
      }
      await this.write(`${to}/${unfinished}`, new Uint8Array())
      await this.#copy(from, to)
      await this.remove(`${to}/${unfinished}`)
      await this.removeFolder(from)
    }, this.#env)
  }

  removeFolder(path: string): Promise<void> {
    return saving(async () => {
      this.#checkWritable()
      const { folder, name } = split(path)
      const handle = await orNull(this.#folder(folder))
      if (handle) {
        await orNull(handle.removeEntry(name, { recursive: true }))
      }
    }, this.#env)
  }

  /** Clears what a page that was closed halfway through making a loadout left behind. */
  tidy(path: string): Promise<void> {
    return this.exclusive(async () => {
      if (this.#running) {
        return
      }
      for (const [name, handle] of await this.#entries(path)) {
        if (
          isFolder(handle) &&
          (name.startsWith(staging) || (await orNull(handle.getFileHandle(unfinished))))
        ) {
          await this.removeFolder(`${path}/${name}`)
        }
      }
    })
  }

  #checkWritable(): void {
    if (this.#running) {
      throw new ConfigProfileError("gameRunning")
    }
  }

  async #copy(from: string, to: string): Promise<void> {
    for (const [name, handle] of await this.#entries(from)) {
      if (isFolder(handle)) {
        await this.#copy(`${from}/${name}`, `${to}/${name}`)
      } else {
        await this.write(`${to}/${name}`, (await this.read(`${from}/${name}`)) ?? new Uint8Array())
      }
    }
  }

  async #entries(path: string): Promise<Array<[string, FileSystemHandle]>> {
    const folder = await orNull(this.#folder(path))
    const entries: Array<[string, FileSystemHandle]> = []
    if (folder) {
      for await (const entry of folder.entries()) {
        entries.push(entry)
      }
    }
    return entries
  }

  async #folder(path: string, create = false): Promise<FileSystemDirectoryHandle> {
    let folder = await this.#env.Cod2Fs.opfsHomeDir(create)
    for (const name of path.split("/").filter((part) => part !== "")) {
      folder = await folder.getDirectoryHandle(name, { create })
    }
    return folder
  }
}

const recordsLock = "cod2-launcher-records"

export interface RecordsEnvironment extends StorageEnvironment {
  readonly navigator: { readonly locks: LockManager; readonly storage: Pick<StorageManager, "getDirectory"> }
}

/** The page's own records: the list of Player Setups and what was shared. The game never sees them, so they can change while it runs. */
export class RecordFiles implements SavedFiles {
  readonly #env: RecordsEnvironment

  constructor(env: RecordsEnvironment = pageEnv) {
    this.#env = env
  }

  exclusive<Result>(run: () => Promise<Result>): Promise<Result> {
    const { locks } = this.#env.navigator
    if (!locks) {
      throw Error("This browser can’t protect saved records. Update it, then try again.")
    }
    return locks.request(recordsLock, run)
  }

  async read(path: string): Promise<Uint8Array | null> {
    const file = await this.#file(path)
    return file && new Uint8Array(await file.arrayBuffer())
  }

  /** When a record was last written, or null when it is not there. */
  async written(path: string): Promise<Date | null> {
    const file = await this.#file(path)
    return file && new Date(file.lastModified)
  }

  write(path: string, data: Uint8Array): Promise<void> {
    return saving(async () => {
      await writeFile(await this.#folder(true), path, data)
    }, this.#env)
  }

  remove(path: string): Promise<void> {
    return saving(async () => {
      const folder = await orNull(this.#folder())
      if (folder) {
        await orNull(folder.removeEntry(path))
      }
    }, this.#env)
  }

  async #file(path: string): Promise<File | null> {
    const folder = await orNull(this.#folder())
    const handle = folder && (await orNull(folder.getFileHandle(path)))
    return handle && handle.getFile()
  }

  async #folder(create = false): Promise<FileSystemDirectoryHandle> {
    return (await this.#env.navigator.storage.getDirectory()).getDirectoryHandle(recordsFolder, { create })
  }
}

const isFile = (handle: FileSystemHandle): handle is FileSystemFileHandle => handle.kind === "file"
const isFolder = (handle: FileSystemHandle): handle is FileSystemDirectoryHandle =>
  handle.kind === "directory"
