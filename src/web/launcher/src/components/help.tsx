import { BugIcon, InfoIcon, KeyboardIcon } from "lucide-react"
import { useEffect, useState } from "react"
import type { ComponentType } from "react"

import type { Launcher } from "@/app-state"
import { Banner, Group, Mark, Row } from "@/components/parts"
import { KeyCap, Sheet, SheetButton } from "@/components/sheet"
import { reportWords } from "@/core/problem-report-words"
import { copyText } from "@/lib/copy.ts"
import { loadPart } from "@/lib/load-part.ts"
import type { NewsItem } from "@/lib/news.ts"
import { hasPage, pageLabels } from "@/lib/pages.ts"
import {
  browserName,
  displaySize,
  graphicsName,
  issueAddress,
  reportLines,
  systemName,
} from "@/lib/report.ts"
import type { ReportFacts } from "@/lib/report.ts"
import { isMac, shortcutRows } from "@/lib/shortcuts.ts"
import { newsPageAddress, openSite } from "@/lib/sites.ts"
import { tips } from "@/lib/tips.ts"
import { useStore } from "@/lib/use-store"

/* The sheets behind Help and What's New. */

export function ShortcutsSheet({ onClose }: { onClose: () => void }) {
  return (
    <Sheet
      open
      onClose={onClose}
      className="w-150"
      icon={<KeyboardIcon aria-hidden />}
      title="Keyboard shortcuts"
      text="They work while this page is in front and you aren’t typing in a field."
      footer={
        <SheetButton variant="prominent" onClick={onClose}>
          Done
        </SheetButton>
      }
    >
      <dl className="m-0 grid grid-cols-2 gap-x-5.5 gap-y-1 max-sm:grid-cols-1">
        {shortcutRows(isMac(navigator.platform)).map(({ title, keys }) => (
          <div
            key={title}
            className="flex h-7.5 items-center justify-between gap-3 border-be border-separator text-control"
          >
            <dt>{title}</dt>
            <dd className="m-0 flex gap-0.75">
              {keys.map((key) => (
                <KeyCap key={key}>{key}</KeyCap>
              ))}
            </dd>
          </div>
        ))}
      </dl>
      <Banner icon={<InfoIcon aria-hidden />}>
        Your browser keeps some keys for itself, such as those for a new tab, closing a tab and going to an
        address. Those do here what they do on every page.
      </Banner>
    </Sheet>
  )
}

/** What a news item leads to, or null when it only tells. A page that this build doesn't have is no destination. */
export function newsAction(
  launcher: Launcher,
  { link, open }: NewsItem
): { label: string; run: () => void } | null {
  if (open === "updates") {
    return {
      label: "Open Updates",
      run: () => {
        launcher.page.set({ sheet: null })
        launcher.openSettings("updates")
      },
    }
  }
  if (open !== null && hasPage(open)) {
    return {
      label: `Open ${pageLabels[open]}`,
      run: () => {
        launcher.page.set({ sheet: null })
        location.hash = open
      },
    }
  }
  return link === null ? null : { label: "Read More", run: () => openSite(link) }
}

export function NewsSheet({ launcher, onClose }: { launcher: Launcher; onClose: () => void }) {
  const { items, checked, state } = useStore(launcher.news)
  const time = checked?.toLocaleTimeString("en-GB", { hour: "2-digit", minute: "2-digit" })
  return (
    <Sheet
      open
      onClose={onClose}
      icon={<Mark size={44} />}
      iconClass="bg-transparent"
      title="What’s New"
      text={
        time
          ? `Checked today at ${time}.`
          : state === "failed"
            ? "The news couldn’t be loaded."
            : "Loading the news…"
      }
      footer={
        <>
          <a className="me-auto text-xs" href={newsPageAddress} target="_blank" rel="noopener noreferrer">
            Everything on cod2unbound.com
          </a>
          <SheetButton variant="prominent" onClick={onClose}>
            Done
          </SheetButton>
        </>
      }
    >
      <Group inGlass className="max-h-95 overflow-y-auto">
        {items.map((item) => {
          const action = newsAction(launcher, item)
          return (
            <div key={item.title} className="flex items-center gap-3 px-4 py-3">
              <div className="flex min-w-0 flex-1 flex-col gap-1">
                <span className="font-mono text-xs text-address">{item.stamp}</span>
                <span className="text-sm font-semibold">{item.title}</span>
                <span className="text-control leading-help text-body">{item.summary}</span>
              </div>
              {action && (
                <SheetButton size="sm" aria-label={`${action.label}: ${item.title}`} onClick={action.run}>
                  {action.label}
                </SheetButton>
              )}
            </div>
          )
        })}
      </Group>
      {tips.page !== null && (
        <p className="t-help m-0 px-1.5">
          {tips.before}
          <a href={tips.page} target="_blank" rel="noopener noreferrer">
            {tips.link}
          </a>
          {tips.after}
        </p>
      )}
    </Sheet>
  )
}

