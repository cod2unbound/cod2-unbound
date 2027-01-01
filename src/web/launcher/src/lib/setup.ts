/* First visit and Settings › Game Data › Set Up Again: welcome, game files, CD key, name and config, the two questions
 * about reports and usage data in a build that can send them, ready.
 * The file checks and copying are moved from the hand-written setup.js with their rules unchanged; the key step
 * stores the key with the game page's own encrypted key store (player_key.js). The engine loads only on Launch. */
import { missingFiles, room } from "./attention.ts"
import type { LauncherSettings } from "./settings.ts"
import { pageEnv } from "./env.ts"
import { FolderFaultsError, hasArchives, requireArchives } from "./game-archives.ts"
import type { FolderFaults } from "./game-archives.ts"
import { bytes } from "./game-data.ts"
import { normalizeKey, validKey } from "./key.ts"
import { loadoutChoices, unnamed } from "./loadouts.ts"
import type { ReadyFiles } from "./setup-files.ts"
import { gameSize } from "./setup-steam.ts"
import type { SteamSetup, SteamState } from "./setup-steam.ts"
import { siteEstimate } from "./storage-estimate.ts"
import { savingWords, wordsOf } from "./storage-words.ts"

export const stepNames = {
  welcome: "Welcome",
  data: "Game files",
  key: "CD key",
  yours: "Make it yours",
  crash: "Crash reports",
  usage: "Usage data",
  ready: "Ready",
} as const
export type Step = keyof typeof stepNames
const steps = [
  "welcome",
  "data",
  "key",
  "yours",
  "crash",
  "usage",
  "ready",
] as const satisfies ReadonlyArray<Step>

/** The two things a player is asked. Each answer is kept at once and can be changed in Settings. */
export type Question = "crash" | "usage"
export interface Questions {
  /** Which of them this run asks. A build that has nowhere to send to asks nothing. */
  readonly asked: () => ReadonlyArray<Question>
  /** Keeps the answer. False when this browser couldn't. */
  readonly answer: (question: Question, yes: boolean) => boolean
}

/** The game folder the player chose, from either way a browser has to choose one. */
export type GameFolder = { handle: FileSystemDirectoryHandle } | { files: ReadonlyArray<File> }
/** A player profile found in it. */
export interface ProfileOffer {
  readonly id: string
  readonly name: string
  readonly inUse: boolean
  readonly settings: number
  readonly binds: number
}
/** The player's own config on its way to becoming a loadout. */
export interface OwnConfig {
  readonly phase: "reading" | "ready" | "failed"
  readonly problem: string
  /** The file's name, or the profile's. */
  readonly source: string
  /** The name the loadout gets. */
  readonly into: string
  readonly settings: number
  readonly binds: number
  /** The lines that aren't taken over. */
  readonly left: number
  /** The player's name in it, or nothing. */
  readonly playerName: string
}
/** Reads, reviews and writes that config. Its rules are large, so it is loaded when it is needed. */
export interface SetupConfigs {
  readonly own: OwnConfig | null
  subscribe(listener: () => void): () => void
  file(file: File): Promise<void>
  look(folder: GameFolder): Promise<ReadonlyArray<ProfileOffer>>
  profile(id: string): Promise<void>
  clear(): void
  apply(): Promise<string | null>
}
type FolderFiles = { files: Array<{ path?: string; size: number }>; from?: "steam" }
export type ImportFile = { file: File; path: string }
type Selection =
  | { handle: FileSystemDirectoryHandle | FileSystemFileHandle | null }
  | { files: ArrayLike<File> }
type CopyEvent =
  | { phase: "scan" | "done"; bytesTotal?: never }
  | {
      phase: "copy" | "skip" | "progress"
      bytesDone: number
      bytesTotal: number
      fileName: string
      fileIndex: number
      fileCount: number
    }
export type OnCopy = (info: CopyEvent) => void
export interface CopyOptions {
  /** Looks at the files of the folder, and refuses it by throwing. */
  check?(files: ReadonlyArray<{ path: string; file: Blob }>): Promise<void>
  signal?: AbortSignal
}

