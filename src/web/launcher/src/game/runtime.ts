import { setRecoveryAction } from "./recovery.ts"
import { isHtmlElement } from "../lib/targets.ts"
import type { Brand } from "./brand.ts"
import type { Edition } from "./edition.ts"
import type { mount } from "./loading.tsx"
import type { SavedServer } from "./hosting.ts"
import { loadEngine } from "./boot.ts"
import { LaunchCard } from "./card.ts"
import { canvasSize, frameMeter, graphicsProgress, watchDisplayRate } from "./display.ts"
import { downloadProgress } from "./downloads.ts"
import { gameFailure, serverFailure } from "./failure.ts"
import { chooseFolder, gameFiles } from "./files.ts"
import { installInput } from "./input.ts"
import { startGame } from "./launch.ts"
import { openGameURL } from "./link.ts"
import { gameQuit, multiplayer } from "./play.ts"
import { playerProfile } from "./profile.ts"
import { installStatus, panelUpdates } from "./status.ts"

type Play = Parameters<typeof multiplayer>[0]
type Start = Parameters<typeof startGame>[0]
type Profile = Parameters<typeof playerProfile>[0]
type Input = Parameters<typeof installInput>[0]
type Folder = Parameters<typeof gameFiles>[0]

// Emscripten adds the native functions after evaluating the verified script.
// Access them through the current Module only when the runtime calls us back.
type Engine = Play["Module"] &
  Start["Module"] &
  Profile["Module"] &
  Input["engine"] &
  Parameters<Brand["keepRecord"]>[0] &
  Parameters<typeof loadEngine>[1] & {
    arguments: Array<string>
    touchViewport?: boolean
    _cod2_web_canvas_size?: (width: number, height: number) => void
    _cod2_web_packet_ready: () => void
    _cod2_forget_player_key(): void
    _Sys_WebSetDisplayRate(rate: number): void
    _Sys_WebSetPageHidden(hidden: number): void
    mountPickedFiles?(base: string, files: Parameters<Folder["mountPicked"]>[0]): void
  }
export type GameTransport = Play["transport"] &
  Start["transport"] & {
    onPacket: () => void
    configureRuntime(relay: string | undefined, engine: Engine): void
    checkJoin(address: string): Promise<void>
  }

declare global {
  interface Window {
    Module: Engine
    cod2StartCard: LaunchCard
    cod2HostedServer?: SavedServer
    cod2HostPanel?: Play["cod2HostPanel"]
  }
  const CoD2VoiceInput: new (active: () => boolean) => Input["voiceInput"]
  const TouchControls: {
    install(options: {
      scope: string
      canvas: HTMLCanvasElement
      module: Engine
      command: (text: string) => boolean
      accepts: () => boolean
      signal: AbortSignal
    }): Input["touchCapture"]
  }
  const FS: Profile["FS"] & Start["FS"]
}

function element(id: string): HTMLElement
function element<K extends keyof HTMLElementTagNameMap>(id: string, tag: K): HTMLElementTagNameMap[K]
function element(id: string, tag?: keyof HTMLElementTagNameMap) {
  const found = document.getElementById(id)
  if (!found || (tag && found.localName !== tag)) {
    throw new Error("Missing game control " + id)
  }
  return found
}
const loadError = "Could not load the game files. Check your connection and restart the client."
type ErrorPage = { readonly runtimeReady: boolean; readonly started: boolean }
export function watchErrors(page: ErrorPage, report: (reason: unknown) => void) {
  // A failed script request targets the element. An error in the verified
  // engine targets the window, even before runtime initialization.
  window.addEventListener(
    "error",
    (event) => {
      if (!page.runtimeReady && isHtmlElement(event.target) && event.target.localName === "script") {
        report(loadError)
      } else if (
        !page.runtimeReady &&
        event.filename &&
        event.filename === window.Module.mainScriptUrlOrBlob
      ) {
        report(event.error || loadError)
      } else if (page.started && event.error) {
        report(event.error)
      }
    },
    true
  )
}

