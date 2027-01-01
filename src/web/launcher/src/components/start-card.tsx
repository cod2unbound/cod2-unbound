import { useEffect, useEffectEvent, useState } from "react"

import { Mark } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { Progress } from "@/components/ui/progress"
import { exportName } from "@/core/hosting-config"
import { keysSilentWords } from "@/lib/key-silence.ts"
import { saveFile } from "@/lib/save-file"
import { serverEndTitle, serverStartTitle, serverStartWords } from "@/lib/server-start.ts"
import { escapeCancels, refusedTitle, refusedWords, startButtons } from "@/lib/start-card.ts"
import type { StartState } from "@/lib/start-card.ts"

/* The one card a player sees between Launch and the game: Home dimmed behind it, one bar for the whole start, and
   Cancel. A start that fails says why on the same card, with the way to put it right. File names, counts and graphics
   programs never show here; the game page writes them to the browser's console. */
export function StartCard({
  state,
  onCancel,
  onSetup,
}: {
  state: StartState
  onCancel: () => void
  onSetup?: () => void
}) {
  const failed = !!state.failed
  const { server } = state
  const [details, setDetails] = useState(false)
  // A server that needs PunkBuster: our words first, its own behind Show Details.
  const refused = failed && state.punkbuster !== undefined
  const act = {
    back: onCancel,
    help: onSetup,
    log: () => {
      if (server) {
        saveFile({
          name: exportName({ name: server.called }) + "-log.txt",
          data: new Blob([server.log], { type: "text/plain" }),
        })
      }
    },
  }
  const buttons = startButtons(state)
  // On the whole page: a click beside the card takes the focus from Cancel, and Escape still has to work.
  const press = useEffectEvent((event: KeyboardEvent) => {
    if (!escapeCancels(state, event)) {
      return
    }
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
        className="flex w-130 flex-col gap-4 rounded-window glass p-5.5 max-w-dialog"
      >
        <div className="flex items-center gap-3.5">
          <Mark size={44} />
          <div className="flex min-w-0 flex-1 flex-col gap-0.75">
            <span id="start-title" className="t-panel">
              {!failed
                ? "Starting Call of Duty 2"
                : refused
                  ? refusedTitle
                  : server
                    ? server.start
                      ? serverStartTitle
                      : serverEndTitle
                    : "Call of Duty 2 couldn’t start"}
            </span>
            <span
              id="start-detail"
              className="t-sub"
              role={failed ? "alert" : state.keysSilent ? "status" : undefined}
            >
              {failed
                ? refused
                  ? refusedWords
                  : server
                    ? serverStartWords(server)
                    : state.failed
                : state.keysSilent
                  ? keysSilentWords
                  : (state.detail ?? "Opening your game files from this browser.")}
            </span>
          </div>
        </div>
        {refused && details && (
          <div className="flex flex-col gap-1.5">
            <span className="text-xs font-semibold text-muted-foreground">The server’s own words</span>
            <p className="m-0 rounded-well border bg-well px-3.5 py-3 font-mono text-xs leading-help wrap-anywhere text-muted-foreground select-text">
              {state.punkbuster}
            </p>
          </div>
        )}
        {!failed && <Progress value={Math.round(state.progress * 100)} aria-label="Starting the game" />}
        <div className="flex items-center justify-between gap-3">
          {refused && state.punkbuster && (
            <Button variant="quiet" aria-expanded={details} onClick={() => setDetails(!details)}>
              {details ? "Hide Details" : "Show Details"}
            </Button>
          )}
          <span className="t-help">
            {!failed && "The game takes over this tab. Quit from its own menu to come back here."}
          </span>
          <div className="flex shrink-0 gap-2">
            {buttons.map(({ act: name, label, gold }, index) => (
              // Cancel keeps the focus while the game starts. On a card that fails the buttons are new, and the last one takes it.
              <Button
                key={`${name}${failed}`}
                variant={gold ? "prominent" : "default"}
                onClick={act[name]}
                autoFocus={index === buttons.length - 1}
              >
                {label}
              </Button>
            ))}
          </div>
        </div>
      </div>
    </div>
  )
}