interface SetupEnvironment {
  GameLaunch: Pick<typeof GameLaunch, "scope">
  HostedAssets: Pick<typeof HostedAssets, "manifest">
  Cod2Fs: Pick<
    typeof Cod2Fs,
    | "getSavedHandle"
    | "hasOpfs"
    | "getCacheMeta"
    | "enumerateInstall"
    | "readCached"
    | "ingestHandle"
    | "folderFiles"
    | "cacheFolderFiles"
    | "opfsHomeDir"
    | "refusedStorage"
    | "tryStorage"
  >
  PlayerKeyStore?: typeof PlayerKeyStore
  location: Pick<Location, "hash">
  localStorage: Pick<Storage, "getItem" | "setItem">
  sessionStorage: Pick<Storage, "getItem">
  document: Pick<Document, "body" | "baseURI" | "createElement">
  navigator: Pick<Navigator, "storage">
  Element: typeof Element
  FileSystemFileHandle?: { readonly prototype: object }
  matchMedia?: typeof matchMedia
}

interface SetupState {
  open: boolean
  steps: ReadonlyArray<Step>
  step: number
  busy: boolean
  view: Step | "copying"
  ready: string
  /** What the step says once it is done. */
  files: ReadyFiles | null
  /** The copy from an earlier visit is whole, which Welcome says. */
  filesHere: boolean
  hosted: boolean
  inspected: boolean
  problem: string
  status: string
  /** `left` is about how many seconds the copy still takes, once that can be told. */
  progress: {
    done: number
    total: number
    file: string
    index: number
    count: number
    left: number | null
  } | null
  /** A folder that isn't the whole game. Without any fault named it has nothing of the game. */
  missing: ({ folder: string } & FolderFaults) | null
  /** What this browser can give this site, when it says. */
  room: number | null
  short: { need: number; room: number } | null
  /** The way over Steam, or null in a build without it. */
  steam: SteamState | null
  key: string
  keyStored: string
  keyProblem: string
  replacing: boolean
  own: OwnConfig | null
  profiles: ReadonlyArray<ProfileOffer>
  name: string
  display: "fullscreen" | "window"
  summary: {
    files: string
    filesDone: boolean
    key: boolean
    /** The name the next game starts with, or nothing. */
    name: string
    config: string
    kept: "unknown" | "kept" | "not-kept"
    /** Whether crash reports are sent, or null when that was not asked. */
    reports: boolean | null
  } | null
  result: "" | "finish"
}

/* Whether the first visit opens setup: on the plain address, #home or a join link (the link then waits for setup and
 * its last step offers to join), never once dismissed, never after a game was started from this tab. */
export function firstVisit(env: SetupEnvironment = pageEnv) {
  const hash = env.location.hash
  // Match GameLaunch.invitation even when the optional name precedes the address.
  let first = !hash || hash === "#home" || new URLSearchParams(hash.slice(1)).has("join")
  try {
    first =
      first &&
      !env.localStorage.getItem(env.GameLaunch.scope + "setup") &&
      !env.localStorage.getItem(env.GameLaunch.scope + "preferences")
  } catch {
    /* Allow setup even without persistent storage. */
  }
  try {
    first = first && !env.sessionStorage.getItem(env.GameLaunch.scope + "launched")
  } catch {
    /* Tab storage can also be unavailable. */
  }
  return first
}

/* What the game needs from a browser. Returns the rows of "This browser can't run the game", or null when it can. */
export function browserCheck(env: SetupEnvironment = pageEnv) {
  let webgl = false
  try {
    webgl = !!env.document.createElement("canvas").getContext("webgl2")
  } catch {
    /* Reported below. */
  }
  const touch = touchEnabled(env)
  const pointer =
    touch ||
    typeof env.document.body?.requestPointerLock === "function" ||
    typeof env.Element?.prototype?.requestPointerLock === "function"
  const storage = !!env.navigator.storage?.getDirectory || env.document.body.dataset.storage === "direct"
  // Loadouts, settings and names are written with it. Its own row says so where only that is missing.
  const saves =
    env.document.body.dataset.storage === "direct" ||
    "createWritable" in (env.FileSystemFileHandle?.prototype ?? {})
  if (webgl && pointer && storage && saves) {
    return null
  }
  return [
    {
      t: "3D graphics",
      d: webgl
        ? "WebGL 2, which the game draws with."
        : "The game draws with WebGL 2. It is turned off or missing in this browser.",
      ok: webgl,
      state: webgl ? "Found" : "Missing",
    },
    touch
      ? { t: "Touch controls", d: "Drag to move and look around.", ok: true, state: "On" }
      : {
          t: "Keyboard and mouse",
          d: "A mouse the page can capture, so looking around works as in the game.",
          ok: pointer,
          state: pointer ? "Found" : "Missing",
        },
    {
      t: "Saving your settings",
      d: saves
        ? "Files this page can write, for your loadouts and your name."
        : "This browser is too old to save files for a site. Update it: Safari can from version 26, and so can a current Chrome, Edge or Firefox.",
      ok: saves,
      state: saves ? "Found" : "Missing",
    },
    {
      t: "Room for the game",
      d: storage
        ? "The game needs about 3.7 GB of free space on this computer. This page can’t see how much is free."
        : "The game needs about 3.7 GB, and this browser gives a site no place to keep it.",
      ok: storage,
      state: storage ? "Not measured" : "Missing",
    },
  ]
}

