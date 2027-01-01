import { useEffect, useEffectEvent } from "react"

import type { Launcher } from "@/app-state"
import type { JumpTarget } from "@/lib/jump.ts"
import { loadoutHash } from "@/lib/configs-route"
import { actionFor, isMac, keyIsTaken, returnIsTaken } from "@/lib/shortcuts.ts"
import type { Action } from "@/lib/shortcuts.ts"
import { helpAddress, openSite } from "@/lib/sites.ts"

/* What the shortcuts and Jump to do. Both go through here, so a key and its row in Jump to can't come apart. */

/** The search field of a page, once the page is drawn. */
function focusSearch(tries = 20): void {
  const field = document.querySelector<HTMLInputElement>("input[type=search]")
  if (field) {
    field.focus()
    field.select()
  } else if (tries > 0) {
    requestAnimationFrame(() => focusSearch(tries - 1))
  }
}

function act(
  launcher: Launcher,
  action: Exclude<JumpTarget, { kind: "server" | "loadout" | "pane" }> | { kind: "key"; action: Action },
  launch: () => void
): void {
  const { page, servers } = launcher
  if (action.kind === "page") {
    return launcher.goTo(action.page)
  }
  switch (action.action) {
    case "home":
    case "servers":
    case "library":
    case "configs":
      return launcher.goTo(action.action)
    case "settings":
      return launcher.openSettings()
    case "jump":
    case "shortcuts":
    case "news":
    case "report":
      return page.set({ sheet: action.action })
    case "help":
      return openSite(helpAddress)
    case "launch":
      return launch()
    case "update":
      launcher.openSettings("updates")
      void launcher.checkUpdate(true)
      return
    case "clearRecent":
      return servers.clearRecent()
    case "find":
      if (!document.querySelector("input[type=search]")) {
        launcher.goTo("servers")
      }
      return focusSearch()
    case "refresh":
      launcher.goTo("servers")
      return void (servers.state.refreshing || servers.refresh())
    case "connect":
      launcher.goTo("servers")
      return servers.openConnect()
    case "favorite":
      return void (servers.page && servers.selected && servers.toggleFavorite(servers.selected))
    case "join":
      if (servers.page && servers.state.details?.canJoin) {
        servers.join()
      }
  }
}

export function useCommands(
  launcher: Launcher,
  { enabled, launch }: { enabled: boolean; launch: () => void }
) {
  const start = () => {
    if (!launcher.gameTab.state.running) {
      launch()
    }
  }
  const press = useEffectEvent((event: KeyboardEvent) => {
    const action =
      enabled && !event.defaultPrevented && !keyIsTaken(event.target, document)
        ? actionFor(event, isMac(navigator.platform))
        : null
    if (action === null) {
      return
    }
    // On a button Return presses it, and only on the list of servers does it join.
    if (action === "join" && (!launcher.servers.page || returnIsTaken(event.target))) {
      return
    }
    event.preventDefault()
    act(launcher, { kind: "key", action }, start)
  })
  useEffect(() => {
    addEventListener("keydown", press)
    return () => removeEventListener("keydown", press)
  }, [])
  return (target: JumpTarget): void => {
    if (target.kind === "server") {
      void launcher.join(target.address)
    } else if (target.kind === "loadout") {
      launcher.goTo(loadoutHash(target.id))
    } else if (target.kind === "pane") {
      launcher.openSettings(target.pane)
    } else {
      act(launcher, target, start)
    }
  }
}
