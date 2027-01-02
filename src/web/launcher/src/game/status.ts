import { setRecoveryAction } from "./recovery.ts"
import { startProblem } from "./words.ts"
import type { LoadingState } from "./loading.tsx"
import type { LaunchCard } from "./card.ts"

type Patterns = Array<[RegExp, string]>
interface StatusPage {
  engineRecord: string
  readonly runtimeReady: boolean
  readonly started: boolean
  card: LaunchCard
  log(level: "info" | "warn" | "debug", message: string): void
  showLoading(patch: Partial<LoadingState>): void
}

export function installStatus(page: StatusPage) {
  // Console lines and status details can contain private values. Keep only
  // fixed event names and elapsed times, even for an unrecognized error.
  const events: Array<{ ms: number; label: string }> = []
  const stages: Patterns = [
    [/^(Checking your|Scanning|Reading|Opening|Mounting|Preparing|Copying|Cached) /, "game files"],
    [/^Starting/, "starting game"],
    [/^(Waiting for server|Requesting a server|Receiving game|Waiting for the first)/, "connecting"],
    [/^Downloading /, "downloading"],
    [/^Loading /, "loading"],
    [/^Saving /, "saving profile"],
  ]
  const failures: Patterns = [
    [/out of memory/i, "out of memory"],
    [/storage|quota|free (?:some )?space|save files/i, "storage"],
    [/does not match this build|out of date|build record/i, "build mismatch"],
    [/too many requests/i, "host busy"],
    [/WebGL|graphics/i, "graphics"],
    [/could not download/i, "download"],
    [/could not save/i, "save failed"],
  ]

  function recordStatus(text: string, error: boolean, cause?: string) {
    const event = cause ?? (error ? failures : stages).find(([pattern]) => pattern.test(text))?.[1]
    const label = error ? "error - " + (event ?? "other") : event
    if (!label || events.at(-1)?.label === label) {
      return
    }
    if (events.length === 32) {
      events.shift()
    }
    events.push({ ms: Math.round(performance.now()), label })
  }
  const saveLog = document.getElementById("saveLog")
  if (saveLog) {
    setRecoveryAction(saveLog, () => {
      const lines = [
        "Multiplayer startup log",
        "Build " + page.engineRecord,
        "Runtime ready " + String(page.runtimeReady),
        "Game started " + String(page.started),
        ...events.map((e) => String(e.ms) + " ms  " + e.label),
      ]
      const link = document.createElement("a")
      link.download = "multiplayer-log.txt"
      link.href = URL.createObjectURL(new Blob([lines.join("\n") + "\n"], { type: "text/plain" }))
      try {
        link.click()
      } finally {
        setTimeout(() => URL.revokeObjectURL(link.href), 1000)
      }
    })
  }
  function setMsg(message = "", error = false) {
    if (page.card.active && message) {
      page.log(error ? "warn" : "info", message)
    }
    const problem = error ? startProblem(message) : undefined
    recordStatus(message, error, problem?.cause)
    page.showLoading({ message: problem?.words ?? message, error })
  }
  function showBar(showProgress: boolean) {
    page.showLoading({ showProgress })
  }
  function setProgress(done: number, total: number, file = "") {
    const fraction = total > 0 ? Math.max(0, Math.min(1, done / total)) : undefined
    if (page.card.active && !page.started) {
      if (fraction !== undefined) {
        page.card.progress(0.05 + 0.4 * fraction)
      }
      if (file) {
        page.log("debug", file)
      }
    }
    page.showLoading({ file, percent: fraction === undefined ? undefined : 100 * fraction })
  }
  return { setMsg, showBar, setProgress }
}

export function fmtMB(n: number) {
  return (n / (1024 * 1024)).toFixed(1) + " MB"
}

// Home covers the panel with its own card. Keep the latest standalone state
// for a failed frame or a later server transfer, without rendering underneath.
export function panelUpdates(overlay: HTMLElement, render: (patch: Partial<LoadingState>) => void) {
  const root = document.documentElement
  let pending: Partial<LoadingState> | undefined
  let scheduled = false
  function hidden() {
    return overlay.style.display === "none" || root.classList.contains("starting")
  }
  function flush() {
    if (!pending || hidden()) {
      return
    }
    const patch = pending
    pending = undefined
    render(patch)
  }
  const changes = new MutationObserver(flush)
  changes.observe(root, { attributes: true, attributeFilter: ["class"] })
  changes.observe(overlay, { attributes: true, attributeFilter: ["style"] })
  return (patch: Partial<LoadingState>) => {
    pending = Object.assign(pending ?? {}, patch)
    if (hidden()) {
      return
    }
    // An error or a change to the interactive controls must be ready for the
    // next input. Byte counts can arrive far more often than the screen paints.
    if (patch.error || "disabled" in patch || "setup" in patch || "picking" in patch) {
      flush()
    } else if (!scheduled) {
      scheduled = true
      // Browsers can suspend animation frames while the picker waits. Keep
      // the accessible status current even when the page hasn’t painted.
      setTimeout(() => {
        scheduled = false
        flush()
      }, 16)
    }
  }
}
