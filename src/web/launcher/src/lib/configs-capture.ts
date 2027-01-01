import { keyFromButton, keyFromWheel } from "../core/bindings.ts"
import { keyFromEvent } from "../core/page-keys.ts"
import type { PageKey } from "../core/page-keys.ts"

// Waits for one key, button or wheel step and keeps it from doing anything else in the page.

export interface Heard {
  /** The game's key, or null when the game has none for it. */
  readonly key: number | null
  /** The pressed key's place on the keyboard and what it types, for the drawing. */
  readonly code: string | null
  readonly label: string | null
}

type Events = Pick<EventTarget, "addEventListener" | "removeEventListener">
const isKey = (event: Event): event is Event & PageKey & { readonly key: string; readonly repeat: boolean } =>
  "keyCode" in event && typeof event.keyCode === "number" && "code" in event && typeof event.code === "string"
const isPress = (event: Event): event is Event & { readonly button: number } =>
  "button" in event && typeof event.button === "number"
const isWheel = (event: Event): event is Event & { readonly deltaY: number } =>
  "deltaY" in event && typeof event.deltaY === "number"

const inputs = [
  "keydown",
  "keyup",
  "mousedown",
  "mouseup",
  "wheel",
  "pointerdown",
  "pointerup",
  "click",
  "auxclick",
  "contextmenu",
] as const
type Input = "key" | "button" | "wheel"
/** What still belongs to the press that was taken: the page must not see its release or its click either. */
const tail: Readonly<Record<Input, ReadonlyArray<string>>> = {
  key: ["keyup"],
  button: ["mouseup", "pointerup", "click", "auxclick", "contextmenu"],
  wheel: ["wheel"],
}
const release = { afterButton: 60, afterWheel: 400, atMost: 2000 }

const swallow = (event: Event) => {
  // Without its pointer event's default a browser sends no mouse event at all.
  if (event.type !== "pointerdown") {
    event.preventDefault()
  }
  event.stopImmediatePropagation()
}

/** Calls `heard` for each key until it answers true or `stop` is called. Escape and a lost window end it. */
export function listenForKeys(
  target: Events,
  heard: (press: Heard) => boolean,
  ended: () => void,
  own: (event: Event) => boolean = () => false
): () => void {
  let listening = true
  let last: Input | null = null
  let timer: ReturnType<typeof setTimeout> | undefined

  const remove = () => {
    clearTimeout(timer)
    for (const name of inputs) {
      target.removeEventListener(name, take, { capture: true })
    }
    target.removeEventListener("blur", end)
  }
  const removeAfter = (delay: number) => {
    clearTimeout(timer)
    timer = setTimeout(remove, delay)
  }
  const stop = () => {
    if (!listening) {
      return
    }
    listening = false
    if (last === null) {
      remove()
    } else {
      removeAfter(last === "wheel" ? release.afterWheel : release.atMost)
    }
  }
  const end = () => {
    if (!listening) {
      return
    }
    stop()
    ended()
  }
  const tell = (input: Input, press: Heard) => {
    last = input
    if (heard(press)) {
      stop()
    }
  }
  function take(event: Event) {
    if (!listening) {
      if (last === null || !tail[last].includes(event.type)) {
        return
      }
      swallow(event)
      if (event.type === "keyup") {
        remove()
      }
      if (event.type === "mouseup") {
        removeAfter(release.afterButton)
      }
      return
    }
    if (own(event)) {
      return
    }
    swallow(event)
    if (event.type === "keydown" && isKey(event)) {
      if (event.repeat) {
        return
      }
      last = "key"
      if (event.code === "Escape") {
        return end()
      }
      tell("key", {
        key: keyFromEvent(event),
        code: event.code,
        label: event.key.length === 1 ? event.key.toUpperCase() : null,
      })
    } else if (event.type === "mousedown" && isPress(event)) {
      tell("button", { key: keyFromButton(event.button), code: null, label: null })
    } else if (event.type === "wheel" && isWheel(event)) {
      const key = keyFromWheel(event.deltaY)
      if (key !== null) {
        tell("wheel", { key, code: null, label: null })
      }
    }
  }
  for (const name of inputs) {
    target.addEventListener(name, take, { capture: true, passive: false })
  }
  target.addEventListener("blur", end)
  return stop
}
