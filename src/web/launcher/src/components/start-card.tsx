import { useEffect, useEffectEvent } from "react"

import { Mark } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { Progress } from "@/components/ui/progress"
import { keysSilentWords } from "@/lib/key-silence.ts"
import { escapeCancels, startButtons, type StartState } from "@/lib/start-card.ts"

/* The one card a player sees between Launch and the game: Home dimmed behind it, one bar for the whole start, and
   Cancel. A start that fails says why on the same card, with the way to put it right. File names, counts and graphics
   programs never show here; the game page writes them to the browser's console. */
export function StartCard({ state, onCancel, onSetup }: { state: StartState; onCancel: () => void; onSetup?: () => void }) {
  const failed = !!state.failed
  const buttons = startButtons(state)
  // On the whole page: a click beside the card takes the focus from Cancel, and Escape still has to work.
  const press = useEffectEvent((event: KeyboardEvent) => {
    if (!escapeCancels(state, event)) return
    event.preventDefault()
    onCancel()
  })
  useEffect(() => {
    addEventListener("keydown", press)
    return () => removeEventListener("keydown", press)
  }, [])
  return (
    <div className="fixed inset-0 z-40 flex items-center justify-center bg-start-scrim">
      <div
        role={failed ? "alertdialog" : "dialog"}
        aria-modal="true"
        aria-labelledby="start-title"
        aria-describedby="start-detail"
        className="glass flex w-130 max-w-dialog flex-col gap-4 rounded-window p-5.5"
      >
        <div className="flex items-center gap-3.5">
          <Mark size={44} />
          <div className="flex min-w-0 flex-1 flex-col gap-0.75">
            <span id="start-title" className="t-panel">{failed ? "Call of Duty 2 couldn’t start" : "Starting Call of Duty 2"}</span>
            <span id="start-detail" className="t-sub" role={failed ? "alert" : state.keysSilent ? "status" : undefined}>
              {failed ? state.failed : state.keysSilent ? keysSilentWords : state.detail ?? "Opening your game files from this browser."}
            </span>
          </div>
        </div>
        {!failed && <Progress value={Math.round(state.progress * 100)} aria-label="Starting the game" />}
        <div className="flex items-center justify-between gap-3">
          <span className="t-help">
            {!failed && "The game takes over this tab. Quit from its own menu to come back here."}
          </span>
          <div className="flex shrink-0 gap-2">
            {buttons.map(({ act, label, gold }, index) => (
              // Cancel keeps the focus while the game starts. On a card that fails the buttons are new, and the last one takes it.
              <Button key={`${act}${failed}`} variant={gold ? "prominent" : "default"} onClick={act === "help" ? onSetup : onCancel} autoFocus={index === buttons.length - 1}>
                {label}
              </Button>
            ))}
          </div>
        </div>
      </div>
    </div>
  )
}
