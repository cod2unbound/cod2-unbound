import type { GameTransport } from "../game/runtime.ts"
import type { SteamNote } from "./setup-steam.ts"
import type { JsonValue } from "../core/json.ts"
import type { FileEntry } from "./game-files.ts"
import type { HostedRecord } from "./hosting-files.ts"
import type { PlayerConfig } from "./profile-config.ts"
import type { LaunchPreferences, ServerState } from "./server-state.ts"
import type { Directory } from "./servers.ts"
import type { CopyOptions, ImportFile, OnCopy } from "./setup.ts"

/**
 * A recording to watch, from a time in milliseconds after its start. `copied`: the game can't be given its name and
 * plays the copy that Library made.
 */
export interface WatchedRecording {
  readonly name: string
  readonly time: number
  readonly copied: boolean
}
/** `from` is only there for a copy that came from Steam, not from a folder. */
type Install = { files: Array<FileEntry & { storagePath?: string }>; from?: "steam" }
type Manifest = { files: Array<FileEntry & { sha256: string }>; relay?: string; hostRelay?: string }

// The launcher and game share these classic scripts. Top-level const and class
// bindings can be read by name even when window has no matching property.
declare global {
  const COD2X_TITLE: string
  const COD2_CODX_147: boolean
  const GameLaunch: {
    remember(address: string, map?: string | null, mode?: string | null): void
    prepare(): {
      args: Array<string>
      home: string
      scope: string
      relay: string | null
      address: string | null
      reloaded?: boolean
      copied?: boolean
      password?: string
      hosted?: string
      loadout?: string
      commit(): void
    } | null
    scope: string
    settings(options?: unknown): LaunchPreferences
    /** The extra options as the game gets them. Throws with the reason when it can't take one. */
    launchOptions(text: string): ReadonlyArray<ReadonlyArray<string>>
    launch(
      address: string | null,
      options: LaunchPreferences,
      folder: string,
      relay: string | null,
      password?: string,
      recording?: WatchedRecording,
      hosted?: string,
      loadout?: string
    ): void
    cancelStart(gameURL: string): string
    readList(name: "favorites" | "recent"): Array<string>
    invitation(hash: string): ServerState["invite"]
    siteRelay(preferred: string | null, signal?: AbortSignal): Promise<string | null>
  }
  const GameConfig: {
    /** The settings a new profile starts with, by console name. */
    readonly firstRun: Readonly<Record<string, string>>
    read(file: File): Promise<PlayerConfig>
    summary(config: PlayerConfig): string
    pending(scope: string): (PlayerConfig & { read?: boolean; saved?: boolean; applied(): void }) | null
  }
  const HostedAssets: {
    download(name: string, options: RequestInit): Promise<Response>
    load(
      files: Manifest["files"],
      mount: (file: Manifest["files"][number], bytes?: Uint8Array) => void,
      progress: (done: number, total: number, name: string) => void,
      diskBacked: boolean
    ): Promise<void>
    diskDirectory: string
    manifest(directory?: URL): Promise<Manifest | null>
  }
  const Cod2Fs: {
    readonly OPFS_ROOT: string
    forgetHandle(): Promise<void>
    requestHandlePermission(handle: FileSystemDirectoryHandle): Promise<PermissionState>
    folderOpens(handle: FileSystemDirectoryHandle): Promise<boolean>
    discardAbandonedProfileWrites(home: FileSystemDirectoryHandle): Promise<void>
    hasFsAccess(): boolean
    hasOpfs(): boolean
    /** Whether the browser refused a file. Its storage or the player's folder can be meant. */
    refusedStorage(error: unknown): boolean
    /** Keeps a small file for a moment: 'room' is a full disk, 'refused' any other reason. */
    tryStorage(): Promise<"fine" | "room" | "refused">
    pickDirectory(): Promise<FileSystemDirectoryHandle>
    opfsHomeDir(create: boolean): Promise<FileSystemDirectoryHandle>
    /** Puts the player's own loadout back after a join that chose another. Only with the game's lock. */
    settleConnection(home: FileSystemDirectoryHandle, keep?: string): Promise<boolean>
    /** Removes the copy a recording was watched from, unless the game that starts now needs it. Only with the game's lock. */
    settleWatched(home: FileSystemDirectoryHandle, keep?: boolean): Promise<boolean>
    advancedBinds(home: FileSystemDirectoryHandle): Promise<string | null>
    getSavedHandle(): Promise<FileSystemDirectoryHandle | undefined>
    queryHandlePermission(handle: FileSystemDirectoryHandle): Promise<PermissionState>
    inspectInstall(handle: FileSystemDirectoryHandle): Promise<{ files: Array<FileEntry & { file: File }> }>
    getCacheMeta(): Promise<Install | null>
    readCached(file: FileEntry): Promise<File>
    clearCache(): Promise<void>
    enumerateInstall(
      handle: FileSystemDirectoryHandle,
      options?: Pick<CopyOptions, "check">
    ): Promise<{ files: Array<FileEntry & { file: File }> }>
    ingestHandle(handle: FileSystemDirectoryHandle, progress: OnCopy, options?: CopyOptions): Promise<Install>
    folderFiles(files: ArrayLike<File>): Array<ImportFile>
    cacheFolderFiles(entries: Array<ImportFile>, progress: OnCopy, options?: CopyOptions): Promise<Install>
    /** The player's own copy on its way from Steam, until it is whole. */
    download: {
      /** Its folder in the browser's private storage. */
      directory: string
      wanted(path: string): boolean
      /** Makes the checked files the installation, without a second copy. */
      adopt(files: ReadonlyArray<FileEntry>): Promise<Install>
      /** How far an unfinished one got, as an earlier visit left it. Not checked. */
      note(): Promise<JsonValue>
      keepNote(note: SteamNote): Promise<void>
      discard(): Promise<void>
    }
    /** The files of servers hosted in this browser, and their logs. */
    hosted: {
      space(): Promise<number>
      records(): Promise<Array<[id: string, record: HostedRecord]>>
      /** Runs one change alone, whatever tab it comes from. */
      change<Result>(
        task: (change: {
          records(): Promise<Array<[id: string, record: HostedRecord]>>
          /** Copies a file. Gives its name for a record. */
          add(file: Blob): Promise<string>
          set(id: string, record: HostedRecord): Promise<void>
          delete(id: string): Promise<void>
        }) => Promise<Result>
      ): Promise<Result>
      read(name: string): Promise<File>
      log(id: string): Promise<string | undefined>
    }
    /** CoD2x's own menus and icons. The game page puts them in place. */
    rawMouse(home: FileSystemDirectoryHandle | null | undefined, script?: string): Promise<string | null>
    putRawMouseRight(home: FileSystemDirectoryHandle): Promise<void>
    cod2xFiles: {
      place(home: FileSystemDirectoryHandle, wanted: boolean): Promise<void>
      placed(home: FileSystemDirectoryHandle): Promise<string | null>
      readonly menuPaths?: Array<string>
      isIn(files: ReadonlyArray<{ path: string }>): boolean
      read(): Promise<File | null>
      keep(file: Blob, signal?: AbortSignal): Promise<void>
      /** False while the game runs, with nothing removed. */
      remove(): Promise<boolean>
    }
  }
  class PlayerKeyStore {
    load(): Promise<string>
    save(value: string): Promise<void>
    forget(): Promise<void>
  }
  class ServerPasswords {
    take(id: string): Promise<string>
    takeJoin(id: string): Promise<{ password: string; keep: boolean }>
    answered(address: string, join: { password: string; keep: boolean }, right: boolean): Promise<void>
    load(address: string): Promise<string>
    save(address: string, password: string): Promise<void>
    forget(address: string): Promise<void>
    /** Keep a password, or a server to host, for one start of the game. The launch request carries only the name
     *  this returns. With `keep` the game page saves a password for its server, once that has let the player in. */
    hand(text: string, keep?: boolean): Promise<string>
  }
  class HostedPasswords {
    load(id: string): Promise<{ join: string; admin: string } | null>
    save(id: string, passwords: { join: string; admin: string }): Promise<void>
    forget(id: string): Promise<void>
  }
  const CoD2GameTransport: new () => GameTransport
  const LauncherServers: new (
    transport: InstanceType<typeof CoD2GameTransport>,
    extended: boolean,
    changed: (message?: string) => void
  ) => Directory
}

