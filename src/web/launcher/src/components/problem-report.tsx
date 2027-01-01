import { BugIcon, CircleCheckIcon, FileTextIcon, TriangleAlertIcon } from "lucide-react"
import { useEffect, useRef, useState } from "react"

import type { Launcher } from "@/app-state"
import { TitledRows } from "@/components/questions"
import { reportFacts } from "@/components/help"
import { Sheet, SheetButton } from "@/components/sheet"
import { Progress } from "@/components/ui/progress"
import {
  reportFileName,
  reportRows,
  reportStamp,
  reportSteps,
  reportWords,
} from "@/core/problem-report-words"
import { withoutColors } from "@/core/text"
import { copyText } from "@/lib/copy.ts"
import { lastLog, logEnd } from "@/lib/game-logs.ts"
import { loadPart } from "@/lib/load-part.ts"
import { saveToComputer } from "@/lib/save-files.ts"

/* Save Problem Report… and the last game's log. Both stay on this computer: nothing here is sent. */

type Stage =
  | { readonly at: "asking" }
  | { readonly at: "saving"; readonly step: number }
  | { readonly at: "saved"; readonly file: Blob; readonly name: string }
  | { readonly at: "failed"; readonly why: string }

const size = (bytes: number): string =>
  bytes >= 1e6 ? `${(bytes / 1e6).toFixed(1)} MB` : `${Math.max(1, Math.round(bytes / 1e3))} KB`

export function ProblemReportSheet({
  launcher,
  onClose,
  overDialog,
}: {
  launcher: Launcher
  onClose: () => void
  overDialog: boolean
}) {
  const [stage, setStage] = useState<Stage>({ at: "asking" })
  const [facts] = useState(() => reportFacts(launcher))
  const work = useRef<AbortController | null>(null)
  useEffect(() => () => work.current?.abort(), [])
  const rows = reportRows(`CoD2 Unbound ${facts.version}`, `${facts.browser} on ${facts.system}`)
  const save = async () => {
    const { signal } = (work.current = new AbortController())
    setStage({ at: "saving", step: 0 })
    try {
      const { graphicsWords, makeReport } = await loadPart(() => import("@/lib/report-files.ts"))
      const now = new Date()
      const keyStored = launcher.playerKey.state.lastFour !== ""
      const { data } = await makeReport(
        { facts, graphics: graphicsWords(document), settings: launcher.settings, keyStored },
        { now, signal, progress: (step) => setStage({ at: "saving", step }) }
      )
      if (signal.aborted) {
        return
      }
      const [file, name] = [
        new Blob([new Uint8Array(data)], { type: "application/zip" }),
        reportFileName(reportStamp(now)),
      ]
      saveToComputer(file, name)
      setStage({ at: "saved", file, name })
    } catch (error) {
      if (signal.aborted) {
        return
      }
      const damaged = error instanceof Error && error.message === reportWords.failedTitle
      setStage({
        at: "failed",
        why: damaged
          ? "The file didn’t read back correctly, so it was thrown away. Try again."
          : "Something in this browser’s storage couldn’t be read. Close the game in other tabs, then try again.",
      })
    }
  }
  const cancel = () => {
    work.current?.abort()
    onClose()
  }
  const sheet = { open: true, overDialog, onClose: cancel, className: "w-150" }
  if (stage.at === "saving") {
    return (
      <Sheet
        {...sheet}
        icon={<BugIcon aria-hidden />}
        title={reportWords.savingTitle}
        text={reportWords.savingMessage}
        footer={<SheetButton onClick={cancel}>Cancel</SheetButton>}
      >
        <div className="flex flex-col gap-2 px-1">
          <Progress
            value={(100 * (stage.step + 1)) / reportSteps.length}
            aria-label="Saving the problem report"
          />
          <span aria-live="polite" className="t-help tabular-nums">
            {reportSteps[stage.step]}
          </span>
        </div>
      </Sheet>
    )
  }
  if (stage.at === "saved") {
    return (
      <Sheet
        {...sheet}
        icon={<CircleCheckIcon aria-hidden />}
        iconClass="text-positive"
        title={reportWords.savedTitle}
        text={`It’s with your browser’s downloads, ${size(stage.file.size)}. Give it to whoever is helping you, for example as an attachment to a message.`}
        footer={
          <>
            <SheetButton className="me-auto" onClick={() => saveToComputer(stage.file, stage.name)}>
              Download Again
            </SheetButton>
            <SheetButton variant="prominent" onClick={onClose}>
              {reportWords.done}
            </SheetButton>
          </>
        }
      >
        <div className="shrink-0 rounded-well border border-input bg-muted px-3.5 py-3 font-mono text-xs leading-relaxed break-words text-address select-text">
          {stage.name}
        </div>
      </Sheet>
    )
  }
  if (stage.at === "failed") {
    return (
      <Sheet
        {...sheet}
        icon={<TriangleAlertIcon aria-hidden />}
        iconClass="text-negative"
        title={reportWords.failedTitle}
        text={stage.why}
        footer={
          <>
            <SheetButton onClick={onClose}>Cancel</SheetButton>
            <SheetButton variant="prominent" onClick={() => void save()}>
              Try Again
            </SheetButton>
          </>
        }
      />
    )
  }
  return (
    <Sheet
      {...sheet}
      icon={<BugIcon aria-hidden />}
      title={reportWords.title}
      text={reportWords.message}
      footer={
        <>
          <SheetButton onClick={onClose}>Cancel</SheetButton>
          <SheetButton variant="prominent" onClick={() => void save()}>
            {reportWords.save}
          </SheetButton>
        </>
      }
    >
      <div className="flex flex-col gap-1.5">
        <span className="t-label">{reportWords.inTitle}</span>
        <TitledRows narrow rows={rows.goesIn} />
      </div>
      <div className="flex flex-col gap-1.5">
        <span className="t-label">{reportWords.outTitle}</span>
        <TitledRows narrow rows={rows.staysOut} />
      </div>
      <span className="t-help px-1.5">{reportWords.staysIn}</span>
    </Sheet>
  )
}