/* The same rows, with too little room said where the browser names it. What a browser reports is what it allows a
 * site: a fixed figure, or a share of the disk's size. More than the game needs therefore proves nothing about the
 * disk, and only less than that is worth a word. */
export async function measureRoom<Row extends { t: string; d: string; ok: boolean; state: string }>(
  rows: Array<Row>,
  env: SetupEnvironment = pageEnv
) {
  const last = rows.at(-1)
  if (!last?.ok) {
    return rows
  }
  let estimate: StorageEstimate = {}
  try {
    estimate = await siteEstimate(env.navigator.storage)
  } catch {
    /* Not every browser says. */
  }
  const { quota, usage = 0 } = estimate
  if (quota === undefined) {
    return rows
  }
  const left = Math.max(0, quota - usage)
  if (left >= gameSize) {
    return rows
  }
  return [
    ...rows.slice(0, -1),
    {
      ...last,
      ok: false,
      state: "Too little",
      d: `The game needs about 3.7 GB. This browser allows this site only about ${bytes(left)}.`,
    },
  ]
}

/** What the file step says about room, with the browser's limit only where the game doesn't fit in it. */
export const roomNeeded = (allowed: number | null) =>
  allowed !== null && allowed < gameSize
    ? `About 3.7 GB, but this browser allows this site only about ${bytes(allowed)}. Your own folder is left as it is.`
    : "About 3.7 GB of free space. Your computer shows how much it has; this page can’t. Your own folder is left as it is."

/* A phone or tablet: touch only, no fine pointer and no hover. */
export function phone(env: SetupEnvironment = pageEnv) {
  const query = (q: string) => env.matchMedia?.(q).matches
  return !!query("(pointer: coarse)") && !query("(any-pointer: fine)") && !query("(hover: hover)")
}

export function touchEnabled(env: SetupEnvironment = pageEnv) {
  try {
    return phone(env) && env.sessionStorage.getItem(env.GameLaunch.scope + "touch") === "1"
  } catch {
    return false
  }
}

export class Setup {
  readonly env
  readonly paired
  readonly settings
  readonly direct
  readonly listeners
  readonly keys
  readonly questions
  readonly steam: SteamSetup | null
  check: object | null
  state: SetupState
  /** Told of a step the player passed over. */
  skipped: ((step: Step) => void) | null = null
  private copying: AbortController | null = null
  private copyStart = 0
  private opened: object | null = null
  private summaryRequest = 0
  private configs: SetupConfigs | null = null
  private readonly loadConfigs: () => Promise<SetupConfigs>
  private folder: GameFolder | null = null
  /** The name before a config brought its own, and the one it brought. */
  private typedName = ""
  private broughtName = ""

