import { zodResolver } from "@hookform/resolvers/zod"
import { cn } from "cn"
import { BugIcon, CircleCheckIcon, ExternalLinkIcon, EyeIcon, TriangleAlertIcon } from "lucide-react"
import { useEffect, useId, useRef, useState } from "react"
import { Controller, useForm } from "react-hook-form"
import type { Control, FieldPath } from "react-hook-form"
import type * as z from "zod"

import type { Launcher } from "@/app-state"
import { PopUp, Segments } from "@/components/configs-parts"
import { checkLook } from "@/components/controls"
import { GitHubReportSheet, reportFacts } from "@/components/help"
import { Banner, Group, Row } from "@/components/parts"
import { ProblemReportSheet } from "@/components/problem-report"
import { Sheet, SheetButton } from "@/components/sheet"
import { Button } from "@/components/ui/button"
import { Checkbox } from "@/components/ui/checkbox"
import { Field, FieldError, FieldGroup, FieldLabel, FieldLegend, FieldSet } from "@/components/ui/field"
import { Textarea } from "@/components/ui/textarea"
import {
  factNames,
  oftenNames,
  placeNames,
  publicIssue,
  reportSchema,
  wordLimits,
} from "@/core/player-report"
import type { Often, Place, PlayerReport, ReportFactName } from "@/core/player-report"
import { reportWords } from "@/core/problem-report-words"
import { copyText } from "@/lib/copy.ts"
import { formFacts, writtenIssueAddress } from "@/lib/report.ts"
import { ReportSender, similarIssues } from "@/lib/report-send.ts"
import type { Refusal, SimilarIssue } from "@/lib/report-send.ts"
import { openSite } from "@/lib/sites.ts"

/* Report a Problem: a form that becomes a public issue on GitHub without an account. What is typed is cleaned here before
   it is shown as public or sent, and once more by the service that posts it. */

type Typed = z.input<typeof reportSchema>
type Written = "what" | "before" | "expected"

const places = (Object.keys(placeNames) as Array<Place>).map((value) => ({ value, label: placeNames[value] }))
const often = (Object.keys(oftenNames) as Array<Often>).map((value) => ({ value, label: oftenNames[value] }))

const refusals: Readonly<Record<Refusal, { readonly title: string; readonly text: string }>> = {
  offline: {
    title: "cod2unbound.com didn’t answer, so your report may not have arrived.",
    text: "Check your internet connection, then try again. The same report isn’t posted twice.",
  },
  busy: {
    title: "cod2unbound.com couldn’t pass your report on to GitHub.",
    text: "Try again in a few minutes. What you wrote stays here.",
  },
  hour: {
    title: "Three reports came from your connection in the last hour, so this one wasn’t sent.",
    text: "Everyone who shares your connection counts. Send it later, or post it on GitHub with an account there.",
  },
  network: {
    title: "Ten reports came from your connection today, so this one wasn’t sent.",
    text: "Everyone who shares your connection counts. Send it tomorrow, or post it on GitHub with an account there.",
  },
  day: {
    title: "The project has had as many reports as it takes in a day, so this one wasn’t sent.",
    text: "Send it tomorrow, or post it on GitHub with an account there.",
  },
  off: {
    title: "The form was switched off a moment ago, so your report wasn’t sent.",
    text: "You can post it on GitHub with an account there.",
  },
  refused: {
    title: "cod2unbound.com didn’t take this report, so nothing was sent.",
    text: "Reload the page and try again, or post it on GitHub with an account there. A reload empties the form.",
  },
}

/* What was typed stays while the page is open, so that a sheet closed by mistake loses nothing. */
let draft: Typed | null = null