function keyControls(playerKeys: PlayerKeyStore, canvas: HTMLCanvasElement, transport: GameTransport) {
  const keyStatus = element("keyStorageStatus")
  async function forget() {
    window.Module._cod2_forget_player_key()
    try {
      await playerKeys.forget()
      keyStatus.textContent = "Saved key removed."
    } catch {
      keyStatus.textContent = "Could not remove the saved key from browser storage."
    }
    canvas.focus()
  }
  element("forgetPlayerKey", "button").onclick = () => {
    void forget()
  }
  return {
    keyStatus,
    callbacks: {
      rememberPlayerKey(value: string) {
        void playerKeys.save(value).then(
          () => {
            keyStatus.textContent = "Key saved in this browser."
          },
          () => {
            keyStatus.textContent = "The key is available for this session only."
          }
        )
      },
      playerKeyMenu(open: boolean) {
        element("keyPrivacy").hidden = !open
        if (!open) {
          return
        }
        const relay = transport.routeURL
        const recipients = relay
          ? "Multiplayer authorization sends your key through " +
            relay.host +
            " to cod2master.activision.com over UDP. The game server receives a key digest."
          : "No multiplayer relay is configured."
        element("keyRecipients").textContent = "This browser stores your key encrypted. " + recipients
      },
    },
  }
}

type ReadyPage = Start & {
  runtimeReady: boolean
  gameRelay?: string
  hostedHostRelay?: string
  FS_BASEPATH: string
  FS_HOMEPATH: string
  GAME_ARGS: Array<string>
  Module: Engine
  transport: GameTransport
  installFiles: Start["installFiles"]
  cod2StartCard: LaunchCard
  setupHome: Folder["setupHome"]
  setProgress: Folder["setProgress"]
  folderMessage: Parameters<typeof chooseFolder>[0]["folderMessage"]
}

function buildArgs(page: ReadyPage) {
  page.GAME_ARGS = ["+set", "fs_basepath", page.FS_BASEPATH, "+set", "fs_homepath", page.FS_HOMEPATH]
  page.Module.arguments = page.GAME_ARGS
}
async function afterRuntime(page: ReadyPage) {
  page.runtimeReady = true
  const { Module: engine, transport, gameLaunch } = page
  transport.onPacket = engine._cod2_web_packet_ready
  const disk = page.isWasmfsBuild()
  const direct = typeof engine.mountPickedFiles === "function"
  if (disk) {
    if (!Cod2Fs.hasOpfs()) {
      throw new Error(
        "Game files need browser storage. Allow site storage or try another browser, then reload."
      )
    }
    page.FS_BASEPATH = "/opfs/cod2"
    page.FS_HOMEPATH = "/opfs/home"
  }
  buildArgs(page)
  const hosted = await HostedAssets.manifest()
  page.gameRelay ||= (await GameLaunch.siteRelay(gameLaunch?.relay ?? null)) || hosted?.relay
  transport.configureRuntime(page.gameRelay, engine)
  if (gameLaunch?.address) {
    await transport.checkJoin(gameLaunch.address)
  }
  const files = gameFiles({
    disk,
    direct,
    fs: page.FS,
    home: page.FS_HOMEPATH,
    get base() {
      return page.FS_BASEPATH
    },
    select(installed, base) {
      page.installFiles = installed
      if (base) {
        page.FS_BASEPATH = base
        buildArgs(page)
      }
    },
    mountPicked(picked) {
      engine.mountPickedFiles?.(page.FS_BASEPATH, picked)
    },
    setupHome: page.setupHome,
    setMsg: (...args) => page.setMsg(...args),
    showBar: (...args) => page.showBar(...args),
    setProgress: page.setProgress,
    startGame: () => startGame(page),
  })
  if (hosted) {
    page.hostedHostRelay ||= hosted.hostRelay
    await files.fromSite(hosted)
    return
  }
  await chooseFolder({
    direct,
    fromHome: !!gameLaunch,
    files,
    card: page.cod2StartCard,
    controls: {
      pick: element("pickBtn", "button"),
      change: element("changeBtn", "button"),
      clear: element("clearBtn", "button"),
      resume: element("resumeBtn", "button"),
      input: element("folderInput", "input"),
    },
    showLoading: (...args) => page.showLoading(...args),
    setMsg: (...args) => page.setMsg(...args),
    folderMessage: page.folderMessage,
  })
}