  constructor(
    {
      paired,
      settings,
      questions = { asked: () => [], answer: () => true },
      configs,
      steam = null,
    }: {
      paired: boolean
      settings: LauncherSettings
      questions?: Questions
      configs: () => Promise<SetupConfigs>
      steam?: SteamSetup | null
    },
    env: SetupEnvironment = pageEnv
  ) {
    this.questions = questions
    this.loadConfigs = configs
    this.steam = steam
    this.env = env
    this.paired = paired
    this.settings = settings
    this.direct = env.document.body.dataset.storage === "direct"
    this.listeners = new Set<() => void>()
    this.check = null
    this.keys = env.PlayerKeyStore ? new env.PlayerKeyStore() : null
    this.state = this.initial()
    if (steam) {
      steam.subscribe(() => this.set({ steam: steam.state }))
      steam.finished = (files) => {
        this.folderChosen(null)
        this.copied({ files, from: "steam" })
        this.set({ problem: "" })
      }
    }
  }
  initial(): SetupState {
    const asked = this.questions.asked()
    return {
      open: false,
      steps: steps.filter((step) => (step !== "crash" && step !== "usage") || asked.includes(step)),
      step: 0,
      busy: false,
      view: "welcome",
      ready: "",
      files: null,
      filesHere: false,
      hosted: false,
      inspected: false,
      problem: "",
      status: "",
      progress: null,
      missing: null,
      short: null,
      room: null,
      steam: this.steam?.state ?? null,
      key: "",
      keyStored: "",
      keyProblem: "",
      replacing: false,
      own: null,
      profiles: [],
      name: "",
      display: "fullscreen",
      summary: null,
      result: "",
    }
  }
  subscribe(listener: () => void) {
    this.listeners.add(listener)
    return () => this.listeners.delete(listener)
  }
  set(patch: Partial<SetupState>) {
    this.state = { ...this.state, ...patch }
    for (const listener of this.listeners) {
      listener()
    }
  }

  private savedYours() {
    const { name, display } = this.settings.preferences
    return { name, display: display || "fullscreen" } as const
  }

  open() {
    ++this.summaryRequest
    this.folder = null
    this.dropConfig()
    this.set({ ...this.initial(), ...this.savedYours(), open: true })
    void this.loadKey()
    void this.lookForCopy()
    void room(this.env).then((found) => {
      if (found) {
        this.set({ room: found.left })
      }
    })
  }
  private async lookForCopy() {
    const opened = (this.opened = {})
    try {
      if (this.direct || !this.env.Cod2Fs.hasOpfs()) {
        return
      }
      void this.steam?.look()
      const meta = await this.env.Cod2Fs.getCacheMeta()
      const filesHere = !!meta?.files.length && (await missingFiles(this.env)) === 0
      if (this.opened === opened) {
        this.set({ filesHere })
      }
    } catch {
      /* The files step looks again and says what is wrong. */
    }
  }
  async loadKey() {
    if (!this.keys) {
      return
    }
    try {
      const saved = await this.keys.load()
      if (saved && validKey(saved)) {
        this.set({ keyStored: saved.slice(-4) })
      }
    } catch {
      /* A missing or unreadable key leaves the field empty. */
    }
  }
  show(step: number) {
    ++this.summaryRequest
    this.set({ step, view: this.state.steps[step], problem: "", keyProblem: "", missing: null, short: null })
  }

  rememberDismissal() {
    try {
      this.env.localStorage.setItem(this.env.GameLaunch.scope + "setup", "1")
    } catch {
      /* Continue without a saved preference. */
    }
  }
  /* Leave the last step. The player's own config becomes a loadout first; what went wrong with it is said here, and the
     next click goes on without it. */
  private async conclude(leave: () => void) {
    if (this.state.busy) {
      return
    }
    if (this.configs && this.takesOwn()) {
      this.set({ busy: true, problem: "" })
      const problem = await this.configs.apply().catch(() => "Check your browser storage.")
      if (problem !== null) {
        this.dropConfig()
        this.set({ own: null })
        const summary = this.state.summary && { ...this.state.summary, ...(await this.player()) }
        return this.set({
          busy: false,
          summary,
          problem: `Your config wasn’t brought in. ${problem} You continue with the game’s defaults, or go back and choose it again.`,
        })
      }
      this.set({ busy: false })
    }
    leave()
  }
  private takesOwn() {
    const { own } = this.state
    return own?.phase === "ready" && own.settings + own.binds > 0
  }
  /* Close setup. `servers` goes to the Servers page (Find a Server on the last step). */
  finish(result: SetupState["result"] = "finish", servers = false) {
    ++this.summaryRequest
    this.dropConfig()
    this.rememberDismissal()
    this.set({ open: false, result })
    if (servers) {
      this.env.location.hash = "servers"
    }
  }
  /* Not Now on the last step after a join link: setup is done, the link is dropped, and Home shows. */
  notNow() {
    return this.conclude(() => {
      this.finish("")
      this.env.location.hash = "home"
    })
  }
  cancel() {
    if (this.check) {
      this.check = null
    } else if (this.state.busy || this.state.steam?.stage === "downloading") {
      return false
    }
    this.steam?.leave()
    this.finish("")
    return true
  }

