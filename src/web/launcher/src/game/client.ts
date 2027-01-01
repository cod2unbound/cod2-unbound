import type { LaunchCard } from "./card.ts"

interface ClientPage {
  readonly Module: {
    dismissDownloadError?: (() => void) | null
    showRecording?(state: number): void
    restoreLoadingPanel?: boolean
  }
  readonly gameLaunch?: {
    answered?: ((state: number, refused: boolean) => void) | null
    address?: string | null
  } | null
  readonly failed: boolean
  readonly hostedHostRelay?: string | null
  readonly cod2StartCard?: Pick<LaunchCard, "active" | "waiting" | "close">
  readonly cod2HostPanel?: { prepare(): void; show(): void }
  readonly cod2HostedServer?: { idle: boolean }
  readonly transport: {
    socket?: unknown
    workerRoute?: unknown
    keyServer(server: string): Promise<"silent" | "answers" | null | undefined>
  }
  readonly voiceInput: { reset(): void }
  readonly canvas: HTMLCanvasElement
  readonly overlay: HTMLElement
  readonly input: { refreshHiddenCursor(): void }
  connectionState: number
  joinedServer?: string | null
  endedServer?: { address: string; time: number } | null
  enableBackgroundHost(): void
  setMsg(text: string): void
  refusedForPunkBuster(): void
  awaitServer(): void
}

function waitingFor(state: number, key: boolean) {
  switch (state) {
    case 3:
      return key ? "Waiting for CD key authorization…" : "Waiting for the server to respond…"
    case 4:
      return "Requesting a server slot…"
    case 5:
      return "Receiving game state…"
    case 6:
      return "Loading the map…"
    case 7:
      return "Waiting for the first game update…"
    default:
      return undefined
  }
}

export function clientState(page: ClientPage) {
  return (
    state: number,
    address: string | null,
    downloading: boolean,
    receivingFromServer: boolean,
    map: string | null,
    mode: string | null,
    awaitingKey: boolean,
    refusedPassword: boolean,
    needsPunkBuster: boolean
  ) => {
    const { Module: engine, gameLaunch, transport, overlay } = page
    page.connectionState = state
    gameLaunch?.answered?.(state, refusedPassword)
    if (receivingFromServer || state === 3 || state === 8) {
      engine.dismissDownloadError?.()
    }
    if (state === 8 && address && gameLaunch) {
      if (!page.failed) {
        GameLaunch.remember(address, map, mode)
      }
      page.joinedServer = address
      page.cod2HostPanel?.prepare()
      page.endedServer = null
    } else if (state < 5) {
      if (page.joinedServer) {
        page.endedServer = { address: page.joinedServer, time: performance.now() }
      }
      page.joinedServer = null
    }
    if (state !== 8) {
      page.voiceInput.reset()
    }
    page.enableBackgroundHost()
    page.cod2HostPanel?.show()
    if (page.failed) {
      return
    }

    // Only a direct join borrows the canvas for a download. Restore the loading
    // panel while the filesystem and renderer restart for that join.
    const restore = engine.restoreLoadingPanel
    engine.restoreLoadingPanel = !!downloading && (!!restore || overlay.style.display !== "none")
    const detail = waitingFor(state, awaitingKey)
    if (!downloading && (transport.socket || transport.workerRoute) && detail) {
      if (restore) {
        overlay.style.display = "grid"
      }
      page.setMsg(detail)
      if (page.cod2StartCard?.active) {
        const server = state === 3 && !awaitingKey && gameLaunch?.address
        page.cod2StartCard.waiting(
          detail,
          state === 3 && !!awaitingKey,
          server ? () => transport.keyServer(server) : null
        )
      }
      return
    }
    if (needsPunkBuster && gameLaunch?.address && page.cod2StartCard?.active) {
      page.refusedForPunkBuster()
      return
    }
    if (state < 3 && page.cod2HostedServer?.idle && !page.hostedHostRelay) {
      page.awaitServer()
      return
    }
    const revealing = overlay.style.display !== "none"
    overlay.style.display = "none"
    page.cod2StartCard?.close()
    page.cod2HostPanel?.show()
    page.canvas.focus()
    engine.showRecording?.(state)
    if (revealing) {
      page.input.refreshHiddenCursor()
    }
  }
}
