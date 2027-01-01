import type { JsonValue } from "../core/json.ts"
import { isObject, isJsonArray, parseJson } from "../core/json.ts"
/* Servers > Hosting: the servers a player keeps in this browser. The list is in plain storage and never holds a
 * password; those are encrypted, by server (HostedPasswords). Every change reads the stored list first, so two tabs
 * can edit different servers. Nothing is contacted before a server starts, but for zPAM's list of releases once a
 * server has its rules. */
import type { GameEdition } from "../core/game-settings.ts"
import {
  activeMod,
  customMaps,
  hostedFileId,
  hostedMapName,
  missingModMessage,
  serverGameTypes,
} from "../core/hosted-content.ts"
import type { HostedContent, HostedFile } from "../core/hosted-content.ts"
import { gameTypes, matchModes, newHostedServer, randomPassword } from "../core/hosted-server.ts"
import type { HostedServer } from "../core/hosted-server.ts"
import type { ServerStart } from "./server-start.ts"
import {
  exportName,
  exportServer,
  isMapName,
  safePassword,
  safeValue,
  serverConfig,
} from "../core/hosting-config.ts"
import { HostingFileError, replaceQuestion, withFile, withMod, withoutFile } from "../core/hosting-files.ts"
import { passwordProblem } from "../core/server-address.ts"
import { utf8Bytes } from "../core/bytes.ts"
import { zipFile } from "../core/zip.ts"
import { archiveRoom } from "./hosting-list.ts"
import type { ZpamRelease } from "../core/zpam-release.ts"
import { pageEnv } from "./env.ts"
import { HostedFiles, inspectSource } from "./hosting-files.ts"
import type { HostingSource, StoredFiles } from "./hosting-files.ts"
import type { HostActions, HostState } from "../components/host-panel.tsx"
import { findZpam, getZpam } from "./hosting-zpam.ts"
import { ReleaseReplacedError } from "./release-files.ts"
import { StorageError, saving, wordsOf } from "./storage-words.ts"

/** The games a browser can host for others. The game page and the relay keep the same list. */
export const hostEngines: ReadonlyArray<GameEdition> = ["original", "cod2x"]
/** What the game a server runs is called: by the game page that opens it, and in usage data. */
const hostedGames = {
  original: { edition: "stock", name: "Original 1.3", extended: false },
  cod2x: { edition: "cod2x", name: "CoD2x", extended: true },
} as const satisfies Record<GameEdition, { edition: "stock" | "cod2x"; name: string; extended: boolean }>
export type HostedGame = (typeof hostedGames)[GameEdition]
/** How a server starts: in the player's game, so Start opens it. When a server runs beside the game, this is what changes. */
export const hostStart = {
  label: "Start and Play",
  hint: "The game opens here, with you as the first player.",
}
export const playerCounts = [2, 4, 6, 8, 10, 12, 14, 16, 20, 24, 32]
export const nameLength = 64
export const passwordLength = 32

export type HostPhase =
  | { at: "stopped" | "starting" | "running" }
  /** The site refused or didn't answer, or the server ended with an error. */
  | { at: "failed"; why: "busy" | "limit" | "offline" | "error" }
  /** The game started without it, or could not go on with a later map. */
  | ({ at: "failed"; why: "start" | "map" } & ServerStart)
  /** The page was reloaded while it ran. */
  | { at: "reloaded" }
  /** It runs in another tab of this browser. */
  | { at: "elsewhere" }

export type ZpamState =
  | { at: "missing"; version?: string; bytes?: number; problem?: string }
  | { at: "getting"; version: string; bytes: number; received: number }
  /** `newer` is a version its project has released since. */
  | { at: "ready"; version: string; newer?: string; problem?: string }
type ZpamLine = 3 | 4

/** What the game page needs to run a saved server. It travels only through the encrypted store. */
export interface HostedStart {
  id: string
  name: string
  config: string
  /** The mod's folder, or empty. */
  mod: string
  listed: boolean
  /** Every file by its path in a game folder, with its name in this browser's storage. */
  files: StoredFiles
  /** What its own maps and its game type are called, by their lower-case keys. */
  names: Record<string, string>
  /** Words that the server's log must never show. */
  secrets: Array<string>
}

/** Why a server can't be started as it is. */
export type Blocker =
  | "edition"
  | "password"
  | "lost"
  | "mod"
  | "zpam"
  | "second"
  | "elsewhere"
  | "game"
  | "room"