  private get at() {
    return this.state.steps[this.state.step]
  }
  private forward() {
    const next = this.state.step + 1
    if (this.state.steps[next] === "ready") {
      return this.summary()
    }
    this.show(next)
    if (this.at === "yours") {
      void this.lookForProfiles()
    }
    return undefined
  }
  async next() {
    if (this.state.busy) {
      return
    }
    switch (this.at) {
      case "welcome":
        return this.filesStep()
      case "data":
        if (this.state.steam?.stage) {
          return this.state.steam.stage === "offer" ? this.steam?.start() : undefined
        }
        return this.state.ready && this.forward()
      case "key":
        return this.saveKey()
      case "yours":
        return this.saveYours()
      case "crash":
      case "usage":
        return this.answer(this.at, true)
      case "ready":
        return this.conclude(() => this.finish("finish"))
    }
  }
  back() {
    if (this.state.busy || this.state.step === 0) {
      return
    }
    // The screens over Steam are one level under the choice of a folder, and what it says comes before the rest of them.
    const stage = this.state.steam?.stage
    if (stage === "downloading") {
      return
    }
    if (stage) {
      return stage === "offer" ? this.steam?.leave() : this.steam?.open()
    }
    this.show(this.state.step - 1)
  }
  /* The second button of each step: Cancel while files are copied, Stop while they come from Steam, Skip for Now on the key and name steps, Don’t Send on
     the questions, Find a Server on the last. */
  skip() {
    if (this.copying) {
      return this.copying.abort(new DOMException("Cancelled", "AbortError"))
    }
    if (this.state.steam?.stage === "downloading") {
      return this.steam?.stop()
    }
    if (this.at !== "ready") {
      this.skipped?.(this.at)
    }
    switch (this.at) {
      case "welcome":
      case "data":
        return undefined
      case "key":
        return this.forward()
      case "yours":
        this.resetYours()
        return this.forward()
      case "crash":
      case "usage":
        return this.answer(this.at, false)
      case "ready":
        return this.conclude(() => this.finish("finish", true))
    }
  }
  private answer(question: Question, yes: boolean) {
    if (this.questions.answer(question, yes)) {
      return this.forward()
    }
    this.set({
      problem:
        "This browser couldn’t save your answer, so nothing is sent. Choose Don’t Send to go on, or allow site storage and try again.",
    })
    // A no needs nothing to be saved: without an answer nothing is sent either.
    if (!yes) {
      return this.forward()
    }
    return undefined
  }

  dataReady(message: string, files: ReadyFiles) {
    this.set({
      ready: message,
      files,
      hosted: files.place === "site",
      status: "",
      missing: null,
      short: null,
    })
  }
  private copied({ files, from }: FolderFiles) {
    this.dataReady(describe(files) + " in this browser’s storage.", {
      place: "browser",
      size: describe(files),
      whole: hasArchives(files),
      from,
    })
  }

