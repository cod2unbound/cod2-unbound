import { BugIcon, TriangleAlertIcon, XIcon } from "lucide-react"
import { useState } from "react"

import type { Launcher } from "@/app-state"
import { Group } from "@/components/parts"
import { Sheet, SheetButton } from "@/components/sheet"
import { Button } from "@/components/ui/button"
import { lastLog } from "@/lib/game-logs.ts"
import { saveToComputer } from "@/lib/save-files.ts"
import { useStore } from "@/lib/use-store"

/* A crash report that the browser didn't let out, or that found no connection: what Home says then, and how to allow
   reports. The page can't change that by itself, and the game works the same without it. */

/** Save the Log, which says so when the last game left none. */
function useSaveLog() {
  const [label, setLabel] = useState("Save the Log")
  const save = async () => {
    const file = await lastLog()
    if (file) {
      saveToComputer(file, "CoD2 Unbound game log.txt")
    } else {
      setLabel("No Log Was Kept")
    }
  }
  return { label, save: () => void save() }
}

export function BlockedNotice({
  status,
  blocked,
  running,
  onAllow,
  onLaunch,
  onDismiss,
}: {
  status: string
  /** Something in this browser stopped it, so there is something to allow. */
  blocked: boolean
  running: boolean
  onAllow: () => void
  onLaunch: () => void
  onDismiss: () => void
}) {
  const log = useSaveLog()
  return (
    <div
      role="status"
      className="fixed inset-x-6 inset-be-6 z-30 mx-auto flex max-w-160 items-start gap-3 rounded-sidebar glass py-3.5 ps-4.5 pe-3.5 text-control"
    >
      <TriangleAlertIcon aria-hidden className="mbs-0.5 size-4 shrink-0 text-brand" />
      <div className="flex min-w-0 flex-1 flex-col gap-2.5">
        <div className="flex flex-col gap-0.75">
          <span className="font-semibold">
            The game closed unexpectedly. Your settings and loadouts are safe.
          </span>
          <span className="text-muted-foreground">{status}</span>
        </div>
        <div className="flex flex-wrap gap-2">
          {blocked && (
            <Button aria-haspopup="dialog" onClick={onAllow}>
              Allow Reports…
            </Button>
          )}
          <Button onClick={log.save}>{log.label}</Button>
          <Button disabled={running} onClick={onLaunch}>
            Launch Again
          </Button>
        </div>
      </div>
      <Button variant="icon" size="icon-sm" aria-label="Dismiss" onClick={onDismiss}>
        <XIcon aria-hidden />
      </Button>
    </div>
  )
}

const optional = "Only if you want to. The game works the same without it."
const words = {
  brave: {
    title: "Let Brave send crash reports",
    text: `${optional} Brave’s Shields block the service that takes this page’s crash reports, even after you said yes.`,
    steps: [
      { title: "Select the lion at the right of the address bar", detail: "It opens Shields for this site." },
      { title: "Turn Shields off", detail: "Only for this site. The page then reloads by itself." },
    ],
  },
  browser: {
    title: "Let this browser send crash reports",
    text: `${optional} This site answers, but the service that takes its crash reports doesn’t. A content blocker or a strict privacy setting is the usual reason.`,
    steps: [
      {
        title: "Open your blocker, often a button beside the address bar",
        detail: "Or your browser’s own privacy settings for this site.",
      },
      { title: "Allow this site, then reload the page", detail: "Nothing changes for other sites." },
    ],
  },
} as const

export function AllowReportsSheet({
  crashes,
  onClose,
}: {
  crashes: Launcher["crashes"]
  onClose: () => void
}) {
  const { stopper } = useStore(crashes)
  const { title, text, steps } = words[stopper === "brave" ? "brave" : "browser"]
  const log = useSaveLog()
  return (
    <Sheet
      open
      onClose={onClose}
      className="w-140"
      icon={<BugIcon aria-hidden />}
      title={title}
      text={text}
      footer={
        <>
          <SheetButton className="me-auto" onClick={log.save}>
            {log.label}
          </SheetButton>
          <SheetButton variant="prominent" onClick={onClose}>
            Done
          </SheetButton>
        </>
      }
    >
      <Group inGlass className="shrink-0" role="list">
        {steps.map((step, index) => (
          <div key={step.title} role="listitem" className="flex items-start gap-3.5 px-4 py-2.5">
            <span aria-hidden className="w-4.5 shrink-0 text-control font-semibold text-brand">
              {index + 1}
            </span>
            <div className="flex min-w-0 flex-1 flex-col gap-0.5">
              <span className="text-control font-semibold">{step.title}</span>
              <span className="t-help">{step.detail}</span>
            </div>
          </div>
        ))}
      </Group>
      <span className="px-1.5 t-help">
        After that, the report of the next crash can go through. This one isn’t sent again. To hand it over
        yourself, save the log and add it when you report a problem.
      </span>
    </Sheet>
  )
}
