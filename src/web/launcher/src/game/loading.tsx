import "./page.css"
import { StartHeading, startFrame } from "@/components/start-frame"
import { Button, buttonVariants } from "@/components/ui/button"
import { Progress } from "@/components/ui/progress"
import { useSyncExternalStore } from "react"
import { flushSync } from "react-dom"
import { createRoot } from "react-dom/client"

export interface LoadingState {
  message: string
  error: boolean
  showProgress: boolean
  percent?: number
  file: string
  setup: boolean
  disabled: boolean
  resume: string
  change: boolean
  clear: boolean
  picking: boolean
}

function loadingStore() {
  let state: LoadingState = {
    message: "Loading the game…",
    error: false,
    showProgress: false,
    file: "",
    setup: false,
    disabled: true,
    resume: "",
    change: false,
    clear: false,
    picking: false,
  }
  const listeners = new Set<() => void>()
  return {
    snapshot: () => state,
    subscribe: (listener: () => void) => {
      listeners.add(listener)
      return () => listeners.delete(listener)
    },
    update: (patch: Partial<LoadingState>) => {
      state = { ...state, ...patch }
      for (const listener of listeners) {
        listener()
      }
    },
  }
}

function directoryInput(element: HTMLInputElement | null) {
  element?.setAttribute("webkitdirectory", "")
}

// The game canvas and the input listeners live outside this root. Keep the
// file input mounted through status changes so a picker can finish its work.
function Loading({ store, guide }: { store: ReturnType<typeof loadingStore>; guide?: string }) {
  const view = useSyncExternalStore(store.subscribe, store.snapshot)
  const folder = view.setup && !view.disabled && (!view.showProgress || view.error)
  const title = folder
    ? "Choose your game folder"
    : view.error
      ? "Call of Duty 2 couldn’t start"
      : view.message === "Game closed."
        ? "Call of Duty 2"
        : "Starting Call of Duty 2"
  return (
    <>
      {guide && (
        <div className="game-wordmark" aria-hidden="true">
          <img src="wordmark.svg" alt="" className="block h-4.25 in-data-[theme=light]:hidden" />
          <img src="wordmark-ink.svg" alt="" className="hidden h-4.25 in-data-[theme=light]:block" />
        </div>
      )}
      <section className={startFrame} aria-labelledby="start-title" aria-describedby="start-detail">
        <StartHeading
          title={title}
          branded={!!guide}
          status
          alert={view.error}
          detail={
            <span id="msg" className="wrap-anywhere">
              {view.message}
            </span>
          }
        />
        {view.showProgress && !view.error && (
          <Progress
            id="bar"
            value={view.percent === undefined ? null : Math.round(view.percent)}
            aria-label="Game files"
          />
        )}
        <div id="fileLine" className="t-help wrap-anywhere" hidden={!view.file || view.error}>
          {view.file}
        </div>
        <div id="setup" hidden={!folder}>
          <div className="flex flex-wrap justify-end gap-2" id="actions">
            {guide && (
              <a
                className={buttonVariants()}
                id="installGuide"
                href={guide}
                target="_blank"
                rel="noopener noreferrer"
              >
                Game Files Guide
              </a>
            )}
            <Button id="clearBtn" disabled={view.disabled} hidden={!view.clear}>
              Clear Cache
            </Button>
            <Button id="changeBtn" disabled={view.disabled} hidden={!view.change}>
              Change Folder
            </Button>
            <Button
              id="pickBtn"
              disabled={view.disabled}
              hidden={view.change}
              variant={view.resume ? "default" : "prominent"}
            >
              Choose Game Folder
            </Button>
            <Button id="resumeBtn" disabled={view.disabled} variant="prominent" hidden={!view.resume}>
              {view.resume}
            </Button>
          </div>
          <div id="pickFallback" hidden={!view.picking}>
            <input
              ref={directoryInput}
              className="mbs-3 max-w-full"
              id="folderInput"
              type="file"
              aria-label="Game folder"
              multiple
            />
          </div>
        </div>
        <div id="shaders" hidden />
        <div id="gpuPrograms" hidden>
          <label htmlFor="gpuProgress">Graphics programs</label> <progress id="gpuProgress" />{" "}
          <span id="gpuStatus" />
        </div>
        <div className="flex flex-wrap justify-end gap-2" id="recovery">
          <Button id="saveLog" hidden={!view.error}>
            Save Log
          </Button>
          <Button id="retry" variant="prominent" hidden>
            Restart Game
          </Button>
        </div>
      </section>
    </>
  )
}

export function mount(panel: HTMLElement, launcher?: { home: string; guide: string }) {
  // The host may forbid storage before a player can choose a folder.
  try {
    const home = new URL("./", launcher?.home ?? location.href)
    const raw: unknown = JSON.parse(localStorage.getItem("cod2:" + home.pathname + ":preferences") ?? "null")
    const page = raw && typeof raw === "object" && "page" in raw ? raw.page : null
    const saved = page && typeof page === "object" && "appearance" in page ? page.appearance : null
    document.documentElement.dataset.theme =
      saved === "light" || (saved !== "dark" && matchMedia("(prefers-color-scheme: light)").matches)
        ? "light"
        : "dark"
  } catch {
    // Keep the default theme.
  }
  const store = loadingStore()
  const root = createRoot(panel)
  // Controls must exist before the engine installs callbacks on this turn.
  flushSync(() => root.render(<Loading store={store} guide={launcher?.guide} />))
  return store.update
}