  async filesStep() {
    this.show(1)
    if (this.state.inspected) {
      return
    }
    const env = this.env
    this.set({ busy: true, status: "Checking game files…" })
    const current = (this.check = {})
    try {
      const folders = this.paired ? ["stock/", "cod2x/"] : [""]
      const available = []
      for (const path of folders) {
        const manifest = await env.HostedAssets.manifest(new URL(path + "game-data/", env.document.baseURI))
        if (this.check !== current) {
          return
        }
        if (manifest) {
          available.push(path)
        }
      }
      if (available.length === folders.length) {
        this.dataReady(this.paired ? "File lists found for both editions." : "Multiplayer file list found.", {
          place: "site",
          size: "",
          whole: true,
        })
        return
      }
      if (available.length) {
        this.set({ problem: "Only one edition has a file list. Choose a folder for the other edition." })
      }
      this.set({ status: "" })
      if (this.direct) {
        const handle = await env.Cod2Fs.getSavedHandle()
        if (current === this.check && handle) {
          this.dataReady("Folder remembered. You may need to allow access at launch.", {
            place: "folder",
            size: "",
            whole: false,
          })
        }
      } else if (env.Cod2Fs.hasOpfs()) {
        const meta = await env.Cod2Fs.getCacheMeta()
        if (meta?.files.length) {
          // The list can outlive files that the browser cleared.
          const gone = await missingFiles(env)
          if (current !== this.check) {
            return
          }
          if (gone === 0) {
            this.copied(meta)
          } else {
            this.set({
              problem: `${gone === 1 ? "1 game file is" : `${gone} game files are`} missing from this browser. Choose your folder again to copy ${gone === 1 ? "it" : "them"}.`,
            })
          }
        }
      }
    } catch {
      if (this.check !== current) {
        return
      }
      this.set({ status: "", problem: "Could not check saved files. You can try again when you launch." })
    } finally {
      if (this.check === current) {
        this.check = null
        this.set({ inspected: true, busy: false })
      }
    }
  }

  progress(info: CopyEvent) {
    if (info.phase === "scan") {
      this.set({ status: "Checking the selected folder…" })
    }
    if (!info.bytesTotal) {
      return
    }
    this.copyStart ||= Date.now()
    const spent = (Date.now() - this.copyStart) / 1000
    // The first files say little about the rest.
    const left =
      info.bytesDone > 0 && spent > 2 ? (spent * (info.bytesTotal - info.bytesDone)) / info.bytesDone : null
    this.set({
      view: "copying",
      progress: {
        done: info.bytesDone,
        total: info.bytesTotal,
        file: info.fileName || "",
        index: info.fileIndex,
        count: info.fileCount,
        left,
      },
    })
  }

  /* Add your game files: a folder picked with the File System Access API, from a folder input, or dropped. */
  async selectFolder(getSelection: () => Promise<Selection>) {
    const env = this.env
    if (this.state.busy || this.at !== "data" || this.state.hosted || this.state.steam?.stage) {
      return
    }
    this.set({ busy: true, problem: "", missing: null, short: null })
    this.copyStart = 0
    let folder = ""
    let chosen: GameFolder | null
    try {
      const selection = await getSelection()
      const fs = env.Cod2Fs
      const progress: OnCopy = (info) => this.progress(info)
      let meta: FolderFiles
      if ("handle" in selection) {
        const { handle } = selection
        if (handle?.kind !== "directory") {
          throw Error(
            "That can’t be used here. Drop your Call of Duty 2 folder itself, or choose it with the button."
          )
        }
        folder = handle.name
        chosen = { handle }
        if (this.direct) {
          const install = await fs.enumerateInstall(handle, { check: requireArchives })
          this.dataReady(describe(install.files) + " in the selected folder.", {
            place: "folder",
            size: describe(install.files),
            whole: hasArchives(install.files),
          })
          this.folderChosen(chosen)
          return
        }
        if (!fs.hasOpfs()) {
          throw Error("Browser storage is unavailable. Choose the folder at launch.")
        }
        this.copying = new AbortController()
        const { signal } = this.copying
        meta = await this.withRoom(() =>
          fs.ingestHandle(handle, progress, { check: requireArchives, signal })
        )
      } else {
        if (this.direct) {
          throw Error("Choose your folder when the game starts on this browser.")
        }
        if (!fs.hasOpfs()) {
          throw Error("Browser storage is unavailable. Choose the folder at launch.")
        }
        const wanted = fs.folderFiles(selection.files)
        folder = selection.files[0]?.webkitRelativePath?.split("/")[0] ?? ""
        // The field empties its own list as soon as it is cleared.
        chosen = { files: Array.from(selection.files) }
        if (!wanted.length) {
          this.set({ status: "", missing: { folder: folder || "That folder", missing: [], damaged: [] } })
          return
        }
        this.copying = new AbortController()
        const { signal } = this.copying
        meta = await this.withRoom(() =>
          fs.cacheFolderFiles(wanted, progress, { check: requireArchives, signal })
        )
      }
      this.copied(meta)
      this.folderChosen(chosen)
      if (this.state.steam?.unfinished) {
        await this.steam?.discard()
      }
    } catch (error) {
      const failure = error instanceof Error || error instanceof DOMException ? error : Error(String(error))
      if (failure.name === "AbortError") {
        this.set({ status: "" })
      } else if (
        failure.name === "InstallSpaceError" &&
        "need" in failure &&
        typeof failure.need === "number" &&
        "room" in failure &&
        typeof failure.room === "number"
      ) {
        this.set({ status: "", short: { need: failure.need, room: failure.room } })
      } else if (
        failure.name === "QuotaExceededError" ||
        (env.Cod2Fs.refusedStorage(failure) && (await env.Cod2Fs.tryStorage()) === "room")
      ) {
        // The disk was full before the browser's own limit was reached, so that limit is no answer here.
        this.set({ status: "", short: { need: this.state.progress?.total || 0, room: 0 } })
      } else if (failure instanceof FolderFaultsError) {
        this.set({
          status: "",
          missing: { folder: folder || "That folder", missing: failure.missing, damaged: failure.damaged },
        })
      } else if (/does not look like|No game archives|No nonempty/.test(failure.message)) {
        this.set({ status: "", missing: { folder: folder || "That folder", missing: [], damaged: [] } })
      } else {
        this.set({
          status: "",
          problem: wordsOf(
            failure,
            "This browser didn’t let CoD2 Unbound read that folder. Choose it again."
          ),
        })
      }
    } finally {
      this.copying = null
      this.set({ busy: false, view: "data", progress: null })
    }
  }

