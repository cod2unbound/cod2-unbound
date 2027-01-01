import type { LoadingState } from "./loading.tsx"

interface DownloadPage {
  readonly failed: boolean
  overlay: HTMLElement
  notice: HTMLElement
  engine: { dismissDownloadError?: (() => void) | null }
  showBar(value: boolean): void
  showLoading(patch: Partial<LoadingState>): void
  setProgress(done: number, total: number, file: string): void
  setMsg(text: string, error?: boolean): void
}

const failures = new Map([
  [-1, "The transfer was interrupted or the file was invalid."],
  [-3, "We couldn’t install the file. Check for an existing file or low storage."],
  [-4, "We couldn’t reach the file host."],
  [-5, "No data arrived for 30 seconds."],
  [-6, "The file doesn’t match the version the game server asked for."],
  [-7, "The download was interrupted."],
  [-8, "The file arrived damaged. Join again to download it once more."],
  [-429, "The file host has too many requests at the moment. Wait a minute, then try again."],
])

export function downloadProgress(page: DownloadPage) {
  const { overlay, notice, engine } = page
  // Joining from the game hides the startup panel. Give a second host or the
  // server a moment to take over and never cover up the game with the panel.
  function schedule(text: string, delay: number, hideAfter?: number) {
    let timer: ReturnType<typeof setTimeout> | undefined
    const dismiss = () => {
      clearTimeout(timer)
      notice.hidden = true
      notice.textContent = ""
      engine.dismissDownloadError = null
    }
    engine.dismissDownloadError = dismiss
    const show = () => {
      if (page.failed || overlay.style.display !== "none") {
        dismiss()
        return
      }
      notice.textContent = text
      notice.hidden = false
      if (hideAfter) {
        timer = setTimeout(dismiss, hideAfter)
      }
    }
    if (!delay) {
      show()
    } else {
      timer = setTimeout(show, delay)
    }
  }
  return (path: string | null, percent: number) => {
    if (page.failed) {
      return
    }
    engine.dismissDownloadError?.()
    page.showBar(!!path && percent >= 0)
    if (!path) {
      page.showLoading({ file: "" })
      return
    }
    const file = path.slice(path.lastIndexOf("/") + 1).replace(/\.tmp$/, "")
    if (percent < 0) {
      page.showLoading({ file: "" })
      // Local storage failures already have their own message box in the game.
      if (percent === -2 || percent === -9) {
        page.setMsg(
          percent === -2
            ? "Not enough room for " + file + ". Free some space on this computer, then join again."
            : "Could not save " +
                file +
                ". Free some space on this computer or restart the browser, then join again.",
          true
        )
        return
      }
      const reason = failures.get(percent) ?? "HTTP " + String(-percent)
      const message = "Could not download " + file + ". " + reason
      page.setMsg(message, true)
      if (overlay.style.display === "none") {
        schedule(message, percent === -3 ? 0 : 1000, 8000)
      }
      return
    }
    if (percent > 100) {
      // The game reads the entire file before keeping it. No frame draws while it does.
      page.setMsg("Checking server files…")
      page.setProgress(100, 100, file)
      schedule("Checking " + file + "…", 300)
      return
    }
    page.setMsg("Downloading server files…")
    page.setProgress(percent, 100, file + " · " + String(percent) + "%")
  }
}
