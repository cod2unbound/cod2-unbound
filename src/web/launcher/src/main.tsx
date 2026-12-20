import "@/styles/global.css"

import { StrictMode, useSyncExternalStore } from "react"
import { createRoot } from "react-dom/client"

import { App } from "@/app"
import { createLauncher } from "@/app-state"
import type { StartState } from "@/components/start-card"

// A failed classic script can still be loading when the module runs.
// The page reports any permanent failure after the last retry finishes.
const retrying = () => document.querySelector("script[data-launcher-retry]")
if (retrying()) {
  window.addEventListener("load", () => { if (!retrying()) mount() }, { once: true })
} else {
  mount()
}

function mount() {
  const launcher = createLauncher()
  const root = createRoot(document.getElementById("launcher")!)

  /* `?start` is the launcher drawn inside the game page while the game starts: Home, inert and dimmed, under the
     starting card. The game page reports progress through `cod2Start.update`; nothing else on the page runs. */
  if (new URLSearchParams(location.search).has("start")) {
    let state: StartState = { progress: 0 }
    const listeners = new Set<() => void>()
    ;(window as any).cod2Start = {
      update(patch: Partial<StartState>) {
        state = { ...state, ...patch, progress: Math.max(state.progress, Math.min(1, patch.progress ?? state.progress)) }
        for (const listener of listeners) listener()
      },
    }
    function leave(setup = false) {
      const home = GameLaunch.cancelStart(window.parent.location.href)
      window.parent.location.replace(setup ? home + "#setup" : home)
    }

    function Start() {
      const current = useSyncExternalStore(
        listener => {
          listeners.add(listener)
          return () => listeners.delete(listener)
        },
        () => state
      )
      return <App launcher={launcher} start={{ state: current, leave }} />
    }
    root.render(<StrictMode><Start /></StrictMode>)
  } else {
    root.render(<StrictMode><App launcher={launcher} /></StrictMode>)
    launcher.start()
  }
}
