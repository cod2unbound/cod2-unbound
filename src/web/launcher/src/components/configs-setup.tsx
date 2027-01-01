import { cn } from "cn"
import {
  ArrowLeftRightIcon,
  BanIcon,
  ChevronLeftIcon,
  KeyboardIcon,
  LoaderCircleIcon,
  LockIcon,
  ShieldCheckIcon,
  SlidersHorizontalIcon,
  TriangleAlertIcon,
} from "lucide-react"
import type { LucideIcon } from "lucide-react"
import { useEffect } from "react"
import type * as React from "react"

import { discoverBody } from "@/components/configs-parts"
import { Badge, SaveButton, setupLink } from "@/components/configs-setups"
import type { SetupsProps } from "@/components/configs-setups"
import { Banner, Empty, HeroScene, Status } from "@/components/parts"
import { Button, buttonVariants } from "@/components/ui/button"
import type { ConfigDirectoryEntry } from "@/core/directory-index"
import { setupsHash } from "@/lib/configs-route"
import { provenanceWords, removalAddress, setupFacts } from "@/lib/configs-setups"
import type { SetupDetail } from "@/lib/configs-setups"
import { useStore } from "@/lib/use-store"

/* One player's setup: who, the story, what it holds and what it would change in the loadout in use. Looking at it
   writes nothing. */

const outside = { target: "_blank", rel: "noopener noreferrer" } as const

export function SetupPage({
  id,
  setups,
  configs,
  importer,
  light,
  onCompare,
}: SetupsProps & {
  id: string
  /** Shows their values beside the player's own, or null when there is no loadout to compare. */
  onCompare: (() => void) | null
}) {
  const { snapshot, phase, detail, problem } = useStore(setups)
  const { running, loadouts, status } = useStore(configs)
  const { dialect } = configs
  const inUse = loadouts.find(({ isActive }) => isActive) ?? null
  const entry = setups.entry(id)
  useEffect(() => void setups.open(), [setups])
  // The comparison is with the loadout in use, so it waits for the loadouts and follows a change of them.
  useEffect(() => {
    if (phase === "ready" && status !== "loading") {
      void setups.look(id)
    }
  }, [setups, id, phase, status, dialect, inUse?.id])

  const shown = detail?.id === id ? detail : null
  return (
    <section
      aria-label={entry ? `${entry.player}’s setup` : "Player setup"}
      className={cn(discoverBody, "gap-4")}
    >
      <a href={setupsHash()} className={setupLink}>
        <ChevronLeftIcon aria-hidden className="size-3.5" strokeWidth={2} />
        Player Setups
      </a>
      {!entry && <h1 className="sr-only">Player setup</h1>}
      {entry ? (
        <>
          <section
            aria-label={entry.player}
            className="relative h-60 shrink-0 overflow-hidden rounded-art border border-art-edge short-window:h-47.5"
          >
            <HeroScene tone={light ? "day" : "dusk"} className="absolute inset-0" />
            <div aria-hidden className="art-shade absolute inset-0" />
            <div className="absolute inset-x-7 inset-be-6 flex items-end gap-x-4.5 gap-y-3 @max-xl/page:flex-wrap">
              <Badge name={entry.player} large />
              <div className="flex min-w-0 flex-1 @max-xl/page:basis-1/2 flex-col gap-2">
                <span className="eyebrow truncate text-art-gold">
                  <bdi>{[entry.team, entry.era].filter(Boolean).join(" · ")}</bdi>
                </span>
                <h1 className="stencil m-0 truncate text-setup text-art-heading">
                  <bdi>{entry.player}</bdi>
                </h1>
                <p className="m-0 truncate text-interface text-art-text italic">
                  <bdi>{entry.feel}</bdi>
                </p>
              </div>
              <div className="flex shrink-0 gap-2">
                <Button
                  variant="prominent"
                  size="md"
                  disabled={running}
                  onClick={() => setups.try(id, importer)}
                >
                  Try This Setup
                </Button>
                <SaveButton setups={setups} id={id} />
              </div>
            </div>
          </section>
          <div className="grid shrink-0 grid-cols-2 gap-4 max-xl:grid-cols-1">
            <div className="flex min-w-0 flex-col gap-4">
              <Story entry={entry} />
              <Contents entry={entry} detail={shown} into={inUse?.displayName ?? null} />
            </div>
            <Changes
              detail={shown}
              onRetry={() => void setups.look(id)}
              onCompare={onCompare}
              onImport={running ? null : () => setups.try(id, importer)}
            />
          </div>
          <Provenance entry={entry} />
        </>
      ) : phase === "loading" || phase === "idle" ? (
        <p role="status" className="t-sub m-0 flex items-center gap-2.5">
          <LoaderCircleIcon aria-hidden className="size-3.75 animate-spin text-brand" />
          Getting the catalogue…
        </p>
      ) : (
        <Empty
          title={snapshot ? "Not in the catalogue" : (problem?.title ?? "The catalogue couldn’t be reached")}
        >
          <p className="t-sub m-0 max-w-110">
            {snapshot ? "This setup isn’t in the signed catalogue any more." : problem?.text}
          </p>
          {snapshot ? (
            <a className={buttonVariants()} href={setupsHash()}>
              Browse Player Setups
            </a>
          ) : (
            <Button variant="prominent" onClick={() => void setups.reload()}>
              Try Again
            </Button>
          )}
        </Empty>
      )}
    </section>
  )
}