export interface HostingState {
  open: boolean
  servers: Array<HostedServer>
  /** The server shown, or null while the new one is in front. */
  selection: string | null
  /** A new server, not saved yet. */
  draft: HostedServer | null
  /** The running server whose settings are shown. */
  editing: string | null
  phases: Record<string, HostPhase>
  contents: Record<string, HostedContent>
  zpam: Partial<Record<ZpamLine, ZpamState>>
  /** The passwords or the files are still being read. */
  reading: boolean
  /** Files are being copied into this browser. */
  copying: boolean
  /** Why the last file wasn't added. */
  filesProblem: { title: string; detail: string } | null
  /** Servers whose password to join this browser no longer has. */
  lost: Array<string>
  /** The server that runs beside this page, as it is now. One in the game has the game page's own panel instead. */
  live: LiveServer | null
}
export interface LiveServer {
  host: HostState
  /** When it was reachable first, or 0 before that. */
  since: number
  log: ReadonlyArray<string>
}
/** What a server beside this page can be told: what the game page's panel does, to end it, and to play on it. */
export interface LiveControl extends Pick<HostActions, "open" | "nextMap" | "kick"> {
  end(): void
  join(): void
}
/** Something to save as a file on this computer. */
export interface Download {
  name: string
  data: Blob
}

/* What plain storage holds of a server. */
type SavedServer = Omit<HostedServer, "joinPassword" | "adminPassword"> & {
  /** It has a password to join. Without it the server must not start: it would be open to everyone. */
  locked: boolean
  /** When its passwords were kept, 0 when they could not be. */
  saved: number
  /** When its custom files last changed, so that another tab reads them again. */
  files: number
}
interface Passwords {
  join: string
  admin: string
}

interface Environment {
  GameLaunch: Pick<typeof GameLaunch, "scope">
  HostedPasswords: new () => Pick<HostedPasswords, "load" | "save" | "forget">
  ServerPasswords: new () => Pick<ServerPasswords, "hand">
  Cod2Fs: Pick<typeof Cod2Fs, "hosted" | "refusedStorage" | "tryStorage">
  localStorage: Pick<Storage, "getItem" | "setItem">
  sessionStorage: Pick<Storage, "getItem" | "removeItem">
  location: Pick<Location, "hash" | "href">
  navigator: { locks?: Pick<LockManager, "query"> }
  fetch: typeof fetch
  setTimeout: (task: () => void, delay: number) => void
}
interface Options {
  env?: Environment
  notify: (message: string) => void
  /** Opens a server's own game with what the encrypted store holds of it under this name. */
  play?: (handed: string, game: HostedGame) => void
  /** The games this site has. A server of another one would start as something else than it says. */
  games?: ReadonlyArray<GameEdition>
  /** Whether the game runs in another tab. The two would write to the same player files, so a server here has to wait. */
  gameTab?: { readonly state: { readonly running: boolean }; subscribe(listener: () => void): void }
}

const empty: HostedContent = []
/** Whether the server's config takes this password as it is typed, and players can type it to join. */
export const passwordFits = (password: string) =>
  safePassword(password) === password && passwordProblem(password) === null
const stopped: HostPhase = { at: "stopped" }
/** The lock that a running server's page holds (src/web/game_host.js). */
const runLock = "cod2-hosting:"
/** zPAM 4 is made for CoD2x, 3 for the original game. */
const zpamLine = (server: Pick<HostedServer, "engine">): ZpamLine => (server.engine === "cod2x" ? 4 : 3)

const text = (field: unknown, fallback: string, limit: number) =>
  typeof field === "string" ? field.slice(0, limit) : fallback

/* One saved server, or null when it is not one. A value this version doesn't know becomes the default. */
function readServer(saved: JsonValue): SavedServer | null {
  if (!isObject(saved)) {
    return null
  }
  const { joinPassword: _join, adminPassword: _admin, ...base } = newHostedServer("", "original")

  if (typeof saved.id !== "string" || !/^[\w-]{1,64}$/.test(saved.id)) {
    return null
  }
  const rotation = Array.isArray(saved.maps)
    ? [...new Set(saved.maps.filter((map) => typeof map === "string" && isMapName(map)))]
    : []
  const mod = text(saved.mod, "", 32),
    gameType = text(saved.gameType, base.gameType, 64)
  return {
    ...base,
    id: saved.id,
    name: text(saved.name, "", nameLength),
    engine: saved.engine === "cod2x" ? "cod2x" : "original",
    reach: saved.reach === "listed" ? "listed" : "network",
    players: playerCounts.find((count) => count === saved.players) ?? base.players,
    rules: saved.rules === "zpam" ? "zpam" : "public",
    gameType:
      (mod && isMapName(gameType)) || gameTypes.some((type) => type.id === gameType)
        ? gameType
        : base.gameType,
    friendlyFire: saved.friendlyFire === true,
    matchMode: matchModes.find((mode) => mode.id === saved.matchMode)?.id ?? base.matchMode,
    maps: rotation.length ? rotation : base.maps,
    mod,
    allowDownload: saved.allowDownload !== false,
    downloadAddress: text(saved.downloadAddress, "", 256),
    locked: saved.locked === true,
    saved: typeof saved.saved === "number" ? saved.saved : 0,
    files: typeof saved.files === "number" ? saved.files : 0,
  }
}

const endingText = (value: unknown) => (typeof value === "string" && value ? value : undefined)