  /* An unfinished download from Steam gives its room to a folder that needs it. */
  private async withRoom<Result>(copy: () => Promise<Result>) {
    try {
      return await copy()
    } catch (error) {
      const full =
        error instanceof Error && (error.name === "InstallSpaceError" || error.name === "QuotaExceededError")
      if (!full || !this.steam || !this.state.steam?.unfinished) {
        throw error
      }
      await this.steam.discard()
      return copy()
    }
  }

  async pasteKey(read: () => Promise<string>) {
    const before = this.state
    const current = () => this.state.open && this.state.view === "key" && this.state.key === before.key
    try {
      const text = await read()
      if (current()) {
        this.setKey(text)
      }
    } catch {
      if (current()) {
        this.set({ keyProblem: "This browser couldn’t paste. Select the field and press ⌘V or Ctrl+V." })
      }
    }
  }
  setKey(value: string) {
    this.set({ key: value, keyProblem: "" })
  }
  /* Continue on the CD key step: a typed key must pass the game's own checksum; it is then stored encrypted. */
  async saveKey() {
    const key = normalizeKey(this.state.key)
    if (!key) {
      if (this.state.keyStored && !this.state.replacing) {
        return this.forward()
      }
      return this.set({ keyProblem: "Enter your key, or choose Skip for Now." })
    }
    if (!validKey(key)) {
      return this.set({
        keyProblem: "That key doesn’t match its checksum. Check each character and try again.",
      })
    }
    if (!this.keys) {
      return this.set({ keyProblem: "This browser cannot store the key. Enter it in the game instead." })
    }
    this.set({ busy: true })
    try {
      await this.keys.save(key)
      this.set({ key: "", keyStored: key.slice(-4), replacing: false })
    } catch (error) {
      return this.set({
        keyProblem: await savingWords(
          error,
          "This browser could not store the key. Enter it in the game instead.",
          this.env,
          true
        ),
      })
    } finally {
      this.set({ busy: false })
    }
    return this.forward()
  }
  replaceKey() {
    this.set({ replacing: true, key: "" })
  }

  /* The player's own config */

