import { installHosting } from "./hosting.ts"
import type { SavedServer } from "./hosting.ts"
import { installConnection } from "./connection.ts"
import { clientState } from "./client.ts"
import type { Edition } from "./edition.ts"

type Host = Parameters<typeof installHosting>[0]
type Network = Parameters<typeof installConnection>[0]
type Client = Parameters<typeof clientState>[0]
type HostPanel = {
  show(): void
  prepare(): void
  remove(): void
  serverEnded(reason: string, link: string): void
}
declare global {
  const CoD2HostPanel: new (options: Parameters<Host["showPanel"]>[0]) => HostPanel
  function UTF8ToString(pointer: number): string
}

type MultiplayerPage = Omit<
  Client,
  | "enableBackgroundHost"
  | "Module"
  | "gameLaunch"
  | "transport"
  | "input"
  | "cod2HostPanel"
  | "cod2HostedServer"
> & {
  readonly Module: Client["Module"] &
    Host["engine"] &
    Network["engine"] & { _cod2_web_route_place?(): number }
  readonly transport: Client["transport"] & Host["transport"] & Network["transport"]
  readonly input: Client["input"] & { readonly wantsMouse: boolean }
  readonly gameLaunch: Host["launch"] & Client["gameLaunch"]
  readonly GameEdition?: Edition
  readonly cod2HostedServer?: SavedServer
  cod2HostPanel?: HostPanel
  leavingFor?: string
  acceptsGameInput(): boolean
  serverStuck(): void
}

export function matchHost(page: MultiplayerPage, leaving: () => boolean, enableBackgroundHost: () => void) {
  return installHosting({
    transport: page.transport,
    get engine() {
      return page.Module
    },
    get launch() {
      return page.gameLaunch
    },
    get relay() {
      return page.hostedHostRelay ?? undefined
    },
    get savedServer() {
      return page.cod2HostedServer
    },
    get edition() {
      return page.GameEdition?.nameForEngine(page.Module)
    },
    get leaving() {
      return leaving()
    },
    get connectionState() {
      return page.connectionState
    },
    get wantsMouse() {
      return page.input.wantsMouse
    },
    acceptsGameInput: () => page.acceptsGameInput(),
    enableBackgroundHost,
    focus() {
      page.canvas.focus()
    },
    leaveFor(url) {
      page.leavingFor = url
    },
    serverStuck: () => page.serverStuck(),
    showPanel(options) {
      const panel = new CoD2HostPanel(options)
      page.cod2HostPanel = panel
      return panel
    },
  })
}

export function multiplayer(page: MultiplayerPage) {
  const hosting = matchHost(
    page,
    () => connection.leaving,
    () => connection.enableBackgroundHost()
  )
  const connection: ReturnType<typeof installConnection> = installConnection({
    transport: page.transport,
    get engine() {
      return page.Module
    },
    get connectionState() {
      return page.connectionState
    },
    get failed() {
      return page.failed
    },
    get localServerRunning() {
      return hosting.running
    },
    get joinedServer() {
      return page.joinedServer ?? undefined
    },
    get endedServer() {
      return page.endedServer ?? undefined
    },
    set endedServer(server) {
      page.endedServer = server
    },
    leaveHosted() {
      page.cod2HostedServer?.leave()
    },
    resetVoice() {
      page.voiceInput.reset()
    },
    routePlace() {
      const place = page.Module._cod2_web_route_place?.()
      return place ? UTF8ToString(place) || undefined : undefined
    },
    leaveHost() {
      hosting.control?.leave()
    },
    lostHost() {
      hosting.control?.disconnected()
    },
    serverEnded(reason, address) {
      page.cod2HostPanel?.serverEnded(reason, hosting.serverLink(address))
    },
  })
  const { enableBackgroundHost, finishDisconnect, backgroundFrameComplete } = connection
  const { prepareHosting, localServerState, hostRelayState } = hosting
  const client = clientState(Object.assign(page, { enableBackgroundHost }))
  return {
    hosting,
    connection,
    callbacks: {
      clientState: client,
      enableBackgroundHost,
      connectionEventComplete: finishDisconnect,
      backgroundFrameComplete,
      prepareHosting,
      localServerState,
      hostRelayState,
      serverReport(rotation: boolean, roster: Uint8Array) {
        hosting.control?.reported(rotation, roster)
      },
    },
  }
}

interface QuitPage {
  readonly Module: Client["Module"]
  readonly inputEvents: AbortController
  readonly voiceInput: Client["voiceInput"]
  readonly hosting: Pick<ReturnType<typeof installHosting>, "quit">
  readonly connection: Pick<
    ReturnType<typeof installConnection>,
    "stopBackgroundClock" | "pending" | "finishDisconnect"
  >
  readonly cod2HostedServer?: Pick<SavedServer, "running">
  readonly cod2HostPanel?: Pick<HostPanel, "remove">
  readonly transport: { suspended: boolean; close(): void }
  readonly canvas: HTMLCanvasElement
  readonly overlay: HTMLElement
  readonly gameLaunch?: Client["gameLaunch"]
  failed: boolean
  showBar(visible: boolean): void
  setMsg(text: string): void
  returnHome(): Promise<void>
}

export function gameQuit(page: QuitPage) {
  const preserveError = page.failed
  page.Module.dismissDownloadError?.()
  page.inputEvents.abort()
  page.voiceInput.reset()
  page.failed = true
  page.connection.stopBackgroundClock()
  // Quit from the menu ends the server without another frame.
  page.cod2HostedServer?.running(false)
  page.hosting.quit()
  page.cod2HostPanel?.remove()
  const meter = document.getElementById("frameMeter")
  if (meter) {
    meter.hidden = true
  }
  page.transport.suspended = true
  if (page.connection.pending) {
    page.connection.finishDisconnect()
  } else {
    page.transport.close()
  }
  page.canvas.style.display = "none"
  page.overlay.style.display = "grid"
  page.showBar(false)
  if (preserveError) {
    return undefined
  }
  if (page.gameLaunch) {
    page.setMsg("Saving your profile…")
    return page.returnHome()
  }
  page.setMsg("Game closed.")
  const retry = document.getElementById("retry")
  if (retry) {
    retry.hidden = false
  }
  return undefined
}