export class Hosting {
  readonly env
  readonly key
  readonly notify
  readonly play
  readonly games: ReadonlyArray<GameEdition>
  private readonly gameTab: Options["gameTab"]
  readonly listeners = new Set<() => void>()
  state: HostingState = {
    open: false,
    servers: [],
    selection: null,
    draft: null,
    editing: null,
    phases: {},
    contents: {},
    zpam: {},
    reading: false,
    copying: false,
    filesProblem: null,
    lost: [],
    live: null,
  }
  readonly files
  /** For a server beside this page. */
  control: LiveControl | null = null
  private saved: Array<SavedServer>
  /* The last write failed: the list in memory is the newer one. */
  private ahead = false
  private passwords = new Map<string, Passwords>()
  /* Which save of a server's passwords is in memory. */
  private known = new Map<string, number>()
  private unsaved = new Set<string>()
  private saving: Promise<void> = Promise.resolve()
  private reads = 0
  /* Which state of the servers' files is in memory, and how often this tab changed them. */
  private filesRead = ""
  private fileChanges = 0
  private releases = new Map<ZpamLine, ZpamRelease>()
  private asked = new Set<ZpamLine>()
  /* The archives of the zPAM that is in this browser. */
  private zpamArchives = new Map<ZpamLine, Array<string>>()
  private download: AbortController | null = null

  constructor({ env = pageEnv, notify, play, games = hostEngines, gameTab }: Options) {
    this.env = env
    this.notify = notify
    this.play = play
    this.games = games
    this.gameTab = gameTab
    gameTab?.subscribe(() => this.show())
    this.key = env.GameLaunch.scope + "hosting"
    this.files = new HostedFiles(env)
    this.saved = this.stored() ?? []
    this.show({ selection: this.saved[0]?.id ?? null })
  }

  subscribe(listener: () => void) {
    this.listeners.add(listener)
    return () => this.listeners.delete(listener)
  }
  private show(patch: Partial<HostingState> = {}) {
    const next = { ...this.state, ...patch }
    next.servers = this.saved.map(({ locked: _locked, saved: _saved, files: _files, ...server }) => {
      const { join = "", admin = "" } = this.passwords.get(server.id) ?? {}
      return { ...server, joinPassword: join, adminPassword: admin }
    })
    const has = (id: string | null) => next.servers.some((server) => server.id === id)
    if (!has(next.selection)) {
      next.selection = next.draft ? null : (next.servers[0]?.id ?? null)
    }
    if (!has(next.editing)) {
      next.editing = null
    }
    next.lost = next.lost.filter(has)
    this.state = next
    for (const listener of this.listeners) {
      listener()
    }
  }

  /* The stored list, or null when this browser doesn't give it. */
  private stored(): Array<SavedServer> | null {
    if (this.ahead) {
      return null
    }
    try {
      const list = parseJson(this.env.localStorage.getItem(this.key) || "[]")
      if (!isJsonArray(list)) {
        return null
      }
      const servers = new Map(
        list
          .map(readServer)
          .filter((server) => server !== null)
          .map((server) => [server.id, server])
      )
      return [...servers.values()]
    } catch {
      return null
    }
  }
  private change(edit: (servers: Array<SavedServer>) => Array<SavedServer>, patch?: Partial<HostingState>) {
    this.saved = edit(this.stored() ?? this.saved)
    try {
      this.env.localStorage.setItem(this.key, JSON.stringify(this.saved))
      this.ahead = false
    } catch {
      this.ahead = true
      this.notify("Your servers couldn’t be saved in this browser. They are kept until you close this page.")
    }
    this.show(patch)
  }

  /* Follow the address bar. The passwords and the files are read when the page is first shown. */
  navigate() {
    const open = this.env.location.hash === "#hosting"
    if (open !== this.state.open) {
      this.show({ open })
    }
    if (open) {
      this.read()
    }
  }
  private read() {
    this.readEnding()
    void this.readPasswords()
    void this.readFiles()
    void this.followRuns(8)
  }
  /* Another tab changed the list, or a server started or ended there. The page can also be back from the browser's
     history, where a start had left it. */
  reload(key: string | null) {
    if (key === this.key + "-run") {
      return void this.followRuns()
    }
    if (key !== null && key !== this.key) {
      return
    }
    this.saved = this.stored() ?? this.saved
    const phases = Object.fromEntries(
      Object.entries(this.state.phases).filter(([, { at }]) => at !== "starting" || this.control)
    )
    this.show({ phases })
    if (this.state.open) {
      this.read()
    }
  }
  /* Everything was removed from this browser: nothing that was only in memory comes back. */
  startOver() {
    this.cancelZpam()
    this.ahead = false
    for (const memory of [this.passwords, this.known, this.unsaved, this.asked]) {
      memory.clear()
    }
    this.fileChanges++
    this.filesRead = ""
    this.saved = this.stored() ?? []
    this.show({
      draft: null,
      editing: null,
      selection: this.saved[0]?.id ?? null,
      phases: {},
      contents: {},
      zpam: {},
      lost: [],
      filesProblem: null,
    })
    if (this.state.open) {
      this.read()
    }
  }
  private setPhase(id: string, phase: HostPhase) {
    this.show({ phases: { ...this.state.phases, [id]: phase } })
  }

