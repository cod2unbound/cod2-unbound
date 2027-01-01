import { mediaFolders } from "../core/media.ts"
import { recordsFolder } from "./configs-door.ts"
import { pageEnv } from "./env.ts"
import { planCache } from "./map-plans.ts"

// Settings › Advanced › Remove Everything. A list by name of all that this site keeps in the browser: what is not on the
// list is not touched, so a new store has to be added here. The CD key goes only when the player says so.

const homeFolder = "home"
const installFolder = "cod2"
const hostedFolder = "hosted-iwd-v1"
/** Maps, mods and zPAM of the servers under Hosting. Which file is whose stands in the first of `plainDatabases`. */
const serverFolder = "hosting"
const serverLock = "cod2-hosting:"
const hostedCache = "cod2-hosted-iwd-v1"
const keyDatabase = "cod2-player-key"
/** The passwords of servers a player joins, and of the matches hosted here. */
const passwordDatabases = ["cod2-server-passwords", "cod2-hosted-passwords"]
/** The folder handle and file list of the install, and the game's own folder in builds that keep it in a database. */
const plainDatabases = ["cod2-web-fs-v1", "/cod2home"]

const recordings = [mediaFolders.demo, mediaFolders.screenshot]
const players = "main/players"

interface RemovalEnvironment {
  readonly navigator: { readonly locks?: LockManager; readonly storage: Pick<StorageManager, "getDirectory"> }
  readonly indexedDB: Pick<IDBFactory, "open" | "deleteDatabase" | "databases">
  readonly caches?: Pick<CacheStorage, "open" | "has" | "delete">
  readonly localStorage: Storage
  readonly sessionStorage: Storage
  readonly GameLaunch: { readonly scope: string }
}

export interface StoredItems {
  readonly game: number
  readonly loadouts: number
  readonly media: number
  /** The files of the servers under Hosting. */
  readonly hosting: number
  /** Maps, mods and logs: all the rest of the game's own folder. */
  readonly rest: number
  readonly passwords: number
}