export function LogSheet({
  onClose,
  onReport,
  overDialog,
}: {
  onClose: () => void
  onReport: () => void
  overDialog: boolean
}) {
  const [log, setLog] = useState<{ readonly file: File | null; readonly text: string } | null>(null)
  const [copied, setCopied] = useState("")
  const end = useRef<HTMLPreElement>(null)
  useEffect(() => {
    let here = true
    void lastLog().then(async (file) => {
      const text = file ? withoutColors(await logEnd(file)) : ""
      if (here) {
        setLog({ file, text })
      }
    })
    return () => {
      here = false
    }
  }, [])
  useEffect(() => {
    if (end.current) {
      end.current.scrollTop = end.current.scrollHeight
    }
  }, [log])
  const file = log?.file
  return (
    <Sheet
      open
      overDialog={overDialog}
      onClose={onClose}
      className="w-160"
      icon={<FileTextIcon aria-hidden />}
      title="The last game’s log"
      text={
        log && !file
          ? "There’s no game log yet. Launch the game once, then look again."
          : "What the game wrote down, newest at the end. Kept in this browser. Nothing is sent."
      }
      footer={
        <>
          <SheetButton className="me-auto" onClick={onReport}>
            {reportWords.action}
          </SheetButton>
          {file && (
            <>
              <SheetButton
                onClick={() =>
                  void copyText(log.text).then((ok) => setCopied(ok ? "Copied" : "Couldn’t Copy"))
                }
              >
                {copied || "Copy"}
              </SheetButton>
              <SheetButton onClick={() => saveToComputer(file, "CoD2 Unbound game log.txt")}>
                Download Log
              </SheetButton>
            </>
          )}
          <SheetButton variant="prominent" onClick={onClose}>
            Done
          </SheetButton>
        </>
      }
    >
      {file && (
        <pre
          ref={end}
          tabIndex={0}
          aria-label="The last game’s log"
          className="m-0 max-h-80 overflow-auto rounded-well border border-input bg-muted px-3.5 py-3 font-mono text-xs leading-relaxed select-text"
        >
          {log.text}
        </pre>
      )}
    </Sheet>
  )
}
