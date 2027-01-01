import type { LucideIcon } from "lucide-react"
import { cn } from "cn"
import { BugIcon, ChartNoAxesColumnIcon, FileTextIcon, GlobeIcon, LockIcon } from "lucide-react"
import { useState } from "react"

import type { Launcher } from "@/app-state"
import { Group } from "@/components/parts"
import { Sheet, SheetButton } from "@/components/sheet"
import { Button } from "@/components/ui/button"
import { copyText } from "@/lib/copy.ts"
import { crashPreview, crashQuestion, usagePreview, usageQuestion } from "@/lib/questions.ts"
import type { PreviewRow, QuestionRow, QuestionText } from "@/lib/questions.ts"
import type { Question } from "@/lib/setup.ts"
import { privacyAddress } from "@/lib/sites.ts"

/* The two questions, crash reports and usage data: their rows, the sheet that asks once, and what exactly is sent. */

const icons = { doc: FileTextIcon, lock: LockIcon, globe: GlobeIcon } satisfies Record<
  QuestionRow["symbol"],
  LucideIcon
>
export const questionWords = { crash: crashQuestion, usage: usageQuestion } satisfies Record<
  Question,
  QuestionText
>

export function QuestionRows({ question }: { question: Question }) {
  return (
    <Group inGlass className="shrink-0">
      {questionWords[question].rows.map(({ symbol, title, detail }) => {
        const Icon = icons[symbol]
        return (
          <div key={title} className="flex items-start gap-3.5 px-4 py-3">
            <span className="flex size-7.5 shrink-0 items-center justify-center rounded-tile bg-selection text-brand">
              <Icon aria-hidden className="size-4.25" />
            </span>
            <div className="flex min-w-0 flex-1 flex-col gap-0.75">
              <span className="text-sm font-semibold">{title}</span>
              <span className="t-help">{detail}</span>
            </div>
          </div>
        )
      })}
    </Group>
  )
}

/** See What's Sent…, with the sheet it opens. */
export function SeeWhatsSent({
  launcher,
  question,
  className,
}: {
  launcher: Launcher
  question: Question
  className?: string
}) {
  const [open, setOpen] = useState(false)
  return (
    <>
      <Button variant="quiet" aria-haspopup="dialog" className={className} onClick={() => setOpen(true)}>
        See What’s Sent…
      </Button>
      {open && <SentSheet launcher={launcher} question={question} onClose={() => setOpen(false)} />}
    </>
  )
}

/** Titled rows as the preview and the problem report list them. A `long` list scrolls by itself. */
export function TitledRows({
  rows,
  narrow = false,
  long = false,
}: {
  rows: ReadonlyArray<PreviewRow>
  narrow?: boolean
  long?: boolean
}) {
  return (
    <Group
      inGlass
      className={cn("shrink-0", long && "max-h-52 overflow-y-auto")}
      {...(long && { tabIndex: 0, role: "group", "aria-label": "What is sent" })}
    >
      {rows.map(({ title, detail }) => (
        <div key={title} className="flex items-start gap-3.5 px-4 py-2.5">
          <span className={cn("shrink-0 text-control font-semibold", narrow ? "w-30" : "w-37.5")}>
            {title}
          </span>
          <span className="t-help flex-1">{detail}</span>
        </div>
      ))}
    </Group>
  )
}

function SentSheet({
  launcher,
  question,
  onClose,
}: {
  launcher: Launcher
  question: Question
  onClose: () => void
}) {
  const [example] = useState(() => launcher.usage.example())
  const [copied, setCopied] = useState("")
  const rows = question === "usage" ? usagePreview : crashPreview(launcher.facts())
  const copy = async () => {
    const text = rows.map(({ title, detail }) => `${title}: ${detail}`).join("\n")
    setCopied(
      (await copyText(question === "usage" ? `${text}\n\n${example}` : text)) ? "Copied" : "Couldn’t Copy"
    )
  }
  return (
    <Sheet
      open
      overDialog
      onClose={onClose}
      className="w-150"
      icon={<FileTextIcon aria-hidden />}
      title={question === "usage" ? "What is sent" : "What a crash report holds"}
      text={
        question === "usage"
          ? "What this page records, and one real example as it would leave this browser."
          : "What a crash report carries, with this browser’s own values."
      }
      footer={
        <>
          <SheetButton className="me-auto" onClick={() => void copy()}>
            {copied || "Copy"}
          </SheetButton>
          <SheetButton variant="prominent" onClick={onClose}>
            Done
          </SheetButton>
        </>
      }
    >
      <TitledRows rows={rows} long={question === "usage"} />
      {question === "usage" && (
        <>
          <div className="flex flex-col gap-1.5">
            <span className="t-label">Example: you joined a server from the list</span>
            <pre
              tabIndex={0}
              aria-label="The exact text of one event"
              className="m-0 max-h-56 overflow-auto rounded-well border border-input bg-muted px-3.5 py-3 font-mono text-xs leading-relaxed text-muted-foreground"
            >
              {example}
            </pre>
          </div>
          <span className="t-help ps-1.5">
            The visitor number is made at random in this browser. It links your sessions together, not to you,
            and is forgotten when you turn usage data off. The server’s name and address are not in it.
          </span>
        </>
      )}
      <a
        href={privacyAddress}
        target="_blank"
        rel="noopener noreferrer"
        className="self-start ps-1.5 text-xs"
      >
        Read the full privacy notice
      </a>
    </Sheet>
  )
}

/** Asked once over Home, of a player whose setup was over before there was a question. Closing it answers nothing. */
export function QuestionSheet({
  launcher,
  question,
  onClose,
}: {
  launcher: Launcher
  question: Question
  onClose: () => void
}) {
  const words = questionWords[question]
  const [problem, setProblem] = useState("")
  const answer = (yes: boolean) => {
    if (launcher.answer(question, yes, "sheet") || !yes) {
      onClose()
    } else {
      setProblem(
        "This browser couldn’t save your answer, so nothing is sent. Allow site storage and try again."
      )
    }
  }
  return (
    <Sheet
      open
      onClose={onClose}
      icon={question === "crash" ? <BugIcon aria-hidden /> : <ChartNoAxesColumnIcon aria-hidden />}
      title={words.title}
      text={words.text}
      footer={
        <>
          <SeeWhatsSent launcher={launcher} question={question} className="me-auto" />
          <SheetButton onClick={() => answer(false)}>{words.no}</SheetButton>
          <SheetButton variant="prominent" onClick={() => answer(true)}>
            {words.yes}
          </SheetButton>
        </>
      }
    >
      <QuestionRows question={question} />
      <span className="t-help ps-1.5">{words.later}</span>
      {problem && (
        <span role="alert" className="t-help ps-1.5 text-negative">
          {problem}
        </span>
      )}
    </Sheet>
  )
}
