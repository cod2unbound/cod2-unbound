import { Mark } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { Progress } from "@/components/ui/progress"

export type StartState = { progress: number; detail?: string; failed?: string; offerSetup?: boolean | "key" }

/* The one card a player sees between Launch and the game: Home dimmed behind it, one bar for the whole start, and
   Cancel. A start that fails says why on the same card, with the way back. Where a CD key puts it right, the card
   leads to the key: first in line when the game stopped for it, beside Cancel while the server still asks for it.
   File names, counts and graphics programs never show here; the game page writes them to the browser's console. */
export function StartCard({ state, onCancel, onSetup }: { state: StartState; onCancel: () => void; onSetup?: () => void }) {
  const failed = !!state.failed
  const needsKey = failed && state.offerSetup === "key"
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
            <span id="start-detail" className="t-sub" role={failed ? "alert" : undefined}>
              {failed ? state.failed : state.detail ?? "Opening your game files from this browser."}
            </span>
          </div>
        </div>
        {!failed && <Progress value={Math.round(state.progress * 100)} aria-label="Starting the game" />}
        <div className="flex items-center justify-between gap-3">
          <span className="t-help">
            {!failed && "The game takes over this tab. Quit from its own menu to come back here."}
          </span>
          <div className="flex shrink-0 gap-2">
            {!needsKey && state.offerSetup && onSetup && <Button onClick={onSetup}>{failed ? "Set Up Again…" : "Replace CD Key…"}</Button>}
            <Button key="back" variant={failed && !needsKey ? "prominent" : "default"} onClick={onCancel} autoFocus>
              {failed ? "Back to Home" : "Cancel"}
            </Button>
            {needsKey && onSetup && <Button variant="prominent" onClick={onSetup} autoFocus>Enter CD Key…</Button>}
          </div>
        </div>
      </div>
    </div>
  )
}
