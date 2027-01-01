import { cn } from "cn"
import { useEffect, useId, useState } from "react"

import type { Launcher } from "@/app-state"
import { useConfirm } from "@/components/confirm"
import { Group, Row, Section } from "@/components/parts"
import { RemoveAllSheet } from "@/components/remove-all"
import { Button } from "@/components/ui/button"
import { withoutColors } from "@/core/text"
import { copyText } from "@/lib/copy.ts"
import { lastLog, logEnd } from "@/lib/game-logs.ts"
import { saveToComputer } from "@/lib/save-files.ts"
import { useStore } from "@/lib/use-store"

export function Advanced({ launcher, onClose }: { launcher: Launcher; onClose: () => void }) {
  const { settings } = launcher
  const confirm = useConfirm()
  const [removing, setRemoving] = useState(false)
  const [problem, setProblem] = useState("")
  const reset = async () => {
    if (
      !(await confirm({
        title: "Reset the settings of this page?",
        action: "Reset Settings",
        danger: true,
        body: "Everything in the Settings window goes back to how it started. Loadouts, recordings, screenshots and your CD key stay.",
      }))
    ) {
      return
    }
    setProblem("")
    try {
      settings.reset()
    } catch {
      setProblem("Couldn’t reset the settings. Check your browser storage and try again.")
    }
  }
  return (
    <>
      <LaunchOptions launcher={launcher} />
      <Section title="Troubleshooting">
        <Group>
          <Logs onProblem={setProblem} />
          <Row
            title="Settings of this page"
            detail="Returns everything in this window to how it started. Loadouts, recordings, screenshots and your CD key stay."
          >
            <Button variant="danger" onClick={() => void reset()}>
              Reset Settings…
            </Button>
          </Row>
        </Group>
        {problem && (
          <p role="alert" className="t-help px-1.5 pbs-2 text-negative">
            {problem}
          </p>
        )}
      </Section>
      <Group>
        <Row
          title="Remove everything from this browser"
          detail="Deletes all that this site stored here: game files, loadouts, recordings, screenshots and settings. You choose whether your CD key stays."
        >
          <Button variant="danger" aria-haspopup="dialog" onClick={() => setRemoving(true)}>
            Remove Everything…
          </Button>
        </Row>
      </Group>
      {removing && (
        <RemoveAllSheet
          launcher={launcher}
          onClose={() => setRemoving(false)}
          onSetup={() => {
            setRemoving(false)
            onClose()
            launcher.setup.open()
          }}
        />
      )}
    </>
  )
}

function Logs({ onProblem }: { onProblem: (problem: string) => void }) {
  const [copied, setCopied] = useState("")
  const withLog = async (action: (log: File) => void | Promise<void>) => {
    const log = await lastLog()
    onProblem(log ? "" : "There’s no game log yet. Launch the game once, then try again.")
    if (log) {
      await action(log)
    }
  }
  return (
    <Row
      title="Logs"
      detail="What the game wrote the last time it ran, without passwords, keys and addresses."
    >
      <Button onClick={() => void withLog((log) => saveToComputer(log, "CoD2 Unbound game log.txt"))}>
        Save to Computer…
      </Button>
      <Button
        onClick={() =>
          void withLog(async (log) =>
            setCopied((await copyText(withoutColors(await logEnd(log)))) ? "Copied" : "Couldn’t Copy")
          )
        }
      >
        {copied || "Copy Last Game Log"}
      </Button>
    </Row>
  )
}

/* One option a line. What the game can't take is said while it is typed, and the last lines it could take stay. */
function LaunchOptions({ launcher: { settings } }: { launcher: Launcher }) {
  const saved = useStore(settings, () => settings.preferences.extraOptions)
  const [text, setText] = useState(saved)
  const [problem, setProblem] = useState("")
  const help = useId()
  useEffect(() => {
    setText(saved)
    setProblem("")
  }, [saved])
  const change = (next: string) => {
    setText(next)
    try {
      GameLaunch.launchOptions(next)
      setProblem("")
    } catch (error) {
      setProblem(error instanceof Error ? error.message : "The game can’t take these options.")
    }
  }
  const save = (next: string) => {
    try {
      settings.save({ ...settings.preferences, extraOptions: next })
    } catch {
      /* The line under the field says why. */
    }
  }
  return (
    <Section title="Extra launch options">
      <div className="flex flex-col gap-2.5 rounded-panel border bg-card px-4 py-3.5">
        <textarea
          aria-label="Extra launch options, one per line"
          aria-describedby={help}
          aria-invalid={problem !== "" || undefined}
          spellCheck={false}
          autoComplete="off"
          value={text}
          placeholder={"+set com_introPlayed 1\n+set developer 0"}
          onChange={(event) => change(event.target.value)}
          onBlur={() => save(text)}
          className={cn(
            "h-24 resize-none rounded-field border border-input bg-field px-3 py-2.5 font-mono text-control leading-normal text-foreground outline-none placeholder:text-tertiary focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-ring/75",
            problem && "border-negative"
          )}
        />
        <div className="flex items-start justify-between gap-3">
          <span id={help} className="t-help">
            {problem ? (
              <span role="alert" className="text-negative">
                {problem} Your last valid options still apply.
              </span>
            ) : (
              "Passed to the game when it starts, one per line. For experts: a wrong option can stop the game from starting."
            )}
          </span>
          <Button
            disabled={text === ""}
            onClick={() => {
              change("")
              save("")
            }}
          >
            Clear
          </Button>
        </div>
      </div>
    </Section>
  )
}