function Panel({
  title,
  detail,
  children,
  className,
  actions,
}: {
  title: string
  detail?: string | null
  children: React.ReactNode
  className?: string
  actions?: React.ReactNode
}) {
  return (
    <section
      aria-label={title}
      className={cn("flex min-w-0 flex-col gap-3 rounded-panel border border-border bg-card p-5", className)}
    >
      <div className="flex items-start gap-2">
        <div className="flex min-w-0 flex-1 flex-col gap-0.75">
          <h2 className="t-panel m-0 leading-panel">{title}</h2>
          {detail && <span className="t-help truncate">{detail}</span>}
        </div>
        {actions}
      </div>
      {children}
    </section>
  )
}

function Story({ entry }: { entry: ConfigDirectoryEntry }) {
  return (
    <Panel title="Story">
      <p className="m-0 text-interface leading-relaxed text-foreground select-text wrap-anywhere">
        <bdi>{entry.story}</bdi>
      </p>
      {entry.styleTags.length > 0 && (
        <ul aria-label="Style" className="m-0 flex list-none flex-wrap gap-2 p-0">
          {entry.styleTags.map((tag) => (
            <li
              key={tag}
              className="inline-flex h-6.5 items-center rounded-capsule border border-button-stroke bg-button px-3 text-xs font-medium text-chip-text"
            >
              <bdi>{tag}</bdi>
            </li>
          ))}
        </ul>
      )}
      <dl className="m-0 flex flex-wrap gap-x-8 gap-y-2.5 pbs-1">
        {setupFacts(entry).map(({ label, value }) => (
          <div key={label} className="flex min-w-0 flex-col gap-0.75">
            <dt className="t-help">{label}</dt>
            <dd className="m-0 text-control font-semibold wrap-anywhere">
              <bdi>{value}</bdi>
            </dd>
          </div>
        ))}
      </dl>
    </Panel>
  )
}

function Contents({
  entry,
  detail,
  into,
}: {
  entry: ConfigDirectoryEntry
  detail: SetupDetail | null
  into: string | null
}) {
  const summary = detail?.summary
  const line = (icon: LucideIcon, count: number, one: string, many: string) => ({
    icon,
    text: `${count} ${count === 1 ? one : many}`,
  })
  const lines = summary && [
    line(SlidersHorizontalIcon, summary.settings, "setting", "settings"),
    line(KeyboardIcon, summary.keys, "key binding", "key bindings"),
    line(TriangleAlertIcon, summary.needsOk, "line needs your OK", "lines need your OK"),
    line(BanIcon, summary.never, "line is never imported", "lines are never imported"),
  ]
  return (
    <Panel title="In this setup" className="flex-1">
      {lines ? (
        <ul className="m-0 grid list-none grid-cols-2 gap-2 p-0 text-control tabular-nums">
          {lines.map(({ icon: Icon, text }) => (
            <li key={text} className="flex items-center gap-2">
              <Icon aria-hidden className="size-3.75 shrink-0 text-chip-icon" />
              {text}
            </li>
          ))}
        </ul>
      ) : (
        <p className="t-help m-0">Counts appear once the setup is checked.</p>
      )}
      {entry.platform === "windows" && (
        <p className="t-help m-0">Made on Windows. Display and driver choices stay with this browser.</p>
      )}
      <p className="t-help m-0">
        Trying it makes a new loadout.{into !== null && ` ${into} stays exactly as it is.`}
      </p>
    </Panel>
  )
}