  /** Which servers run in another tab. The game page that this one follows can still hold its lock for a moment, so a
      page that opens asks again before it says so. */
  async followRuns(again = 0) {
    const locks = await this.env.navigator.locks?.query().catch(() => null)
    if (!locks) {
      return
    }
    const held = new Set(locks.held?.map(({ name }) => name))
    const phases = { ...this.state.phases }
    let wait = false
    for (const { id } of this.saved) {
      if (["starting", "running"].includes(this.phase(id).at)) {
        continue
      }
      if (held.has(runLock + id) && again && this.phase(id).at !== "elsewhere") {
        wait = true
      } else if (held.has(runLock + id)) {
        phases[id] = { at: "elsewhere" }
      } else if (this.phase(id).at === "elsewhere") {
        phases[id] = stopped
      }
    }
    this.show({ phases })
    if (wait) {
      this.env.setTimeout(() => void this.followRuns(again - 1), 500)
    }
  }
  /* The game page's note about a server that ended without being stopped. It is told once. */
  private readEnding() {
    const key = this.key + "-ended"
    try {
      const note = this.env.sessionStorage.getItem(key)
      if (!note) {
        return
      }
      this.env.sessionStorage.removeItem(key)
      const ending = parseJson(note)
      if (!isObject(ending)) {
        return
      }
      const { id, error, start, map, name, damaged } = ending

      const lost = { map: endingText(map), name: endingText(name), damaged: damaged === true }
      if (typeof id !== "string" || !this.saved.some((server) => server.id === id)) {
        return
      }
      this.setPhase(
        id,
        start
          ? { at: "failed", why: "start", ...lost }
          : error && lost.map
            ? { at: "failed", why: "map", ...lost }
            : error
              ? { at: "failed", why: "error" }
              : { at: "reloaded" }
      )
      this.select(id)
    } catch {
      /* Only the note is lost. */
    }
  }

  private async readPasswords() {
    const due = this.saved.filter((server) => this.known.get(server.id) !== server.saved)
    if (!due.length) {
      return
    }
    for (const server of due) {
      this.known.set(server.id, server.saved)
    }
    this.reads++
    this.show({ reading: true })
    const store = new this.env.HostedPasswords()
    await Promise.all(
      due.map(async ({ id, saved, locked }) => {
        const kept = saved ? await store.load(id).catch(() => null) : null
        // Typed in this tab, or saved again in the other one, while this was read.
        if (this.unsaved.has(id) || this.known.get(id) !== saved) {
          return
        }
        if (kept) {
          this.passwords.set(id, { join: String(kept.join ?? ""), admin: String(kept.admin ?? "") })
        } else {
          this.passwords.delete(id)
        }
        const lost = this.state.lost.filter((other) => other !== id)
        this.state = { ...this.state, lost: locked && !kept?.join ? [...lost, id] : lost }
      })
    )
    this.reads--
    this.show({ reading: this.reads > 0 })
  }
  private keepPasswords(id: string, passwords: Passwords) {
    this.passwords.set(id, passwords)
    this.unsaved.add(id)
    this.saving = this.saving.then(async () => {
      // One write for everything typed since the last one.
      const latest = this.passwords.get(id)
      if (!this.unsaved.has(id) || !latest) {
        return
      }
      let saved = 0
      try {
        await new this.env.HostedPasswords().save(id, latest)
        saved = Date.now()
      } catch {
        this.notify(
          "The passwords couldn’t be saved in this browser. They are kept until you close this page."
        )
      }
      // More was typed meanwhile: its own turn is next.
      if (this.passwords.get(id) !== latest) {
        return
      }
      this.unsaved.delete(id)
      this.known.set(id, saved)
      this.change((servers) =>
        servers.map((server) => (server.id === id ? { ...server, locked: !!latest.join, saved } : server))
      )
    })
    return this.saving
  }

  /* Every server's files. The rules need them before a server with a mod can start. */
  private async readFiles() {
    const stamp = this.filesStamp()
    if (stamp === this.filesRead) {
      return
    }
    this.filesRead = stamp
    const { draft } = this.state,
      changes = this.fileChanges
    this.reads++
    this.show({ reading: true })
    const found = await this.files
      .all(new Set([...this.saved.map(({ id }) => id), ...(draft ? [draft.id] : [])]))
      .catch(() => null)
    this.reads--
    // A file added meanwhile is newer than what was read.
    const contents =
      found && changes === this.fileChanges
        ? Object.fromEntries([...found].map(([id, { content }]) => [id, content]))
        : this.state.contents
    this.show({ contents, reading: this.reads > 0 })
  }
  private filesStamp() {
    return this.saved.map(({ id, files }) => id + ":" + files).join()
  }

