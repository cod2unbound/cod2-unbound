import { setRecoveryAction } from "./recovery.ts"
import type { LaunchCard } from "./card.ts"
import type { ServerStart } from "@/lib/server-start.ts"
import { closeRecord } from "./profile.ts"

interface WaitingServer {
  readonly idle: boolean
  readonly broken?: unknown
  readonly missing?: unknown
  readonly server: { name: string }
  readonly log: ReadonlyArray<string>
  failed(reason: string): (ServerStart & { start?: boolean }) | null | undefined
}
interface FailurePage {
  readonly console: Pick<Console, "warn" | "error">
  readonly inputEvents: AbortController
  readonly voiceInput: { reset(): void } | null
  readonly gameLaunch?: { home: string; scope: string } | null
  readonly started: boolean
  readonly overlay: HTMLElement
  readonly cod2StartCard?: Pick<LaunchCard, "active" | "open" | "fail" | "send">
  readonly cod2HostPanel?: { remove(): void }
  readonly cod2HostedServer?: WaitingServer
  readonly GameBrand?: { tooManySettings: string }
  readonly Module: {
    gameWrote?: ((line: string) => void) | null
    gameStopped?(reason: unknown): void
    gameClosed?(): Promise<void>
    serverFrame?: (() => void) | null
    _Sys_WebFrame(): void
  }
  failed: boolean
  showBar(visible: boolean): void
  setMsg(text: string, error?: boolean): void
  gameCommand(command: string): void
}

function reasonText(reason: unknown) {
  // Reasons also arrive as strings and as exception objects from other windows.
  if (
    typeof reason === "object" &&
    reason !== null &&
    "message" in reason &&
    typeof reason.message === "string" &&
    reason.message.length > 0
  ) {
    return reason.message
  }
  return String(reason)
}
function reasonName(reason: unknown) {
  return typeof reason === "object" && reason !== null && "name" in reason && typeof reason.name === "string"
    ? reason.name
    : "Error"
}