export function ReportForm({
  launcher,
  overDialog,
  onClose,
}: {
  launcher: Launcher
  overDialog: boolean
  onClose: () => void
}) {
  const [facts] = useState(() => formFacts(reportFacts(launcher)))
  const [sender] = useState(() => new ReportSender())
  const [off, setOff] = useState(false)
  const [shown, setShown] = useState<PlayerReport | null>(null)
  const [sending, setSending] = useState(false)
  const [refusal, setRefusal] = useState<{ readonly why: Refusal; readonly report: PlayerReport } | null>(
    null
  )
  const [address, setAddress] = useState("")
  const subject = useRef<HTMLInputElement>(null)
  const id = useId()
  const {
    control,
    handleSubmit,
    getValues,
    formState: { isDirty },
  } = useForm<Typed, unknown, PlayerReport>({
    resolver: zodResolver(reportSchema),
    defaultValues: draft ?? { what: "", before: "", expected: "", place: null, often: null, facts },
  })

  useEffect(() => {
    let here = true
    void sender.open().then((why) => {
      if (here && why === "off") {
        setOff(true)
      }
    })
    return () => {
      here = false
    }
  }, [sender])

  const close = () => {
    draft = address ? null : getValues()
    onClose()
  }
  const send = async (report: PlayerReport) => {
    setSending(true)
    setRefusal(null)
    const answer = await sender.send(report, subject.current?.value)
    setSending(false)
    if (answer.sent) {
      setAddress(answer.address)
    } else {
      // The words about it stand on the form.
      setShown(null)
      setRefusal({ why: answer.why, report })
    }
  }

  const sheet = { open: true, overDialog, onClose: close, closable: !sending, className: "w-150" }
  if (address) {
    return <SentSheet launcher={launcher} address={address} sheet={sheet} />
  }
  if (off && !isDirty && draft === null) {
    return <GitHubReportSheet launcher={launcher} overDialog={overDialog} onClose={onClose} />
  }
  if (shown) {
    return (
      <Sheet
        {...sheet}
        icon={<EyeIcon aria-hidden />}
        title="What becomes public"
        text="This is the whole issue. Everybody can read it, and it can’t be taken back from here."
        footer={
          <>
            <SheetButton className="me-auto" disabled={sending} onClick={() => setShown(null)}>
              Back
            </SheetButton>
            <SheetButton disabled={sending} onClick={close}>
              Cancel
            </SheetButton>
            <SheetButton variant="prominent" disabled={sending} onClick={() => void send(shown)}>
              {sending ? "Sending…" : "Send Report"}
            </SheetButton>
          </>
        }
      >
        <IssuePreview report={shown} />
      </Sheet>
    )
  }
  return (
    <Sheet
      {...sheet}
      icon={<BugIcon aria-hidden />}
      title="Report a problem"
      text="It becomes a public issue on GitHub, where the project works on it. You need no account, and it doesn’t say who you are."
      footer={
        <>
          <SheetButton
            className="me-auto"
            disabled={sending}
            onClick={(event) => void handleSubmit(setShown)(event)}
          >
            See What’s Public
          </SheetButton>
          <SheetButton disabled={sending} onClick={close}>
            Cancel
          </SheetButton>
          {refusal && (
            <SheetButton onClick={() => openSite(writtenIssueAddress(refusal.report).address)}>
              Open GitHub
            </SheetButton>
          )}
          <SheetButton variant="prominent" type="submit" form={id} disabled={sending}>
            {sending
              ? "Sending…"
              : refusal?.why === "offline" || refusal?.why === "busy"
                ? "Try Again"
                : "Send Report"}
          </SheetButton>
        </>
      }
    >
      <form id={id} noValidate className="contents" onSubmit={(event) => void handleSubmit(send)(event)}>
        <FieldGroup className="gap-4">
          <Words control={control} name="what" title="What happened?" rows={3} />
          <Words control={control} name="before" title="What did you do just before?" rows={2} />
          <Words control={control} name="expected" title="What did you expect?" rows={1} />
        </FieldGroup>
        <Group inGlass className="shrink-0">
          <Controller
            control={control}
            name="place"
            render={({ field }) => (
              <Row tight title="Where" className="min-h-11 py-1.5">
                <PopUp
                  label="Where"
                  placeholder="Not sure"
                  value={field.value}
                  options={places}
                  onPick={field.onChange}
                />
              </Row>
            )}
          />
          <Controller
            control={control}
            name="often"
            render={({ field }) => (
              <Row tight title="How often" className="min-h-11 py-1.5">
                <Segments label="How often" value={field.value} options={often} onPick={field.onChange} />
              </Row>
            )}
          />
        </Group>
        <FieldSet className="m-0 gap-2 border-0 px-1.5 py-0">
          <FieldLegend
            variant="label"
            className="t-sec mbe-2 p-0 font-semibold data-[variant=label]:text-control"
          >
            Sent with it. Clear what you want to leave out.
          </FieldLegend>
          <div className="grid grid-cols-2 gap-x-4 gap-y-2">
            {(Object.keys(factNames) as Array<ReportFactName>).map((name) => (
              <Fact key={name} control={control} name={name} text={facts[name]} />
            ))}
          </div>
        </FieldSet>
        {/* Only a program fills this in. */}
        <div aria-hidden className="sr-only">
          <label htmlFor={`${id}subject`}>Subject</label>
          <input ref={subject} id={`${id}subject`} name="subject" tabIndex={-1} autoComplete="off" />
        </div>
      </form>
      <Reported what={() => getValues("what")} />
      {refusal && <Refused {...refusal} />}
      <span className="t-help px-1.5">
        CD keys, passwords and addresses are blanked before anything leaves this page.
      </span>
    </Sheet>
  )
}

