import "@/styles/global.css"

import { StrictMode, useSyncExternalStore } from "react"
import { createRoot } from "react-dom/client"

import { App } from "@/app"
import { createLauncher } from "@/app-state"
import { HostPanel } from "@/components/host-panel"
import type { HostActions, HostState } from "@/components/host-panel"
import { escapeCancels, serversPage } from "@/lib/start-card.ts"
import type { StartState } from "@/lib/start-card.ts"

// A failed classic script can still be loading when the module runs.
// The page reports any permanent failure after the last retry finishes.
const retrying = () => document.querySelector("script[data-launcher-retry]")
if (retrying()) {
  window.addEventListener(
    "load",
    () => {
      if (!retrying()) {
        mount()
      }
    },
    { once: true }
  )
} else {
  mount()
}

type HostPanelState = { state?: HostState; actions?: HostActions }

function mount() {
  const launcher = createLauncher()
  if (launcher.touch) {
    document.documentElement.classList.add("touch-launcher")
  }
  const container = document.getElementById("launcher")
  if (!container) {
    throw new Error("Missing launcher container.")
  }
  const root = createRoot(container)

  /* `?host` is the panel over a running game: who can join the match in this tab, and why a server is gone. The page is transparent, and the
     game page reports the match through `cod2Host.update`.
     `?start` is the launcher drawn inside the game page while the game starts: Home, inert and dimmed, under the
     starting card. The game page reports progress through `cod2Start.update`; nothing else on the page runs. */
  const query = new URLSearchParams(location.search)
  if (query.has("host")) {
    let shown: HostPanelState = {}
    const listeners = new Set<() => void>()
    const set = (patch: typeof shown) => {
      shown = { ...shown, ...patch }
      for (const listener of listeners) {
        listener()
      }
    }
    window.cod2Host = { connect: (actions) => set({ actions }), update: (state) => set({ state }) }
    // The frame is as large as the bar. A scroll bar that takes room would leave too little of it, and so stay for good.
    document.documentElement.classList.add("bg-transparent", "scheme-dark!", "overflow-hidden")
    document.body.classList.add("bg-transparent")

    function Host() {
      const { state, actions } = useSyncExternalStore(
        (listener) => {
          listeners.add(listener)
          return () => listeners.delete(listener)
        },
        () => shown
      )
      return state && actions ? <HostPanel state={state} actions={actions} /> : null
    }
    root.render(
      <StrictMode>
        <Host />
      </StrictMode>
    )
  } else if (query.has("start")) {
    // Home behind the card can be taller than the window, and nothing in it can be used.
    document.documentElement.classList.add("overflow-hidden")
    let state: StartState = { progress: 0 }
    const listeners = new Set<() => void>()
    window.cod2Start = {
      update(patch: Partial<StartState>) {
        if (patch.failed && !state.failed) {
          launcher.usage.record("error shown", { kind: "the game couldn’t start" })
        }
        state = {
          ...state,
          ...patch,
          progress: Math.max(state.progress, Math.min(1, patch.progress ?? state.progress)),
        }
        for (const listener of listeners) {
          listener()
        }
      },
      press(event) {
        if (!escapeCancels(state, event)) {
          return false
        }
        leave()
        return true
      },
    }
    // The first way out counts. A second one would find the launch request gone and forget where it began.
    let left = false
    function leave(setup: StartState["offerSetup"] = false) {
      if (left) {
        return
      }
      left = true
      const back = GameLaunch.cancelStart(window.parent.location.href)
      // A start that failed offers Home by name, or Hosting. One that was canceled goes back to where it began.
      const home =
        state.failed && state.punkbuster !== undefined
          ? serversPage(back)
          : setup || (state.failed && !state.server)
            ? back.split("#", 1)[0]
            : back
      window.parent.location.replace(setup ? `${home}#${setup === "key" ? "key" : "setup"}` : home)
    }

    function Start() {
      const current = useSyncExternalStore(
        (listener) => {
          listeners.add(listener)
          return () => listeners.delete(listener)
        },
        () => state
      )
      return <App launcher={launcher} start={{ state: current, leave }} />
    }
    root.render(
      <StrictMode>
        <Start />
      </StrictMode>
    )
    launcher.showBehindStart()
  } else {
    root.render(
      <StrictMode>
        <App launcher={launcher} />
      </StrictMode>
    )
    launcher.start()
  }
}