function Changes({
  detail,
  onRetry,
  onCompare,
  onImport,
}: {
  detail: SetupDetail | null
  onRetry: () => void
  onCompare: (() => void) | null
  onImport: (() => void) | null
}) {
  const summary = detail?.summary ?? null
  return (
    <Panel
      title="What changes for you"
      detail={summary?.comparedWith ? `Compared with ${summary.comparedWith}` : null}
      actions={
        <>
          <Button size="md" disabled={!summary?.comparedWith || !onCompare} onClick={() => onCompare?.()}>
            Compare
          </Button>
          <Button size="md" disabled={!onImport} onClick={() => onImport?.()}>
            Import…
          </Button>
        </>
      }
    >
      {detail?.phase === "failed" && (
        <>
          <Banner role="alert" tone="bad" icon={<TriangleAlertIcon aria-hidden />}>
            <b className="font-semibold">This setup couldn’t be checked.</b> {detail.problem}
          </Banner>
          <Button size="md" className="self-start" onClick={onRetry}>
            Try Again
          </Button>
        </>
      )}
      {(!detail || detail.phase === "loading") && (
        <p role="status" className="t-sub m-0 flex items-center gap-2.5 py-3">
          <LoaderCircleIcon aria-hidden className="size-3.75 animate-spin" />
          Checking what this setup changes…
        </p>
      )}
      {summary?.changes.map(({ id, title, detail: words, kept }) => {
        const Icon = kept ? LockIcon : ArrowLeftRightIcon
        return (
          <div key={id} className="flex items-start gap-3">
            <span
              aria-hidden
              className={cn(
                "flex size-7.5 shrink-0 items-center justify-center rounded-tile [&_svg]:size-4",
                kept ? "bg-hover text-chip-icon" : "bg-selection text-brand"
              )}
            >
              <Icon />
            </span>
            <div className="flex min-w-0 flex-col gap-0.5">
              <span className="text-sm font-semibold wrap-anywhere">{title}</span>
              <span className="t-sub wrap-anywhere">{words}</span>
            </div>
          </div>
        )
      })}
      {summary !== null && summary.more > 0 && (
        <p className="t-help m-0 mbs-auto row-divider pbs-3 tabular-nums">
          And {summary.more} more {summary.more === 1 ? "change" : "changes"}. Try the setup to see every
          line.
        </p>
      )}
    </Panel>
  )
}

/** Where the setup came from. The catalogue says where it was found, never that the player approved the listing. */
function Provenance({ entry }: { entry: ConfigDirectoryEntry }) {
  return (
    <footer className="t-help mbs-auto flex shrink-0 items-baseline justify-between gap-6 max-xl:flex-col max-xl:gap-2">
      <div className="flex items-baseline gap-2 max-lg:flex-col">
        <Status icon={<ShieldCheckIcon aria-hidden />}>Signed catalogue entry</Status>
        <div className="flex min-w-0 flex-col gap-1">
          <span className="text-muted-foreground wrap-anywhere">
            <bdi>As published by {entry.provenance.publishedBy}</bdi> ·{" "}
            <a href={entry.sourceUrl} {...outside}>
              Source
            </a>{" "}
            · <bdi>Credit: {entry.credit}</bdi>
          </span>
          <span className="wrap-anywhere">{provenanceWords(entry)}</span>
        </div>
      </div>
      <a href={removalAddress} {...outside} className="shrink-0">
        Ask to remove or correct this setup
      </a>
    </footer>
  )
}