  phase(id: string) {
    return this.state.phases[id] ?? stopped
  }
  content(id: string) {
    return this.state.contents[id] ?? empty
  }
  /** The server in front: the new one, or the chosen one. */
  current() {
    const { draft, selection, servers } = this.state
    return selection === null ? draft : (servers.find((server) => server.id === selection) ?? null)
  }
  private server(id: string) {
    const { draft, servers } = this.state
    return draft?.id === id ? draft : (servers.find((server) => server.id === id) ?? null)
  }
  zpam(server: HostedServer): ZpamState {
    return this.state.zpam[zpamLine(server)] ?? { at: "missing" }
  }
  /** The server that runs in this tab. A tab runs one. */
  running() {
    return this.state.servers.find(({ id }) => ["starting", "running"].includes(this.phase(id).at)) ?? null
  }
  /** How many custom archives a server has, and how many the original game has room for. */
  room(server: HostedServer) {
    return archiveRoom(server, this.content(server.id), this.zpamArchives.get(zpamLine(server)))
  }
  blocker(server: HostedServer): Blocker | null {
    const running = this.running()
    if (running && running.id !== server.id) {
      return "second"
    }
    if (this.phase(server.id).at === "elsewhere") {
      return "elsewhere"
    }
    if (this.gameTab?.state.running) {
      return "game"
    }
    if (!this.games.includes(server.engine)) {
      return "edition"
    }
    if (this.state.lost.includes(server.id)) {
      return "lost"
    }
    if (!passwordFits(server.joinPassword) || !passwordFits(server.adminPassword)) {
      return "password"
    }
    if (missingModMessage(server, this.content(server.id)) !== null) {
      return "mod"
    }
    if (server.rules === "zpam" && this.zpam(server).at !== "ready") {
      return "zpam"
    }
    const { files, fit } = this.room(server)
    if (server.engine === "original" && fit < files) {
      return "room"
    }
    return null
  }

  select(id: string | null) {
    this.show({ selection: id, editing: null })
  }
  edit(id: string | null) {
    this.show({ editing: id })
  }

  /* A name no saved server has: "My Server", then "My Server 2". */
  private freeName(base: string) {
    const names = new Set(this.saved.map((server) => server.name.toLowerCase()))
    let name = base
    for (let count = 2; names.has(name.toLowerCase()); count++) {
      name = `${base} ${count}`
    }
    return name
  }
  /* A new server that was already begun is shown again, not replaced. */
  create() {
    const draft = this.state.draft ?? {
      ...newHostedServer(crypto.randomUUID(), this.games[0]),
      name: this.freeName("My Server"),
    }
    this.show({ draft, selection: null, editing: null })
  }
  cancelDraft() {
    const { draft } = this.state
    if (draft) {
      this.dropFiles(draft.id)
    }
    this.show({ draft: null, selection: this.state.selection ?? this.saved[0]?.id ?? null })
  }
  private dropFiles(id: string) {
    if (!this.content(id).length) {
      return
    }
    const { [id]: _gone, ...contents } = this.state.contents
    this.show({ contents })
    // What can't be deleted now goes with the next change, or when it is a day old.
    this.files.forget(id).catch(() => {})
  }

  /** Change the server in front. A saved one is saved at once, a running one uses it the next time it starts. */
  update(id: string, patch: Partial<Omit<HostedServer, "id">>) {
    if (this.state.draft?.id === id) {
      return this.show({ draft: { ...this.state.draft, ...patch } })
    }
    const server = this.state.servers.find((one) => one.id === id)
    if (!server) {
      return
    }
    const { joinPassword, adminPassword, ...rest } = patch
    if ((joinPassword !== undefined || adminPassword !== undefined) && !this.state.reading) {
      if (joinPassword !== undefined) {
        this.state = { ...this.state, lost: this.state.lost.filter((other) => other !== id) }
      }
      void this.keepPasswords(id, {
        join: joinPassword ?? server.joinPassword,
        admin: adminPassword ?? server.adminPassword,
      })
    }
    if (Object.keys(rest).length) {
      this.change((servers) => servers.map((one) => (one.id === id ? { ...one, ...rest } : one)))
    } else {
      this.show()
    }
  }
  /** A server always has a name once its field is left. */
  finishName(id: string) {
    const server = this.current()
    if (server?.id === id && !safeValue(server.name)) {
      this.update(id, { name: this.freeName("My Server") })
    }
  }

  /* The rotation of the server in front. It always keeps one map. */
  addMap(map: string) {
    const server = this.current()
    if (server && isMapName(map) && !server.maps.includes(map)) {
      this.update(server.id, { maps: [...server.maps, map] })
    }
  }
  removeMap(map: string) {
    const server = this.current()
    if (server && server.maps.length > 1) {
      this.update(server.id, { maps: server.maps.filter((other) => other !== map) })
    }
  }
  /** Put a map in another map's place. Gives its new place, or null when nothing moved. */
  moveMap(map: string, place: number) {
    const server = this.current(),
      from = server?.maps.indexOf(map) ?? -1
    if (!server || from < 0 || place === from || place < 0 || place >= server.maps.length) {
      return null
    }
    const maps = server.maps.toSpliced(from, 1).toSpliced(place, 0, map)
    this.update(server.id, { maps })
    return place
  }
  /** The mod the server starts with. A game type that only the old one had goes back to the first. */
  chooseMod(mod: string) {
    const server = this.current()
    if (server) {
      this.update(server.id, withMod(server, this.content(server.id), mod))
    }
  }