// Read on demand. A script retry can finish after this module loads, and
// browsers that block storage can throw on access to either storage getter.
export const pageEnv = {
  get GameLaunch() {
    return GameLaunch
  },
  get GameConfig() {
    return GameConfig
  },
  get HostedAssets() {
    return HostedAssets
  },
  get Cod2Fs() {
    return Cod2Fs
  },
  get LauncherServers() {
    return LauncherServers
  },
  get CoD2GameTransport() {
    return CoD2GameTransport
  },
  get FileSystemFileHandle() {
    return typeof FileSystemFileHandle === "undefined" ? undefined : FileSystemFileHandle
  },
  get PlayerKeyStore() {
    return typeof PlayerKeyStore === "undefined" ? undefined : PlayerKeyStore
  },
  get ServerPasswords() {
    return ServerPasswords
  },
  get HostedPasswords() {
    return HostedPasswords
  },
  get location() {
    return globalThis.location
  },
  get history() {
    return globalThis.history
  },
  get document() {
    return globalThis.document
  },
  get navigator() {
    return globalThis.navigator
  },
  get Element() {
    return globalThis.Element
  },
  get AbortController() {
    return globalThis.AbortController
  },
  get localStorage() {
    return globalThis.localStorage
  },
  get indexedDB() {
    return globalThis.indexedDB
  },
  get caches() {
    return globalThis.caches
  },
  get sessionStorage() {
    return globalThis.sessionStorage
  },
  get matchMedia() {
    return globalThis.matchMedia?.bind(globalThis)
  },
  get fetch() {
    return globalThis.fetch.bind(globalThis)
  },
  get setTimeout() {
    return globalThis.setTimeout.bind(globalThis)
  },
  get clearTimeout() {
    return globalThis.clearTimeout.bind(globalThis)
  },
}