interface Session {
  gameLaunch: ReturnType<typeof GameLaunch.prepare>
  gameRelay?: string
  hostedHostRelay?: string
  leavingFor?: string
  FS_BASEPATH: string
  FS_HOMEPATH: string
  GAME_ARGS: Array<string>
  installFiles: Start["installFiles"]
  connectionState: number
  started: boolean
  runtimeReady: boolean
  failed: boolean
}
function session(): Session {
  const params = new URLSearchParams(location.search)
  return {
    gameLaunch: null,
    gameRelay: params.get("relay") ?? undefined,
    hostedHostRelay: params.get("hostRelay") ?? undefined,
    FS_BASEPATH: "/cod2",
    FS_HOMEPATH: "/cod2home",
    GAME_ARGS: [],
    installFiles: [],
    connectionState: 0,
    started: false,
    runtimeReady: false,
    failed: false,
  }
}

export function initialize(
  view: { mount: typeof mount },
  output: Console,
  launcher?: Parameters<typeof mount>[1],
  edition?: Edition,
  brand?: Brand
) {
  const overlay = element("overlay")
  const showLoading = panelUpdates(overlay, view.mount(element("panel"), launcher))
  const canvas = element("canvas", "canvas")
  canvas.addEventListener("contextmenu", (event) => event.preventDefault())
  const inputEvents = new AbortController()
  const { watchCanvasSize, fitCanvas } = canvasSize(canvas, {
    publish: () => window.Module._cod2_web_canvas_size,
    signal: () => inputEvents.signal,
  })
  fitCanvas(canvas.width, canvas.height)
  const engineRecord =
    document.querySelector<HTMLMetaElement>('meta[name="cod2-engine-record"]')?.content ?? ""
  const startCard = new LaunchCard()
  window.cod2StartCard = startCard
  const state = {
    ...session(),
    canvas,
    overlay,
    showLoading,
    inputEvents,
    watchCanvasSize() {
      watchCanvasSize(touchCapture ? () => window.Module._cod2_web_fit_display() : undefined)
    },
    GameEdition: edition,
    GameBrand: brand,
    cod2StartCard: startCard,
    get Module() {
      return window.Module
    },
    get FS() {
      return FS
    },
    get cod2HostPanel() {
      return window.cod2HostPanel
    },
    set cod2HostPanel(value) {
      window.cod2HostPanel = value
    },
    get cod2HostedServer() {
      return window.cod2HostedServer
    },
    set cod2HostedServer(value) {
      window.cod2HostedServer = value
    },
    isWasmfsBuild() {
      return typeof window.Module._cod2_mount_opfs === "function"
    },
    watchDisplayRate() {
      watchDisplayRate(
        () => state.failed,
        (rate) => window.Module._Sys_WebSetDisplayRate(rate)
      )
    },
  }
  function acceptsGameInput() {
    return state.started && !state.failed && overlay.style.display === "none"
  }
  const status = installStatus({
    engineRecord,
    card: startCard,
    showLoading,
    log(level, message) {
      output[level]("[startup]", message)
    },
    get runtimeReady() {
      return state.runtimeReady
    },
    get started() {
      return state.started
    },
  })
  const voiceInput =
    typeof CoD2VoiceInput === "undefined"
      ? null
      : new CoD2VoiceInput(
          () =>
            acceptsGameInput() &&
            state.connectionState === 8 &&
            document.hasFocus() &&
            !document.hidden &&
            document.pointerLockElement === canvas
        )
  // Keep one identity for this page through Emscripten initialization.
  Object.assign(window, { Module: { noInitialRun: true } })
  const base = Object.assign(state, status, {
    console: output,
    voiceInput,
    gameCommand(text: string) {
      network.hosting.gameCommand(text)
    },
  })
  const { startupError, folderMessage } = gameFailure(base)
  const server = serverFailure(base, startupError)
  setRecoveryAction(element("retry", "button"), () => location.reload())
  if (
    typeof GameLaunch === "undefined" ||
    typeof HostedAssets === "undefined" ||
    typeof HostedAssets.download !== "function" ||
    typeof PlayerKeyStore === "undefined" ||
    typeof CoD2GameTransport === "undefined" ||
    !voiceInput ||
    typeof Cod2Fs === "undefined"
  ) {
    startupError(loadError)
    return
  }
  watchErrors(state, startupError)
  const graphics = graphicsProgress({
    shaderLine: element("shaders"),
    progress: element("gpuProgress", "progress"),
    status: element("gpuStatus"),
    fromHome: () => !!state.gameLaunch,
    advance: (value) => startCard.progress(value),
  })
  const transport = new CoD2GameTransport()
  const playerKeys = new PlayerKeyStore()
  const keys = keyControls(playerKeys, canvas, transport)
  const profile = playerProfile(base)
  let touchCapture: Input["touchCapture"]
  const input = installInput({
    canvas,
    signal: inputEvents.signal,
    voiceInput,
    startCard,
    acceptsGameInput,
    get engine() {
      return window.Module
    },
    get connectionState() {
      return state.connectionState
    },
    get failed() {
      return state.failed
    },
    get touchCapture() {
      return touchCapture
    },
    showHost() {
      state.cod2HostPanel?.show()
    },
  })
  const page = Object.assign(base, server, {
    startupError,
    folderMessage,
    profile,
    setupHome: profile.setupHome,
    hasActiveProfile: profile.hasActiveProfile,
    returnHome: profile.returnHome,
    transport,
    playerKeys,
    keyStatus: keys.keyStatus,
    voiceInput,
    input,
    acceptsGameInput,
  })
  const network: ReturnType<typeof multiplayer> = multiplayer(page)
  const play = Object.assign(page, { hosting: network.hosting, connection: network.connection })
  function updateVisibility() {
    window.Module._Sys_WebSetPageHidden(document.hidden ? 1 : 0)
    network.connection.enableBackgroundHost()
  }
  const callbacks = {
    voiceInput,
    gameLifetime: inputEvents.signal,
    canvas,
    arguments: state.GAME_ARGS,
    gameTransport: transport,
    ...network.callbacks,
    ...input.callbacks,
    ...keys.callbacks,
    ...graphics,
    fitCanvas,
    renderFrame: frameMeter(overlay),
    openGameURL(text: string) {
      openGameURL(element("openGameLink", "a"), text, brand?.releasePage)
    },
    gameQuit() {
      return gameQuit(play)
    },
    serverError(reason: string, map?: string) {
      state.cod2HostedServer?.broke(reason, map)
    },
    startupError,
    onAbort: startupError,
    configSaved: profile.configSaved,
    loadingStage(stage: string) {
      if (state.failed) {
        return
      }
      status.setMsg("Loading " + stage.replace(/^\s*-\s*/, "") + "…")
      startCard.step()
    },
    print(line: string) {
      output.log(line)
      server.hearRefusal(line)
      window.Module.gameWrote?.(line)
      state.cod2HostedServer?.add(line)
    },
    printErr(line: string) {
      output.error(line)
      window.Module.gameWrote?.(line)
      state.cod2HostedServer?.add(line)
    },
    archiveProgress: downloadProgress({
      get failed() {
        return state.failed
      },
      engine: window.Module,
      overlay,
      notice: element("downloadError"),
      showLoading,
      showBar: status.showBar,
      setProgress: status.setProgress,
      setMsg: status.setMsg,
    }),
    onRuntimeInitialized() {
      document.addEventListener("visibilitychange", updateVisibility)
      updateVisibility()
      void afterRuntime(page).catch(startupError)
    },
  }
  Object.assign(window.Module, callbacks)
  void loadEngine(
    engineRecord,
    window.Module,
    (home) => startCard.open(home),
    (request, touch) => {
      state.gameLaunch = request
      if (request && touch) {
        window.Module.touchViewport = true
        touchCapture = TouchControls.install({
          scope: request.scope,
          canvas,
          module: window.Module,
          command: network.hosting.gameCommand,
          accepts: acceptsGameInput,
          signal: inputEvents.signal,
        })
      }
      if (request) {
        brand?.keepRecord(window.Module, request)
      }
    }
  ).catch(startupError)
}