  /** Copy chosen maps and mods into the server in front, one after the other. The first problem stops it. */
  async addFiles(
    sources: ReadonlyArray<HostingSource>,
    ask: (question: { title: string; message: string }) => Promise<boolean>
  ) {
    const id = this.current()?.id
    if (!id || !sources.length || this.state.copying) {
      return
    }
    this.show({ copying: true, filesProblem: null })
    let name = ""
    try {
      for (const source of sources) {
        name = source.name
        const chosen = await inspectSource(source)
        const there = this.content(id).find((file) => hostedFileId(file) === hostedFileId(chosen.file))
        if (there && this.running()?.id === id) {
          throw new HostingFileError("inUse", there.name)
        }
        if (there && !(await ask(replaceQuestion(chosen.file, there)))) {
          continue
        }
        const server = this.server(id)
        if (!server) {
          return
        }
        const content = await this.files.add(server, chosen)
        const now = this.server(id)
        if (!now) {
          return void this.files.forget(id).catch(() => {})
        }
        this.filesChanged(withFile(now, content, chosen.file).server, content)
      }
    } catch (error) {
      this.show({
        filesProblem:
          error instanceof HostingFileError
            ? { title: error.title, detail: error.detail }
            : {
                title: `“${name}” couldn’t be copied.`,
                detail:
                  error instanceof StorageError
                    ? error.message
                    : "This browser didn’t take the file. Try again, or free some space first.",
              },
      })
    } finally {
      this.show({ copying: false })
    }
  }
  /** Delete this browser's copy of a file, with what only it brought: its maps, its game types, the mod itself. */
  async removeFile(file: HostedFile) {
    const server = this.current()
    if (!server || this.state.copying || this.running()?.id === server.id) {
      return
    }
    this.show({ copying: true, filesProblem: null })
    try {
      const content = await this.files.remove(server, file)
      const now = this.server(server.id)
      if (now) {
        this.filesChanged(withoutFile(now, [...content, file], file).server, content)
      }
    } catch (error) {
      const why = error instanceof StorageError ? error.message : "Try again."
      this.show({
        filesProblem: { title: `“${file.name}” couldn’t be removed.`, detail: "Nothing was changed. " + why },
      })
    } finally {
      this.show({ copying: false })
    }
  }
  clearFilesProblem() {
    if (this.state.filesProblem) {
      this.show({ filesProblem: null })
    }
  }
  private filesChanged(server: HostedServer, content: HostedContent) {
    this.fileChanges++
    const contents = { ...this.state.contents, [server.id]: content }
    if (this.state.draft?.id === server.id) {
      return this.show({ contents, draft: server })
    }
    const { id, mod, gameType, maps } = server
    this.change(
      (servers) =>
        servers.map((one) =>
          one.id === id ? { ...one, mod, gameType, maps, files: Math.max(Date.now(), one.files + 1) } : one
        ),
      { contents }
    )
    this.filesRead = this.filesStamp()
  }
  /** One .zip with a server's files, for the player's own web server or another computer. */
  async downloadFiles(id: string, forPlayers = false): Promise<Download | null> {
    const server = this.server(id)
    if (!server) {
      return null
    }
    try {
      return { name: exportName(server) + "-files.zip", data: await this.files.zip(id, forPlayers) }
    } catch (error) {
      this.notify(
        error instanceof RangeError
          ? "These files are too large for one .zip, which holds up to 4 GB."
          : "The files couldn’t be read from this browser. Try again."
      )
      return null
    }
  }