export function reportFacts({ paired, edition, settings }: Launcher): ReportFacts {
  const display = displaySize(window)
  return {
    version: document.body.dataset.version ?? "",
    editions: paired
      ? ["CoD2x 1.4.6.8", "Original 1.3"]
      : [edition === "CoD2x" ? "CoD2x 1.4.6.8" : "Original 1.3"],
    browser: browserName(navigator),
    system: systemName(navigator),
    graphics: graphicsName(settings.preferences.renderer),
    window: `${innerWidth} × ${innerHeight}`,
    display: display ? `${display.width} × ${display.height}` : "not told by this browser",
  }
}

interface ReportProps {
  readonly launcher: Launcher
  readonly overDialog: boolean
  readonly onClose: () => void
}

/** Report a Problem: the form, which is a part of its own and loads when it is opened. */
export function ReportSheet(props: ReportProps) {
  const [part, setPart] = useState<{ readonly Form: ComponentType<ReportProps> | null } | null>(null)
  useEffect(() => {
    let here = true
    void loadPart(() => import("@/components/report-form"))
      .then(
        ({ ReportForm }) => ReportForm,
        () => null
      )
      .then((Form) => {
        if (here) {
          setPart({ Form })
        }
      })
    return () => {
      here = false
    }
  }, [])
  if (!part) {
    return null
  }
  return part.Form ? <part.Form {...props} /> : <GitHubReportSheet {...props} />
}

/** The way over GitHub's own form, for when the project's form can't be used. */
export function GitHubReportSheet({ launcher, overDialog, onClose }: ReportProps) {
  const [facts] = useState(() => reportFacts(launcher))
  const [copied, setCopied] = useState("")
  const lines = reportLines(facts)
  return (
    <Sheet
      open
      overDialog={overDialog}
      onClose={onClose}
      className="w-150"
      icon={<BugIcon aria-hidden />}
      title="Report a problem"
      text="The form that needs no account can’t be used at the moment. This opens a new issue on GitHub in a new tab instead, filled in with the details below. You need a GitHub account to post it."
      footer={
        <>
          <SheetButton
            className="me-auto"
            onClick={() =>
              void copyText(lines.join("\n")).then((ok) => setCopied(ok ? "Copied" : "Couldn’t Copy"))
            }
          >
            {copied || "Copy Details"}
          </SheetButton>
          <SheetButton onClick={onClose}>Cancel</SheetButton>
          <SheetButton
            variant="prominent"
            onClick={() => {
              openSite(issueAddress(facts))
              onClose()
            }}
          >
            Open GitHub
          </SheetButton>
        </>
      }
    >
      <div className="flex shrink-0 flex-col rounded-well border border-input bg-muted px-3.5 py-3 font-mono text-xs leading-relaxed text-muted-foreground">
        {lines.map((line) => (
          <span key={line}>{line}</span>
        ))}
      </div>
      <Group inGlass className="shrink-0">
        <Row
          tight
          title="Add the logs"
          detail="Save a problem report first: one file with the logs, names and passwords blanked. Drop it into the issue yourself."
        >
          <SheetButton
            size="default"
            aria-haspopup="dialog"
            onClick={() => launcher.page.set({ sheet: "saveReport" })}
          >
            {reportWords.action}
          </SheetButton>
        </Row>
      </Group>
      <span className="t-help ps-1.5">Never includes your CD key or your name.</span>
    </Sheet>
  )
}
