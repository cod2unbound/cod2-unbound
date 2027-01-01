import { isNode } from "@/lib/targets.ts"
import { cn } from "cn"
import { KeyboardIcon, MouseIcon } from "lucide-react"
import { useEffect, useEffectEvent, useRef, useState } from "react"

import { KeyCap } from "@/components/configs-parts"
import {
  dialogPanel,
  dialogText,
  dialogTitle,
  sheetButton,
  sheetHead,
  sheetPanel,
  sheetProminent,
  sheetSymbol,
} from "@/components/controls"
import { Button } from "@/components/ui/button"
import { Dialog, DialogContent, DialogDescription, DialogTitle } from "@/components/ui/dialog"
import { keyName, refusal } from "@/lib/configs-binds"
import { listenForKeys } from "@/lib/configs-capture"
import type { Heard } from "@/lib/configs-capture"
import { withPress } from "@/lib/configs-keyboard"
import type { KeyboardStore } from "@/lib/configs-keyboard-store"

/* Pressing keys or buttons to see what the game hears for each. Pressed keys correct the drawing. */

const kept = 8

export function TryKeys({
  kind,
  keyboard,
  mac,
  onClose,
}: {
  kind: "keys" | "buttons"
  keyboard: KeyboardStore
  mac: boolean
  onClose: () => void
}) {
  const [presses, setPresses] = useState<ReadonlyArray<Heard>>([])
  const buttons = useRef<HTMLDivElement>(null)
  const keys = kind === "keys"
  const heard = useEffectEvent((press: Heard) => {
    if (keys !== (press.code !== null)) {
      return
    }
    setPresses((before) =>
      [press, ...before.filter((other) => other.key !== press.key || other.code !== press.code)].slice(
        0,
        kept
      )
    )
    if (press.code !== null) {
      keyboard.set(withPress(keyboard.state, press.code, press.key, press.label))
    }
  })
  const close = useEffectEvent(onClose)
  useEffect(
    () =>
      listenForKeys(
        window,
        (press) => {
          heard(press)
          return false
        },
        () => close(),
        (event) =>
          isNode(event.target) && buttons.current?.contains(event.target) === true && !("key" in event)
      ),
    []
  )

  return (
    <Dialog
      open
      onOpenChange={(open) => {
        if (!open) {
          onClose()
        }
      }}
    >
      <DialogContent
        showCloseButton={false}
        className={cn(
          dialogPanel,
          sheetPanel,
          "dialog-content:inset-bs-19 w-115 translate-y-0 short-window:dialog-content:inset-bs-4"
        )}
      >
        <div className={sheetHead}>
          <span aria-hidden className={sheetSymbol}>
            {keys ? <KeyboardIcon /> : <MouseIcon />}
          </span>
          <div className="flex flex-col gap-1">
            <DialogTitle className={cn(dialogTitle, "text-subhead font-panel")}>
              {keys ? "Verify your keyboard" : "Learn your mouse buttons"}
            </DialogTitle>
            <DialogDescription className={dialogText}>
              {keys
                ? "Press the keys that look wrong in the drawing, one at a time. The keys you press here do nothing else. Esc stops."
                : "Click each button of your mouse over this page, and turn the wheel. You see which one the game hears. Esc stops."}
            </DialogDescription>
          </div>
        </div>
        <ul
          aria-live="polite"
          className="m-0 flex min-h-40 list-none flex-col gap-1.5 rounded-crate border border-input bg-muted p-4 text-control"
        >
          {presses.length === 0 && (
            <li className="t-sub m-auto">{keys ? "Waiting for a key…" : "Waiting for a button…"}</li>
          )}
          {presses.map(({ key, code, label }) => (
            <li key={`${code} ${key}`} className="flex items-center gap-2.5 not-first:text-muted-foreground">
              <KeyCap>{label ?? (key === null ? (code ?? "?") : keyName(key, mac))}</KeyCap>
              {refusal(key, mac) ?? `The game hears ${keyName(key ?? 0, mac)}.`}
            </li>
          ))}
        </ul>
        <div ref={buttons} className="flex justify-end gap-2">
          {keys && (
            <Button
              size="md"
              className={sheetButton}
              onClick={() => {
                keyboard.set({ ...keyboard.state, pressed: {} })
                setPresses([])
              }}
            >
              Forget Pressed Keys
            </Button>
          )}
          <Button autoFocus size="md" variant="prominent" className={sheetProminent} onClick={onClose}>
            Done
          </Button>
        </div>
      </DialogContent>
    </Dialog>
  )
}
