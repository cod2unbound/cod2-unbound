interface ConnectionPage {
  transport: {
    suspended: boolean
    connected: boolean
    hosting: boolean
    ending: string
    workerHost?: { leave(): void }
    leavePlace(place?: string): void
    close(): void
    onDisconnect(): void
  }
  readonly engine: {
    _Sys_WebFrame(): void
    _cod2_web_connection_event(leaving: number): void
    serverFrame?(): void
  }
  readonly connectionState: number
  readonly failed: boolean
  readonly localServerRunning: boolean
  readonly joinedServer?: string
  endedServer?: { address: string; time: number }
  leaveHosted(): void
  resetVoice(): void
  routePlace(): string | undefined
  leaveHost(): void
  lostHost(): void
  serverEnded(reason: string, address: string): void
}

export function installConnection(page: ConnectionPage) {
  const { transport } = page
  let clock: Worker | null = null
  function stopBackgroundClock() {
    clock?.terminate()
    clock = null
  }
  function needsClock() {
    return (
      document.hidden &&
      !page.failed &&
      !transport.suspended &&
      transport.connected &&
      (transport.hosting || page.connectionState >= 3)
    )
  }
  function enableBackgroundHost() {
    if (!needsClock()) {
      stopBackgroundClock()
      return
    }
    if (clock) {
      return
    }
    // Losing the optional timer must not interrupt a connection callback.
    // Retry on a subsequent visibility or connection change.
    try {
      const worker = new Worker("host_clock.js")
      clock = worker
      worker.onmessage = () => {
        if (worker !== clock) {
          return
        }
        if (!needsClock()) {
          stopBackgroundClock()
          return
        }
        page.engine._Sys_WebFrame()
      }
      worker.onerror = () => {
        if (worker === clock) {
          stopBackgroundClock()
        }
      }
      worker.postMessage(null)
    } catch {
      stopBackgroundClock()
    }
  }
  let leaving = false
  let pending = false
  let retryFrame = false
  let timer: ReturnType<typeof setTimeout> | undefined
  function requestDisconnect(exiting: boolean) {
    // Let the game send final packets over the existing route on the queued frame.
    transport.suspended = true
    pending = true
    retryFrame = true
    // Close a stalled socket. Only the game thread can allow a new route,
    // otherwise a late disconnect could go to a different peer.
    timer = setTimeout(() => transport.close(), 2000)
    page.engine._cod2_web_connection_event(exiting ? 1 : 0)
    page.engine._Sys_WebFrame()
  }
  function finishDisconnect() {
    if (!pending) {
      return
    }
    clearTimeout(timer)
    pending = false
    retryFrame = false
    transport.close()
    transport.suspended = leaving || page.failed
  }
  function backgroundFrameComplete() {
    page.engine.serverFrame?.()
    // An older frame already past the event check can coalesce our wakeup.
    if (retryFrame) {
      retryFrame = false
      page.engine._Sys_WebFrame()
    } else {
      clock?.postMessage(null)
    }
  }
  window.addEventListener("pageshow", () => {
    leaving = false
    transport.suspended = pending || page.failed
    if (pending && !page.failed) {
      page.engine._Sys_WebFrame()
    }
    enableBackgroundHost()
  })
  window.addEventListener("pagehide", (event) => {
    if (leaving) {
      return
    }
    leaving = true
    // First, because Firefox can stop this function before its end.
    page.leaveHosted()
    // Safari can freeze both the worker and our timeout in its back/forward
    // cache. Give the local relay its own deadline for this match only.
    if (event?.persisted) {
      transport.workerHost?.leave()
    }
    page.resetVoice()
    stopBackgroundClock()
    transport.leavePlace(page.routePlace())
    transport.suspended = true
    if (!pending) {
      if (!page.failed && page.connectionState >= 3 && transport.connected) {
        requestDisconnect(true)
      } else {
        transport.close()
      }
    }
    page.leaveHost()
  })
  transport.onDisconnect = () => {
    page.resetVoice()
    stopBackgroundClock()
    if (page.localServerRunning) {
      page.lostHost()
    }
    // A listen server and its local player talk over engine loopback.
    if (!page.failed && !transport.suspended && !page.localServerRunning) {
      if (page.connectionState >= 3) {
        requestDisconnect(false)
        if (page.joinedServer) {
          page.serverEnded(transport.ending, page.joinedServer)
        }
      } else if (
        page.endedServer &&
        transport.ending !== "offline" &&
        performance.now() - page.endedServer.time < 5000
      ) {
        page.serverEnded(transport.ending, page.endedServer.address)
      }
    }
    page.endedServer = undefined
  }
  return {
    get leaving() {
      return leaving
    },
    get pending() {
      return pending
    },
    stopBackgroundClock,
    enableBackgroundHost,
    finishDisconnect,
    backgroundFrameComplete,
  }
}