  private folderChosen(folder: GameFolder | null) {
    this.folder = folder
    this.set({ profiles: [] })
  }
  async openConfigs() {
    if (this.configs) {
      return this.configs
    }
    const configs = (this.configs = await this.loadConfigs())
    configs.subscribe(() => this.showOwn())
    return configs
  }
  private showOwn() {
    const own = this.configs?.own ?? null
    let { name } = this.state
    // A config can replace its own suggestion, but a player’s edit takes precedence.
    if (own?.phase !== "reading" && (this.nameFromConfig || !name.trim())) {
      if (!this.nameFromConfig) {
        this.typedName = name
      }
      this.broughtName = own?.playerName ?? ""
      name = this.broughtName || this.typedName
    }
    this.set({ own, name })
  }
  private dropConfig() {
    this.configs?.clear()
    this.typedName = this.broughtName = ""
  }
  private async lookForProfiles() {
    const { folder } = this
    if (!folder || this.state.profiles.length) {
      return
    }
    try {
      const profiles = await (await this.openConfigs()).look(folder)
      if (folder === this.folder) {
        this.set({ profiles })
      }
    } catch {
      /* Only the offer is missing. The player can still choose a file. */
    }
  }
  useDefaults() {
    const name = this.nameFromConfig ? this.typedName : this.state.name
    this.dropConfig()
    this.set({ own: null, name, problem: "" })
  }
  readConfig(file: File | undefined) {
    return file && this.read((configs) => configs.file(file))
  }
  useProfile(id: string) {
    return this.read((configs) => configs.profile(id))
  }
  private async read(begin: (configs: SetupConfigs) => Promise<void>) {
    if (this.state.busy) {
      return
    }
    this.set({ busy: true, problem: "" })
    try {
      await begin(await this.openConfigs())
    } catch {
      this.set({ problem: "The config couldn’t be read. Check your connection, then try again." })
    } finally {
      this.set({ busy: false })
    }
  }
  setName(name: string) {
    this.set({ name })
  }
  /** Whether the name in the field is the one the config brought. */
  get nameFromConfig() {
    return !!this.broughtName && this.state.name === this.broughtName
  }
  setDisplay(display: SetupState["display"]) {
    this.set({ display })
  }
  resetYours() {
    this.dropConfig()
    this.set({ own: null, ...this.savedYours() })
  }
  async saveYours() {
    const { name, display } = this.state
    try {
      this.settings.save(
        { ...this.settings.preferences, name: name.trim(), display },
        this.takesOwn() ? null : undefined
      )
    } catch (error) {
      return this.set({
        problem: await savingWords(error, "Couldn’t save your name and settings.", this.env),
      })
    }
    return this.forward()
  }
  /* The name of the next game, and what it starts with. A name left out here can still be in the loadout. One read from
     the player's own config never is: that name goes into the field above, where the player left it out. */
  private async player() {
    const own = this.takesOwn() ? this.state.own : null
    const loadout = own
      ? undefined
      : (await loadoutChoices(this.env).catch(() => [])).find(({ inUse }) => inUse)
    const { name } = this.settings.preferences
    if (!name && loadout?.player) {
      return { name: loadout.player, config: `The name in your loadout “${loadout.name}”` }
    }
    const start = own
      ? `your own ${own.source}`
      : loadout
        ? `your loadout “${loadout.name}”`
        : "the game’s defaults"
    return {
      name,
      config: name ? `Your name, with ${start}` : `The game calls you ${unnamed}. You start with ${start}.`,
    }
  }
  async summary() {
    this.show(this.state.steps.indexOf("ready"))
    const request = this.summaryRequest
    let kept: NonNullable<SetupState["summary"]>["kept"] = "unknown"
    try {
      kept = (await this.env.navigator.storage.persisted()) ? "kept" : "not-kept"
    } catch {
      /* Not reported. */
    }
    const player = await this.player()
    if (request !== this.summaryRequest) {
      return
    }
    this.set({
      summary: {
        files: (this.state.ready || "Choose a game folder when you launch.").replace(/\.$/, ""),
        filesDone: !!this.state.ready,
        key: !!this.state.keyStored,
        ...player,
        kept,
        reports: this.state.steps.includes("crash") ? this.settings.page.crashReports === "yes" : null,
      },
    })
  }
}

const describe = (files: FolderFiles["files"]) => bytes(files.reduce((sum, file) => sum + file.size, 0))

/* The name a config would give the player: its last seta name line, without colour codes counted. */
export function configuredName(text: string) {
  let found = ""
  for (const line of String(text).split(/[\r\n]+/)) {
    const match = /^\s*seta?\s+name\s+(?:"([^"]*)"|(\S+))\s*$/i.exec(line)
    if (match) {
      found = (match[1] ?? match[2]).trim()
    }
  }
  return /^[a-zA-Z0-9 ._()^|[\]{}!@#=-]{1,31}$/.test(found) ? found : ""
}