  private setZpam(line: ZpamLine, zpam: ZpamState) {
    this.show({ zpam: { ...this.state.zpam, [line]: zpam } })
  }
  private gotZpam(line: ZpamLine, version: string, paths: Array<string>) {
    this.zpamArchives.set(
      line,
      paths.flatMap((path) => (/^main\/[^/]+\.iwd$/i.test(path) ? [path.slice("main/".length)] : []))
    )
    this.setZpam(line, { at: "ready", version })
  }
  /** Which zPAM is in this browser, and which one its project offers. Asked once, when a server has its rules. */
  async lookUpZpam(server: Pick<HostedServer, "engine">) {
    const line = zpamLine(server)
    if (this.asked.has(line)) {
      return
    }
    this.asked.add(line)
    const kept = await this.files.zpam(line).catch(() => null)
    if (kept) {
      this.gotZpam(line, kept.version, Object.keys(kept.stored))
    }
    try {
      const release = await findZpam(line, { fetch: this.env.fetch, home: this.env.location.href })
      this.releases.set(line, release)
      const { version, bytes } = release
      if (!kept) {
        this.setZpam(line, { at: "missing", version, bytes })
      } else if (kept.version !== version) {
        this.setZpam(line, { at: "ready", version: kept.version, newer: version })
      }
    } catch (error) {
      // An answer that failed is asked for again the next time.
      this.asked.delete(line)
      if (!kept) {
        this.setZpam(line, { at: "missing", problem: wordsOf(error, "") })
      }
    }
  }
  async getZpam(server: HostedServer) {
    const line = zpamLine(server),
      before = this.zpam(server)
    if (before.at === "getting") {
      return
    }
    if (!this.releases.has(line)) {
      await this.lookUpZpam(server)
    }
    const release = this.releases.get(line)
    if (!release || this.zpam(server).at === "getting") {
      return
    }
    const { version, bytes } = release,
      { signal } = (this.download = new AbortController())
    const getting = (received: number) => this.setZpam(line, { at: "getting", version, bytes, received })
    getting(0)
    try {
      const free = await this.env.Cod2Fs.hosted.space()
      if (bytes > free) {
        throw new HostingFileError("room", "zPAM", bytes, free)
      }
      let shown = 0
      const found = await getZpam(release, {
        fetch: this.env.fetch,
        home: this.env.location.href,
        signal,
        onBytes: (received) => {
          if (received - shown > bytes / 200) {
            getting((shown = received))
          }
        },
      })
      await this.files.keepZpam(line, found)
      this.gotZpam(
        line,
        version,
        found.parts.map(({ path }) => path)
      )
    } catch (error) {
      // The next click asks which version there is.
      if (error instanceof ReleaseReplacedError) {
        this.releases.delete(line)
        this.asked.delete(line)
      }
      const problem = signal.aborted
        ? {}
        : { problem: wordsOf(error, "zPAM couldn’t be downloaded. Try again.") }
      this.setZpam(
        line,
        before.at === "ready"
          ? { ...before, newer: version, ...problem }
          : { at: "missing", version, bytes, ...problem }
      )
    }
  }
  cancelZpam() {
    this.download?.abort()
  }

  private add({ joinPassword, adminPassword, ...server }: HostedServer, patch: Partial<HostingState> = {}) {
    const lost = this.state.lost.includes(server.id)
    // Before the list: whoever reads the new server next gets it with its passwords.
    this.passwords.set(server.id, { join: joinPassword, admin: adminPassword })
    const files = this.content(server.id).length ? Date.now() : 0
    this.change((servers) => [...servers, { ...server, locked: lost || !!joinPassword, saved: 0, files }], {
      ...patch,
      selection: server.id,
    })
    this.filesRead = this.filesStamp()
    if (lost) {
      this.known.set(server.id, 0)
    } else {
      void this.keepPasswords(server.id, { join: joinPassword, admin: adminPassword })
    }
    return server.id
  }
  /** Keep the new server. Gives its id. */
  saveDraft() {
    const { draft } = this.state
    if (!draft) {
      return null
    }
    return this.add(
      {
        ...draft,
        name: safeValue(draft.name) ? draft.name : this.freeName("My Server"),
        adminPassword: draft.adminPassword || randomPassword(),
      },
      { draft: null }
    )
  }
  duplicate(id: string) {
    const server = this.state.servers.find((one) => one.id === id)
    // Its passwords and its files come along, so they have to be read first.
    if (!server || this.state.reading || this.state.copying) {
      return null
    }
    const copy = {
      ...server,
      id: crypto.randomUUID(),
      name: this.freeName(("Copy of " + server.name).slice(0, nameLength - 4)),
    }
    if (this.state.lost.includes(id)) {
      this.state = { ...this.state, lost: [...this.state.lost, copy.id] }
    }
    const content = this.content(id)
    if (content.length) {
      this.fileChanges++
      this.show({ copying: true, contents: { ...this.state.contents, [copy.id]: content } })
      this.files
        .duplicate(id, copy.id)
        .catch((error: unknown) => {
          this.notify(
            "The custom files couldn’t be copied. " +
              (error instanceof StorageError ? error.message : "Add them again.")
          )
          this.show({ contents: { ...this.state.contents, [copy.id]: [] } })
        })
        .finally(() => this.show({ copying: false }))
    }
    return this.add(copy)
  }
  /** Delete a server for good. One that runs is stopped first, by its own button. */
  async remove(id: string) {
    if (["starting", "running", "elsewhere"].includes(this.phase(id).at) || this.state.copying) {
      return false
    }
    this.unsaved.delete(id)
    this.passwords.delete(id)
    this.known.delete(id)
    const { [id]: _phase, ...phases } = this.state.phases,
      { [id]: _content, ...contents } = this.state.contents
    this.fileChanges++
    this.change((servers) => servers.filter((server) => server.id !== id), { phases, contents })
    this.filesRead = this.filesStamp()
    // Its log goes with its files.
    await this.files
      .forget(id)
      .catch(() =>
        this.notify(
          "The server is deleted, but this browser kept its custom files. Clear this site’s data to remove them."
        )
      )
    try {
      // A save under way would put them back.
      await this.saving
      await new this.env.HostedPasswords().forget(id)
    } catch {
      this.notify(
        "The server is deleted, but this browser kept its encrypted passwords. Clear this site’s data to remove them."
      )
    }
    return true
  }