export function gameFailure(page: FailurePage) {
  function startupMessage(reason: unknown) {
    const message = reasonText(reason)
    if (/Can't create dvar '[^\r\n]*': 1280 dvars already exist/.test(message)) {
      if (page.GameBrand && page.gameLaunch?.home && page.gameLaunch.scope !== GameLaunch.scope) {
        return page.GameBrand.tooManySettings
      }
      return "This config has too many settings for Original 1.3. Remove unused settings or use a smaller config."
    }
    if (!globalThis.crossOriginIsolated && /SharedArrayBuffer|crossOriginIsolated/.test(message)) {
      return "The game needs shared memory. Open the game page directly. If this continues, the host must enable cross-origin isolation."
    }
    if (
      reasonName(reason) === "QuotaExceededError" ||
      /quota exceeded|disk full|no space (?:left|available)/i.test(message)
    ) {
      return "Browser storage is full. Free some space, then reload. Your profile will be kept."
    }
    if (
      /out of memory|allocation failed|cannot enlarge memory|failed to allocate|memory allocation failed/i.test(
        message
      )
    ) {
      return "The game ran out of memory. Close other tabs or apps, then reload."
    }
    return message
  }

  // A browser exception belongs in the local report. Tell the player what to do next.
  function keepReason(reason: unknown) {
    const words = reasonName(reason) + ": " + reasonText(reason)
    page.console.error("[startup]", words)
    page.Module.gameWrote?.("The game could not start. " + words)
  }
  async function storageMessage(reason: unknown) {
    keepReason(reason)
    try {
      const left = await Promise.race([
        Cod2Fs.tryStorage(),
        new Promise<void>((resolve) => {
          setTimeout(resolve, 3000)
        }),
      ])
      if (left === "room") {
        return "This browser has no room left for CoD2 Unbound. Free some space on this computer, then launch again."
      }
    } catch {
      /* A blocked browser might refuse the probe itself. */
    }
    return "This browser didn’t let CoD2 Unbound save files. Close other tabs with it, or restart the browser, then launch again."
  }
  async function folderMessage(
    reason: unknown,
    handle: FileSystemDirectoryHandle
  ): Promise<[string, boolean]> {
    const files = "Your game files could not be read. "
    const message = startupMessage(reason)
    if (!(reason instanceof DOMException) || message !== reason.message) {
      return [files + message, false]
    }
    const opens = await Cod2Fs.folderOpens(handle)
    if (opens && Cod2Fs.refusedStorage(reason)) {
      return [await storageMessage(reason), false]
    }
    keepReason(reason)
    return [
      opens
        ? files + "Set up again to add them."
        : "CoD2 Unbound can’t open your Call of Duty 2 folder any more. Choose it again in Settings › Game Data › Set Up Again, then launch again.",
      true,
    ]
  }
  function startupError(reason: unknown, noKey = false, running = false) {
    page.inputEvents.abort()
    page.voiceInput?.reset()
    if (page.failed) {
      return
    }
    page.failed = true
    page.cod2HostPanel?.remove()
    const { Module: engine, gameLaunch, cod2HostedServer: saved } = page
    const original = reasonText(reason)
    const server = saved?.failed(original)
    const needsKey = noKey === true || original.includes("EXE_ERR_INVALID_CD_KEY")
    // Only a game that actually started can leave a crash notice on Home.
    if (running || saved?.broken) {
      void closeRecord(engine, page.console)
    } else if (page.started && gameLaunch) {
      try {
        sessionStorage.setItem(gameLaunch.scope + "stopped", needsKey ? "key" : "1")
      } catch {
        /* Only the Home notice is lost. */
      }
      if (needsKey) {
        void closeRecord(engine, page.console)
      } else {
        engine.gameStopped?.(reason)
      }
    }
    page.overlay.style.display = "grid"
    page.showBar(false)
    const message = needsKey
      ? "A valid CD key is required to join. Reload to open the game menu, enter your key in Multiplayer Options, then open the server link again."
      : startupMessage(reason)
    function tell(text: string) {
      page.setMsg(text, true)
      const card = page.cod2StartCard
      if (server && !server.start) {
        card?.open(gameLaunch?.home)
      }
      card?.fail(
        needsKey ? "No CD key. The game needs one to join servers." : text,
        needsKey && "key",
        !needsKey && server && saved && text === original
          ? { ...server, called: saved.server.name, log: saved.log.join("\n") + "\n" }
          : undefined
      )
      const retry = document.getElementById("retry")
      if (retry) {
        retry.textContent = "Reload"
        setRecoveryAction(retry, () => location.reload())
        retry.hidden = false
        if (!card?.active) {
          retry.focus?.()
        }
      }
    }
    if (
      !needsKey &&
      message === original &&
      typeof reason === "object" &&
      reason !== null &&
      typeof Cod2Fs !== "undefined" &&
      Cod2Fs.refusedStorage(reason)
    ) {
      void storageMessage(reason).then(tell, () => tell(message))
    } else {
      tell(message)
    }
  }
  return { startupMessage, folderMessage, startupError }
}

export function serverFailure(page: FailurePage, report: ReturnType<typeof gameFailure>["startupError"]) {
  function stop(message: string) {
    report(message, false, true)
    page.gameCommand("quit")
  }
  let waiting = false
  // A saved rotation can begin with a wait. Count only finished frames because
  // a long map load can keep the engine busy until the server is ready.
  function awaitServer() {
    const saved = page.cod2HostedServer
    if (waiting || !saved) {
      return
    }
    waiting = true
    let frames = 0
    let over = false
    window.addEventListener(
      "beforeunload",
      () => {
        over = true
      },
      { once: true }
    )
    const engine = page.Module
    const look = () => {
      if (over || page.failed || !saved.idle) {
        return
      }
      if (saved.missing || saved.broken || frames === 10) {
        stop("The server did not start.")
        return
      }
      setTimeout(() => {
        if (over || page.failed || !saved.idle) {
          return
        }
        engine.serverFrame = () => {
          engine.serverFrame = null
          frames++
          look()
        }
        engine._Sys_WebFrame()
      }, 500)
    }
    look()
  }
  // The refusal can arrive on either side of the connection change.
  let refusalWords = ""
  let refused = false
  function hearRefusal(line: string) {
    if (/^PunkBuster must be Enabled/i.test(line)) {
      refusalWords = line.trim()
      if (refused) {
        page.cod2StartCard?.send({ punkbuster: refusalWords })
      }
    }
  }
  function refusedForPunkBuster() {
    refused = true
    page.cod2StartCard?.send({ punkbuster: refusalWords })
    stop("This server needs PunkBuster")
  }
  function serverStuck() {
    stop("The server stopped with an error.")
  }
  return { awaitServer, hearRefusal, refusedForPunkBuster, serverStuck }
}
