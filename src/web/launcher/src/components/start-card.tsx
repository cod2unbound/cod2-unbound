import { Mark } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { Progress } from "@/components/ui/progress"

export type StartState = { progress: number; failed?: string; offerSetup?: boolean }

/* The one card a player sees between Launch and the game: Home dimmed behind it, one bar for the whole start, and
   Cancel. A start that fails says why on the same card, with the way back. File names, counts and graphics programs
   never show here; the game page writes them to the browser's console. */
export function StartCard({ state, onCancel, onSetup }: { state: StartState; onCancel: () => void; onSetup?: () => void }) {
  const failed = !!state.failed
  return (
    <div className="fixed inset-0 z-40 flex items-center justify-center" style={{ background: "color-mix(in srgb, var(--scrim) 80%, transparent)" }}>
      <div
        role={failed ? "alertdialog" : "dialog"}
        aria-modal="true"
        aria-labelledby="start-title"
        aria-describedby="start-detail"
        className="glass flex w-[520px] max-w-[calc(100vw-32px)] flex-col gap-4 rounded-window p-[22px]"
      >
        <div className="flex items-center gap-3.5">
          <Mark size={44} />
          <div className="flex min-w-0 flex-1 flex-col gap-[3px]">
            <span id="start-title" className="t-panel">{failed ? "Call of Duty 2 couldn’t start" : "Starting Call of Duty 2"}</span>
            <span id="start-detail" className="t-sub" role={failed ? "alert" : undefined}>
              {failed ? state.failed : "Opening your game files from this browser."}
            </span>
          </div>
        </div>
        {!failed && <Progress value={Math.round(state.progress * 100)} aria-label="Starting the game" />}
        <div className="flex items-center justify-between gap-3">
          <span className="t-help">
            {failed ? "Nothing was changed. Your config and key are safe." : "The game takes over this tab. Quit from its own menu to come back here."}
          </span>
          <div className="flex shrink-0 gap-2">
            {failed && state.offerSetup && onSetup && <Button onClick={onSetup}>Set Up Again…</Button>}
            <Button variant={failed ? "prominent" : "default"} onClick={onCancel} autoFocus>
              {failed ? "Back to Home" : "Cancel"}
            </Button>
          </div>
        </div>
      </div>
    </div>
  )
}