  /** The files to run a server on another computer, in one .zip. */
  async export(
    server: HostedServer,
    { passwords, matchSettings }: { passwords: boolean; matchSettings: boolean }
  ): Promise<Download> {
    const line = zpamLine(server),
      zpam = server.rules === "zpam" && matchSettings ? await this.files.zpam(line).catch(() => null) : null
    const release = this.releases.get(line) ?? null
    const files = exportServer(server, {
      template: zpam?.template ?? null,
      release,
      passwords,
      matchSettings,
      content: this.content(server.id),
    })
    const folder = exportName(server) + "-server",
      modified = new Date()
    const data = await zipFile(
      [...files].map(([name, text]) => ({
        name: `${folder}/${name}`,
        data: utf8Bytes(text),
        modified,
        executable: name.endsWith(".sh"),
      }))
    )
    return {
      name: folder + ".zip",
      data: new Blob([data], { type: "application/zip" }),
    }
  }
  /** What the server said the last time it ran. */
  async log(server: HostedServer): Promise<Download | null> {
    const text =
      this.state.live && this.running()?.id === server.id
        ? this.state.live.log.join("\n") + "\n"
        : await this.env.Cod2Fs.hosted.log(server.id).catch(() => undefined)
    if (!text) {
      this.notify("This browser has no log of that server.")
      return null
    }
    return { name: exportName(server) + "-log.txt", data: new Blob([text], { type: "text/plain" }) }
  }

  /* Whether this site can give a server an address. The same question as the game page's. */
  private async siteHosts() {
    const address = new URL("/match", this.env.location.href)
    if (address.protocol !== "https:") {
      return false
    }
    try {
      const reply = await this.env.fetch(address, {
        method: "HEAD",
        cache: "no-store",
        credentials: "omit",
        redirect: "error",
        referrerPolicy: "no-referrer",
        signal: AbortSignal.timeout(8000),
      })
      return reply.status === 204 && reply.headers.get("X-CoD2-Matches") === "1"
    } catch {
      return false
    }
  }
  private async handoff(server: HostedServer): Promise<HostedStart> {
    const { content, stored } = await this.files.of(server.id)
    const zpam = server.rules === "zpam" ? await this.files.zpam(zpamLine(server)) : null
    const mod = activeMod(server, content)?.name ?? ""
    // Only what the server loads. Its host's own file goes before one of zPAM's with the same name.
    const own = Object.entries(stored).filter(
      ([path]) => path.startsWith("main/") || path.startsWith(mod + "/")
    )
    const names = new Set(own.map(([path]) => path.toLowerCase()))
    return {
      id: server.id,
      name: server.name,
      mod,
      listed: server.reach === "listed",
      // This page alone controls the server, so nobody needs its admin password.
      config: serverConfig({ ...server, adminPassword: "" }, { template: zpam?.template ?? null, content }),
      files: Object.fromEntries([
        ...Object.entries(zpam?.stored ?? {}).filter(([path]) => !names.has(path.toLowerCase())),
        ...own,
      ]),
      names: Object.fromEntries([
        ...customMaps(server, content).map(
          ({ map }) => [map.toLowerCase(), hostedMapName(content, map)] as const
        ),
        ...serverGameTypes(server, content).map(({ id, title }) => [id.toLowerCase(), title] as const),
      ]),
      secrets: [server.joinPassword].filter(Boolean),
    }
  }
  /** Start the server in front, keeping it first when it is new. */
  async start() {
    const server = this.current()
    if (!server || this.state.reading || this.state.copying || this.blocker(server) || this.running()) {
      return
    }
    const id = this.state.selection === null ? this.saveDraft() : server.id
    const saved = this.state.servers.find((one) => one.id === id)
    if (!saved) {
      return
    }
    this.setPhase(saved.id, { at: "starting" })
    if (!(await this.siteHosts())) {
      return this.setPhase(saved.id, { at: "failed", why: "offline" })
    }
    try {
      const start = JSON.stringify(await this.handoff(saved))
      // It holds the password to join, so only the name of an error may be logged.
      const handed = await saving(() => new this.env.ServerPasswords().hand(start), this.env, true)
      // The page is left now. Its last changes come first.
      await this.saving
      if (!this.play) {
        throw Error("This site can’t start a server.")
      }
      this.play(handed, hostedGames[saved.engine])
    } catch (error) {
      this.setPhase(saved.id, stopped)
      this.notify(wordsOf(error, "Allow site storage in this browser to start a server."))
    }
  }
}