export interface Removal {
  readonly freed: number
  /** What could not be removed, in the player's words. */
  readonly failed: ReadonlyArray<string>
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

/** Adds up the files under a folder, by the group that `groupOf` gives a path. */
async function measure<Group extends string>(
  folder: FileSystemDirectoryHandle,
  groupOf: (path: string) => Group,
  sums: Map<Group, number>,
  path = ""
): Promise<void> {
  for await (const [name, entry] of folder.entries()) {
    const inner = path === "" ? name : `${path}/${name}`
    if (entry.kind === "directory") {
      await measure(entry, groupOf, sums, inner)
      continue
    }
    const file = await orNull(entry.getFile())
    const group = groupOf(inner)
    if (file) {
      sums.set(group, (sums.get(group) ?? 0) + file.size)
    }
  }
}

const isUnder = (path: string, folder: string): boolean => path.startsWith(`${folder}/`)
const homeGroup = (path: string): "loadouts" | "media" | "rest" =>
  isUnder(path, players) ? "loadouts" : recordings.some((folder) => isUnder(path, folder)) ? "media" : "rest"

async function cachedSize(env: RemovalEnvironment): Promise<number> {
  if (!(await env.caches?.has(hostedCache))) {
    return 0
  }
  const cache = await env.caches?.open(hostedCache)
  let total = 0
  for (const request of (await cache?.keys()) ?? []) {
    total += Number((await cache?.match(request))?.headers.get("Content-Length") ?? 0)
  }
  return total
}

/** How many passwords are kept. A database that isn't there is not made by asking. */
async function passwordCount(env: RemovalEnvironment): Promise<number> {
  const known = await env.indexedDB.databases()
  let total = 0
  for (const name of passwordDatabases) {
    if (known.some((database) => database.name === name)) {
      total += await passwordsIn(env, name)
    }
  }
  return total
}

async function passwordsIn(env: RemovalEnvironment, name: string): Promise<number> {
  const database = await new Promise<IDBDatabase>((resolve, reject) => {
    const request = env.indexedDB.open(name)
    request.onsuccess = () => resolve(request.result)
    request.onerror = () => reject(request.error)
  })
  try {
    if (!database.objectStoreNames.contains("vault")) {
      return 0
    }
    return await new Promise<number>((resolve, reject) => {
      const request = database.transaction("vault", "readonly").objectStore("vault").getAllKeys()
      // One that waits for a single start is no saved password.
      request.onsuccess = () =>
        resolve(request.result.filter((key) => !String(key).startsWith("start:")).length)
      request.onerror = () => reject(request.error)
    })
  } finally {
    database.close()
  }
}

export async function storedItems(env: RemovalEnvironment = pageEnv): Promise<StoredItems> {
  const root = await env.navigator.storage.getDirectory()
  const sums = new Map<"game" | "loadouts" | "media" | "rest" | "hosting", number>()
  for (const name of [installFolder, hostedFolder]) {
    const folder = await orNull(root.getDirectoryHandle(name))
    if (folder) {
      await measure(folder, () => "game", sums)
    }
  }
  const servers = await orNull(root.getDirectoryHandle(serverFolder))
  if (servers) {
    await measure(servers, () => "hosting", sums)
  }
  const records = await orNull(root.getDirectoryHandle(recordsFolder))
  if (records) {
    await measure(records, () => "loadouts", sums)
  }
  const home = await orNull(root.getDirectoryHandle(homeFolder))
  if (home) {
    await measure(home, homeGroup, sums)
  }
  const size = (group: "game" | "loadouts" | "media" | "rest" | "hosting"): number => sums.get(group) ?? 0
  return {
    game: size("game") + (await cachedSize(env)),
    loadouts: size("loadouts"),
    media: size("media"),
    hosting: size("hosting"),
    rest: size("rest"),
    passwords: await passwordCount(env),
  }
}

export const itemsSize = ({ game, loadouts, media, hosting, rest }: StoredItems): number =>
  game + loadouts + media + hosting + rest

/** The launcher's own records: this site's, with the ones of its two game folders. */
const recordNames = (storage: Storage, scope: string): Array<string> =>
  Array.from({ length: storage.length }, (_, index) => storage.key(index) ?? "").filter((name) =>
    name.startsWith(scope.slice(0, -1))
  )

function dropDatabase(env: RemovalEnvironment, name: string): Promise<void> {
  return new Promise((resolve, reject) => {
    const request = env.indexedDB.deleteDatabase(name)
    request.onsuccess = () => resolve()
    request.onerror = () => reject(request.error)
    // Another tab holds it open. The browser deletes it when that tab closes, which is not yet.
    request.onblocked = () => reject(Error("Another tab is still open."))
  })
}

/** Runs `action` while no game, no copy of game files and no change to a server's files can start. Null when one of them runs, or a hosted server. */
async function alone<Result>(env: RemovalEnvironment, action: () => Promise<Result>): Promise<Result | null> {
  const { locks } = env.navigator
  if (!locks) {
    throw Error("This browser can’t tell whether the game is running. Update it, then try again.")
  }
  return locks.request(
    "cod2-player-home",
    { ifAvailable: true },
    async (game) =>
      game &&
      locks.request(
        "cod2-folder-install",
        { ifAvailable: true },
        async (install) =>
          install &&
          locks.request("cod2-hosting-files", { ifAvailable: true }, async (files) => {
            if (!files) {
              return null
            }
            const { held = [] } = await locks.query()
            return held.some(({ name }) => name?.startsWith(serverLock)) ? null : action()
          })
      )
  )
}

/**
 * Removes everything on the list and goes on after a failure, so that one locked file doesn't keep the rest.
 * Answers null, with nothing removed, while the game or a hosted server runs, or files are being copied.
 */
export async function removeEverything(
  withKey: boolean,
  progress: (share: number) => void = () => undefined,
  env: RemovalEnvironment = pageEnv
): Promise<Removal | null> {
  return alone(env, async () => {
    const before = await storedItems(env)
    const root = await env.navigator.storage.getDirectory()
    const folder = (name: string) => orNull(root.removeEntry(name, { recursive: true }))
    const records = (storage: Storage): void => {
      for (const name of recordNames(storage, env.GameLaunch.scope)) {
        storage.removeItem(name)
      }
    }
    const steps: ReadonlyArray<{
      readonly name: string
      readonly run: () => Promise<void | boolean | null>
    }> = [
      { name: "your game files", run: () => folder(installFolder) },
      { name: "your game files", run: () => folder(hostedFolder) },
      { name: "your game files", run: async () => env.caches?.delete(hostedCache) },
      { name: "the maps drawn for your recordings", run: async () => env.caches?.delete(planCache) },
      { name: "loadouts, recordings, screenshots and server downloads", run: () => folder(homeFolder) },
      { name: "the maps and mods of your servers", run: () => folder(serverFolder) },
      { name: "Player Setups and what you shared", run: () => folder(recordsFolder) },
      ...plainDatabases.map((name) => ({
        name: "the list of your game files",
        run: () => dropDatabase(env, name),
      })),
      ...passwordDatabases.map((name) => ({
        name: "saved server passwords",
        run: () => dropDatabase(env, name),
      })),
      ...(withKey ? [{ name: "your CD key", run: () => dropDatabase(env, keyDatabase) }] : []),
      { name: "the settings of this page", run: async () => records(env.localStorage) },
      { name: "the settings of this page", run: async () => records(env.sessionStorage) },
    ]
    const failed = new Set<string>()
    for (const [index, { name, run }] of steps.entries()) {
      await run().catch(() => failed.add(name))
      progress((index + 1) / steps.length)
    }
    const after = await storedItems(env).catch(() => before)
    return { freed: Math.max(0, itemsSize(before) - itemsSize(after)), failed: [...failed] }
  })
}
