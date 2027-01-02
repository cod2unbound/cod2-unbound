import type { LaunchCard } from "./card.ts"
import type { LoadingState } from "./loading.tsx"
import type { gameFiles } from "./files.ts"
import type { SavedServer } from "./hosting.ts"
import type { Edition } from "./edition.ts"

declare const COD2_CODX_147: boolean

type Join = Awaited<ReturnType<ServerPasswords["takeJoin"]>>
type Launch = NonNullable<ReturnType<typeof GameLaunch.prepare>> & {
  answered?: ((state: number, refused: boolean) => void) | null
}
interface LaunchPage {
  readonly console: Pick<Console, "warn" | "error">
  readonly gameLaunch?: Launch | null
  readonly Module: {
    importedConfig?: ReturnType<typeof GameConfig.pending>
    ccall(name: string, type: "number", types: ["string"], args: [string]): number
    prepareHosting?(): void
    callMain(args: Array<string>): void
  }
  readonly profile: { readonly home?: FileSystemDirectoryHandle }
  readonly FS: Parameters<typeof gameFiles>[0]["fs"] & { chdir(path: string): void }
  readonly FS_BASEPATH: string
  readonly GAME_ARGS: Array<string>
  readonly installFiles: ReadonlyArray<{ path: string }>
  readonly GameEdition?: Edition
  readonly cod2StartCard?: Pick<LaunchCard, "progress">
  readonly playerKeys: PlayerKeyStore
  readonly keyStatus: HTMLElement
  readonly canvas: HTMLCanvasElement
  readonly transport: Parameters<Edition["localRoute"]>[0]
  cod2HostedServer?: SavedServer
  started: boolean
  showLoading(patch: Partial<LoadingState>): void
  watchCanvasSize(): void
  watchDisplayRate(): void
  showBar(visible: boolean): void
  setMsg(text: string, error?: boolean): void
  isWasmfsBuild(): boolean
  hasActiveProfile(): Promise<boolean>
  serverStuck(): void
  startupError(error: unknown): void
}

// Only the first answer belongs to this join. A server chosen later from
// the game menu must never decide whether to save the previous password.
export function passwordAnswer(launch: Launch, join: Join, output: Pick<Console, "warn">) {
  let asked = false
  return (state: number, refused: boolean) => {
    asked ||= state >= 3
    if (!asked || state === 3 || state === 4) {
      return
    }
    launch.answered = null
    if (launch.address && (state >= 5 || refused)) {
      void new ServerPasswords().answered(launch.address, join, state >= 5).catch(() => {
        output.warn("The server password could not be kept or forgotten.")
      })
    }
  }
}

async function prepareSavedServer(page: LaunchPage, scope: string, id: string) {
  const text = await new ServerPasswords().take(id).catch(() => "")
  const hosted = page.isWasmfsBuild() ? CoD2HostedServer.read(text, { scope, storage: Cod2Fs.hosted }) : null
  if (!hosted) {
    throw new Error("The server could not be read. Start it again in Servers › Hosting.")
  }
  if (!(await hosted.claim())) {
    throw new Error("“" + hosted.server.name + "” already runs in another tab of this browser.")
  }
  const home = page.profile.home
  const menus = home && (await page.GameEdition?.ownMenus(home))
  hosted.mount(page.FS, menus ? (COD2_CODX_147 ? (Cod2Fs.cod2xFiles.menuPaths ?? []) : [menus]) : [])
  hosted.into(page.GAME_ARGS)
  hosted.stuck = () => page.serverStuck()
  page.cod2HostedServer = hosted
}

async function prepareProfile(page: LaunchPage) {
  const { Module: engine, gameLaunch: launch, GameEdition: edition, GAME_ARGS: args } = page
  const { home } = page.profile
  if (launch) {
    try {
      engine.importedConfig = GameConfig.pending(launch.scope)
    } catch {
      page.setMsg("Could not read the pending config. Using the game profile.", true)
    }
  }
  if (home && !(await Cod2Fs.settleConnection(home, launch?.loadout)) && launch?.loadout) {
    throw new Error("The loadout chosen for this server is gone. Join again from the launcher.")
  }
  if (home && !(await Cod2Fs.settleWatched(home, launch?.copied).catch(() => false)) && launch?.copied) {
    throw new Error("The copy of this recording is gone. Watch it again from Library.")
  }
  const extended = edition?.extended(engine) ?? false
  await edition?.place(home, extended, page.installFiles, page.console.warn)
  if (!(await page.hasActiveProfile())) {
    for (const [name, value] of Object.entries(GameConfig.firstRun)) {
      if (!engine.importedConfig?.script.includes("seta " + name + " ")) {
        args.push("+set", name, value)
      }
    }
  }
  if (edition && extended) {
    args.push(...(await edition.rawMouse(home, engine.importedConfig?.script, page.console.warn)))
  }
  args.push("+set", "com_introPlayed", "1")
  const binds = home && (await Cod2Fs.advancedBinds(home))
  if (binds) {
    args.push("+exec", binds)
  }
  if (launch) {
    args.push(...launch.args)
  }
  if (launch?.hosted) {
    await prepareSavedServer(page, launch.scope, launch.hosted)
  }
  engine.prepareHosting?.()
  page.FS.chdir(page.FS_BASEPATH)
  try {
    const savedKey = await page.playerKeys.load()
    if (savedKey) {
      engine.ccall("cod2_set_session_key", "number", ["string"], [savedKey])
    }
  } catch {
    page.keyStatus.textContent = "The saved key could not be loaded."
  }
}

export async function enterGame(page: LaunchPage) {
  const { Module: engine, gameLaunch: launch } = page
  await page.GameEdition?.localRoute(page.transport, page.console.warn)
  if (launch?.password) {
    const join = await new ServerPasswords()
      .takeJoin(launch.password)
      .catch(() => ({ password: "", keep: false }))
    launch.answered = passwordAnswer(launch, join, page.console)
    if (!join.password || !engine.ccall("cod2_set_server_password", "number", ["string"], [join.password])) {
      throw new Error("The server password could not be read. Join again from the launcher.")
    }
  }
  page.watchDisplayRate()
  launch?.commit()
  if (page.cod2HostedServer) {
    page.cod2HostedServer.launched = true
  }
  engine.callMain(page.GAME_ARGS)
}

export async function startGame(page: LaunchPage) {
  if (page.started) {
    return
  }
  page.started = true
  try {
    page.cod2StartCard?.progress(0.5)
    page.canvas.style.display = "block"
    page.watchCanvasSize()
    page.showBar(false)
    page.showLoading({ file: "", setup: false })
    // A redirected download can restore this panel. Only a standalone start
    // should show the renderer diagnostics when it does.
    const programs = document.getElementById("gpuPrograms")
    if (programs) {
      programs.hidden = !!page.gameLaunch
    }
    page.setMsg("Preparing graphics…")
    await new Promise<void>((resolve) => {
      requestAnimationFrame(() => {
        requestAnimationFrame(() => {
          resolve()
        })
      })
    })
    await prepareProfile(page)
    await enterGame(page)
  } catch (error) {
    if (error !== "unwind") {
      page.console.error(error)
      page.startupError(error)
    }
  }
}
