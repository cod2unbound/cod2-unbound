import type { ServerStart } from "./server-start.ts"

/** `offerSetup` says that setup can put it right, or only another CD key. `keysSilent` says why the server lets nobody in.
 * `server` is a saved server that didn't start or stopped at a later map: what it is called, and what it said.
 * `punkbuster` is there when a server sent the player away for it: that server's own words, or nothing. */
export type StartState = {
  punkbuster?: string
  progress: number
  detail?: string
  failed?: string
  offerSetup?: boolean | "key"
  keysSilent?: boolean
  server?: ServerStart & { start?: boolean; called: string; log: string }
}

export type StartButton = { act: "back" | "help" | "log"; label: string; gold: boolean }

/** A server sent the player away for PunkBuster. Its own words advise a switch that this game doesn't have. */
export const refusedTitle = "This server needs PunkBuster"
export const refusedWords =
  "The server sent you away. CoD2 Unbound doesn’t include PunkBuster, and there is nothing you can turn on."

/** Where Back to Servers leads: the list the game was started from, or the whole one. */
export const serversPage = (back: string): string => {
  const [page = "", list = ""] = back.split("#", 2)
  return `${page}#${["favorites", "recent"].includes(list) ? list : "servers"}`
}

/** What decides whether a key is a plain press of Escape. */
export type PressedKey = Pick<
  KeyboardEvent,
  "key" | "repeat" | "isComposing" | "defaultPrevented" | "altKey" | "ctrlKey" | "metaKey" | "shiftKey"
>

/** Escape does what Cancel does while the game starts. A start that failed keeps its card until a button is chosen,
 * so that a press meant for Cancel can't take the reason away unread. */
export const escapeCancels = ({ failed }: StartState, event: PressedKey): boolean =>
  !failed &&
  event.key === "Escape" &&
  !event.repeat &&
  !event.isComposing &&
  !event.defaultPrevented &&
  !event.altKey &&
  !event.ctrlKey &&
  !event.metaKey &&
  !event.shiftKey

/** The starting card's buttons, from left to right. The last one has the focus. A start that failed offers the way
 * to put it right there, in gold, and leads home only where nothing helps. While the game still starts, that place
 * is Cancel's. */
export function startButtons({ failed, offerSetup, server, punkbuster }: StartState): Array<StartButton> {
  if (failed && punkbuster !== undefined) {
    return [{ act: "back", label: "Back to Servers", gold: true }]
  }
  if (failed && server) {
    const back = { act: "back", label: "Back to Hosting", gold: true } as const
    return server.map && !server.damaged ? [back] : [{ act: "log", label: "Download Log", gold: false }, back]
  }
  if (failed) {
    const help = offerSetup && (offerSetup === "key" ? "Enter CD Key…" : "Set Up Again…")
    const back = { act: "back", label: "Back to Home", gold: !help } as const
    return help ? [back, { act: "help", label: help, gold: true }] : [back]
  }
  const cancel = { act: "back", label: "Cancel", gold: false } as const
  return offerSetup === "key" ? [{ act: "help", label: "Replace CD Key…", gold: false }, cancel] : [cancel]
}