/** One of the three texts. How long it may be shows when the end is near. */
function Words({
  control,
  name,
  title,
  rows,
}: {
  control: Control<Typed, unknown, PlayerReport>
  name: Written
  title: string
  rows: number
}) {
  const id = useId()
  const limit = wordLimits[name]
  return (
    <Controller
      control={control}
      name={name}
      render={({ field, fieldState: { error } }) => (
        <Field data-invalid={!!error} className="gap-1.5">
          <div className="flex items-baseline justify-between gap-3 px-1.5">
            <FieldLabel htmlFor={id} className="t-sec font-semibold">
              {title}
            </FieldLabel>
            <span id={`${id}note`} className="t-help tabular-nums">
              {field.value.length > limit * 0.8
                ? `${field.value.length.toLocaleString("en")} of ${limit.toLocaleString("en")} letters`
                : name === "what"
                  ? ""
                  : "Optional"}
            </span>
          </div>
          <Textarea
            {...field}
            id={id}
            rows={rows}
            required={name === "what"}
            aria-invalid={!!error}
            aria-describedby={`${id}note${error ? ` ${id}error` : ""}`}
            className={cn(
              "max-h-48 resize-none rounded-(--radius-field) bg-field px-3 text-control text-foreground leading-copy md:text-control dark:bg-field",
              rows === 1 ? "min-h-9" : rows === 2 ? "min-h-14" : "min-h-19"
            )}
          />
          {error && (
            <FieldError id={`${id}error`} className="flex items-center gap-1.5 ps-1.5 text-xs font-semibold">
              <TriangleAlertIcon aria-hidden className="size-3.75 shrink-0" />
              {error.message}
            </FieldError>
          )}
        </Field>
      )}
    />
  )
}

function Fact({
  control,
  name,
  text,
}: {
  control: Control<Typed, unknown, PlayerReport>
  name: ReportFactName
  text: string
}) {
  const id = useId()
  const path: FieldPath<Typed> = `facts.${name}`
  const shown =
    { app: `CoD2 Unbound ${text.replace(/, in the browser$/, "")}`, window: `Picture ${text}` }[
      name as "app" | "window"
    ] ?? text
  return (
    <Controller
      control={control}
      name={path}
      render={({ field }) => (
        <Field orientation="horizontal" className="min-w-0">
          <Checkbox
            ref={field.ref}
            id={id}
            className={cn(checkLook, "data-checked:text-white")}
            checked={field.value !== null}
            onBlur={field.onBlur}
            onCheckedChange={(on) => field.onChange(on ? text : null)}
          />
          <FieldLabel
            htmlFor={id}
            className="block min-w-0 truncate text-control font-normal has-data-checked:bg-transparent"
          >
            {shown}
          </FieldLabel>
        </Field>
      )}
    />
  )
}

type Asked = "no" | "nothing" | "asking" | "failed" | ReadonlyArray<SimilarIssue>
const counts = ["No open issue has", "One open issue has", "Two open issues have", "Three open issues have"]

/** Has this been reported? GitHub is asked when the button is pressed, never before. */
function Reported({ what }: { what: () => string }) {
  const [asked, setAsked] = useState<Asked>("no")
  const ask = async () => {
    const text = what()
    if (text.trim() === "") {
      return setAsked("nothing")
    }
    setAsked("asking")
    setAsked((await similarIssues(text)) ?? "failed")
  }
  const said =
    typeof asked !== "string"
      ? `${counts[asked.length]} similar words in the title.${asked.length === 0 ? "" : " If one says the same, the project knows it already."}`
      : {
          no: "Asks GitHub for open issues with the same words, only when you press this.",
          nothing: "Write what happened first.",
          asking: "Asking GitHub…",
          failed: "GitHub didn’t answer. You can send your report anyway.",
        }[asked]
  return (
    <Group inGlass className="shrink-0">
      <Row tight title="Has this been reported?" detail={<span role="status">{said}</span>}>
        <Button disabled={asked === "asking"} onClick={() => void ask()}>
          Look on GitHub
        </Button>
      </Row>
      {typeof asked !== "string" &&
        asked.map(({ title, address }) => (
          <a
            key={address}
            href={address}
            target="_blank"
            rel="noopener noreferrer"
            className="flex min-h-10 items-center gap-3 px-4 text-control"
          >
            <span className="min-w-0 flex-1 truncate">{title}</span>
            <ExternalLinkIcon aria-hidden className="size-3.5 shrink-0 text-tertiary" />
          </a>
        ))}
    </Group>
  )
}

function Refused({ why, report }: { why: Refusal; report: PlayerReport }) {
  const { title, text } = refusals[why]
  const [copied, setCopied] = useState("")
  const banner = useRef<HTMLDivElement>(null)
  // With the buttons under it, one of which is the other way.
  useEffect(() => {
    const sheet = banner.current?.closest("[role=dialog]")
    if (sheet) {
      sheet.scrollTop = sheet.scrollHeight
    }
  }, [])
  const written = [report.what, report.before, report.expected].filter(Boolean).join("\n\n")
  return (
    <div ref={banner}>
      <Banner tone="bad" role="alert" icon={<TriangleAlertIcon aria-hidden />}>
        <span className="font-semibold">{title}</span>
        <br />
        <span className="text-muted-foreground">{text}</span>
        {!writtenIssueAddress(report).whole && (
          <span className="mbs-2 flex items-center gap-3 text-muted-foreground">
            Your text is too long to be filled in on GitHub. Copy it first.
            <Button
              size="sm"
              onClick={() => void copyText(written).then((ok) => setCopied(ok ? "Copied" : "Couldn’t Copy"))}
            >
              {copied || "Copy Text"}
            </Button>
          </span>
        )}
      </Banner>
    </div>
  )
}

/** The issue as it will read on GitHub. */
function IssuePreview({ report }: { report: PlayerReport }) {
  const { title, intro, parts } = publicIssue(report)
  return (
    <article
      aria-label="The issue"
      className="flex flex-col gap-3 rounded-well border border-input bg-muted px-4 py-3.5 select-text"
    >
      <h3 className="m-0 text-intro font-panel break-words text-heading">{title}</h3>
      <p className="t-sub m-0">{intro}</p>
      {parts.map((part) => (
        <section key={part.title} className="flex flex-col gap-1.5">
          <h4 className="m-0 text-control font-semibold">{part.title}</h4>
          <pre className="m-0 rounded-field border border-input bg-muted px-3 py-2.5 font-mono text-xs leading-relaxed break-words whitespace-pre-wrap text-muted-foreground">
            {part.text}
          </pre>
        </section>
      ))}
    </article>
  )
}

function SentSheet({
  launcher,
  address,
  sheet,
}: {
  launcher: Launcher
  address: string
  sheet: Omit<React.ComponentProps<typeof Sheet>, "icon" | "title">
}) {
  const [copied, setCopied] = useState("")
  const [saving, setSaving] = useState(false)
  return (
    <>
      <Sheet
        {...sheet}
        icon={<CircleCheckIcon aria-hidden />}
        iconClass="text-positive"
        title="Thank you. Your report is on GitHub"
        text="Keep the link: answers and questions appear there, and this page can’t tell you about them."
        footer={
          <>
            <SheetButton
              className="me-auto"
              onClick={() => void copyText(address).then((ok) => setCopied(ok ? "Copied" : "Couldn’t Copy"))}
            >
              {copied || "Copy Link"}
            </SheetButton>
            <SheetButton onClick={() => openSite(address)}>Open on GitHub</SheetButton>
            <SheetButton variant="prominent" onClick={sheet.onClose}>
              Done
            </SheetButton>
          </>
        }
      >
        <div className="shrink-0 rounded-well border border-input bg-muted px-3.5 py-3 font-mono text-xs leading-relaxed break-words text-address select-text">
          {address}
        </div>
        <Group inGlass className="shrink-0">
          <Row
            tight
            title="Keep the logs too"
            detail="Somebody may ask in the issue for a saved problem report: one file with the logs, names and passwords blanked. This page keeps the log of the last game only, so save it before you play again."
          >
            <Button aria-haspopup="dialog" onClick={() => setSaving(true)}>
              {reportWords.action}
            </Button>
          </Row>
        </Group>
      </Sheet>
      {saving && <ProblemReportSheet launcher={launcher} overDialog onClose={() => setSaving(false)} />}
    </>
  )
}
