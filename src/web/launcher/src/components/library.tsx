import { cn } from "cn"
import { ChevronRightIcon, LoaderCircleIcon, LockIcon, MinusIcon } from "lucide-react"
import { useEffect, useEffectEvent, useState, useSyncExternalStore } from "react"

import weaponList from "../../../../../launcher/Resources/WeaponNames.json"

import { barItem, barPill, pageBar } from "@/components/configs-parts"
import { FileName, listHead, listRow, MapScene, RecordedName } from "@/components/library-parts"
import { RecordingView } from "@/components/library-recording"
import { Empty, Group, Row, Status } from "@/components/parts"
import { Button, buttonVariants } from "@/components/ui/button"
import { matchConnection, matchDay, matchDuration, matchHistoryState } from "@/core/matches"
import type { MatchConnection, MatchSummary } from "@/core/matches"
import { mapName, modeName } from "@/core/maps"
import type { RecordingHeader } from "@/core/recording-facts"
import { weaponNames } from "@/core/recording-page"
import { cleanName, plainName, recordingPlace } from "@/core/recording-text"
import { ProfileFiles } from "@/lib/configs-files"
import { Library, stamp, totalSize } from "@/lib/library"
import type { LibraryItem } from "@/lib/library"
import { writesMatchSummaries } from "@/lib/library-engine"
import { libraryRoute, recordingHash, tabHash } from "@/lib/library-route"
import type { LibraryTab } from "@/lib/library-route"
import { RecordingReader } from "@/lib/recording-reader"
import { useStore } from "@/lib/use-store"

/* The Library: the matches, recordings and screenshots that the game saved in this browser. */

const files = new ProfileFiles()
const library = new Library({ files, newReader: () => new RecordingReader(), weapons: weaponNames(weaponList) })

const headings: Record<LibraryTab, { readonly title: string; readonly sub: string }> = {
  matches: { title: "Matches", sub: "How your recent matches ran: ping and connection." },
  demos: { title: "Demos", sub: "Recorded matches play back in the game, from any point. Open one for its rounds and kills." },
  screenshots: { title: "Screenshots", sub: "Screenshots you take in a match." },
}

function useHash(): string {
  return useSyncExternalStore(
    listener => {
      addEventListener("hashchange", listener)
      return () => removeEventListener("hashchange", listener)
    },
    () => location.hash
  )
}

export function LibraryPage() {
  const state = useStore(library)
  const { tab, recording } = libraryRoute(useHash())
  const { demos, screenshots, matches, status } = state
  const showsMatches = writesMatchSummaries || matches.length > 0
  const tabs: readonly LibraryTab[] = showsMatches ? ["matches", "demos", "screenshots"] : ["demos", "screenshots"]
  const shown = tabs.includes(tab) ? tab : "demos"

  // What the game saved is there when the player comes back to this page, and when the game closes.
  const running = useEffectEvent(() => files.gameIsRunning)
  useEffect(() => {
    let waiting: AbortController | null = null
    const load = async () => {
      await library.load()
      if (!running() || waiting?.signal.aborted === false) return
      waiting = new AbortController()
      const { signal } = waiting
      if (await files.whenFree(signal)) {
        waiting = null
        await load()
      }
    }
    const look = () => { if (document.visibilityState === "visible") void load() }
    void load()
    document.addEventListener("visibilitychange", look)
    return () => {
      document.removeEventListener("visibilitychange", look)
      waiting?.abort()
    }
  }, [])

  useEffect(() => {
    if (status !== "ready") return
    if (recording === null) library.closeRecording()
    else void library.openRecording(recording)
  }, [demos, recording, status])

  const { title, sub } = headings[shown]
  return (
    <div className="relative z-1 flex min-h-0 flex-1 flex-col">
      <div className={cn(pageBar, "ps-6 max-xl:ps-6")}>
        <nav aria-label="Library section" className={barPill}>
          {tabs.map(known => (
            <a key={known} className={barItem} href={tabHash(known)} aria-current={known === shown ? "page" : undefined}>{headings[known].title}</a>
          ))}
        </nav>
      </div>
      {recording !== null && status === "ready" ? (
        <RecordingView
          key={recording}
          name={recording}
          recording={state.recording}
          known={demos.find(({ name }) => name === recording) ?? null}
          header={headerOf(demos.find(({ name }) => name === recording))}
          onRetry={() => void library.openRecording(recording)}
        />
      ) : (
        <main className="flex min-h-0 flex-1 flex-col px-6">
          <header className="flex shrink-0 items-end justify-between gap-5 ps-4 pbs-1 pbe-4.5">
            <div className="flex min-w-0 flex-col gap-1.5">
              <h1 className="t-page m-0">{title}</h1>
              <p className="t-sub m-0">{sub}</p>
            </div>
            {shown === "matches" && matches.length > 0 && (
              <Status tone="none" className="font-normal" icon={<LockIcon aria-hidden />}>Kept in this browser · the last 200 matches</Status>
            )}
          </header>
          {status === "loading" && (
            <p role="status" className="t-sub m-0 flex items-center justify-center gap-2 pbs-42">
              <LoaderCircleIcon aria-hidden className="size-4 animate-spin" />
              Opening your Library…
            </p>
          )}
          {status === "failed" && (
            <Empty title="Library unavailable" className="pbs-32">
              <p className="t-sub m-0 max-w-105">Your recordings and screenshots couldn’t be read. Check that this browser may keep data for this site, then try again.</p>
              <Button size="md" className="mbs-2" onClick={() => void library.load()}>Try Again</Button>
            </Empty>
          )}
          {status === "ready" && (
            <div className="-mx-1 min-h-0 flex-1 overflow-y-auto px-1 pbe-6">
              {shown === "matches" && <Matches matches={matches} />}
              {shown === "demos" && <Demos demos={demos} />}
              {shown === "screenshots" && <Screenshots screenshots={screenshots} />}
            </div>
          )}
        </main>
      )}
    </div>
  )
}

const headerOf = (demo: LibraryItem | undefined): RecordingHeader | null => (demo ? library.header(demo) : null)

const FindServer = () => <a href="#servers" className={cn(buttonVariants({ size: "md" }), "mbs-2")}>Find a Server</a>

/* Matches */

const connections: Record<MatchConnection, { readonly tone: "ok" | "warn" | "none"; readonly icon: React.ReactNode }> = {
  Steady: { tone: "ok", icon: true },
  "Some dips": { tone: "warn", icon: true },
  "Not measured": { tone: "none", icon: <MinusIcon aria-hidden /> },
}

function Matches({ matches }: { matches: readonly MatchSummary[] }) {
  if (matchHistoryState(true, matches) !== "ready")
    return (
      <Empty title="No matches yet" className="pbs-32">
        <p className="t-sub m-0 max-w-105">After each match the game notes how it ran, so Check-up can advise you. Play one and it shows up here.</p>
        <FindServer />
      </Empty>
    )
  return (
    <>
      <div aria-hidden className={listHead}>
        <span className="w-20">Map</span>
        <span className="flex-1">Match</span>
        <span className="w-25 text-end">Ping</span>
        <span className="w-32.5 text-end">Connection</span>
      </div>
      <ul className="m-0 flex list-none flex-col gap-1 p-0">
        {matches.map((match, index) => {
          const place = `${mapName(match.map)} · ${modeName(match.mode)}`
          const connection = matchConnection(match)
          const ended = new Date(match.endedAt)
          const time = Number.isNaN(ended.getTime()) ? "" : ended.toLocaleTimeString("en-GB", { hour: "2-digit", minute: "2-digit" })
          const when = `${matchDay(match.endedAt)} ${time}`.trim()
          const ping = match.pingAverageMS === null ? null : Math.round(match.pingAverageMS)
          return (
            <li key={`${match.endedAt} ${match.serverAddress} ${index}`} className={listRow}>
              <MapScene map={match.map} className="h-15 w-20 rounded-control" />
              <span className="flex min-w-0 flex-1 flex-col gap-1.25">
                <span className="truncate text-intro font-semibold">{place}</span>
                <span className="truncate font-mono text-xs text-muted-foreground uppercase">{[when, matchDuration(match.durationSeconds)].filter(Boolean).join(" · ")}</span>
              </span>
              <span className="w-25 text-end">
                <span className="text-subhead leading-none font-panel text-heading tabular-nums">{ping ?? "–"}</span>
                {ping === null ? <span className="sr-only">not measured</span> : <span className="t-help"> ms</span>}
              </span>
              <span className="flex w-32.5 justify-end">
                <Status tone={connections[connection].tone} icon={connections[connection].icon} circle={false}>{connection}</Status>
              </span>
            </li>
          )
        })}
      </ul>
    </>
  )
}

/* Demos */

const steps = [
  { step: "In a match, open the console", key: "~" },
  { step: "Start recording", key: "/record" },
  { step: "Stop when you’re done", key: "/stoprecord" },
]

/** What a row says under the file's name, for a screen reader too. */
function placeOf({ mapHint }: LibraryItem, header: RecordingHeader | null): string {
  if (header) return recordingPlace(header.map, header.mode)
  return [mapHint === null ? null : mapName(mapHint), "Recorded match"].filter(Boolean).join(" · ")
}

function Demos({ demos }: { demos: readonly LibraryItem[] }) {
  if (demos.length === 0)
    return (
      <Empty title="No recordings" className="pbs-32">
        <p className="t-sub m-0 max-w-105">Record a match, then watch it back from any point.</p>
        <Group role="list" className="mbs-2 w-110 text-start">
          {steps.map(({ step, key }, index) => (
            <Row key={key} role="listitem" className="min-h-11">
              <span className="w-4 text-intro font-semibold text-brand tabular-nums">{index + 1}</span>
              <span className="flex-1 text-sm">{step}</span>
              <kbd className="inline-flex h-6.5 items-center rounded-capsule border border-button-stroke bg-button px-3 font-mono text-xs text-chip-text">{key}</kbd>
            </Row>
          ))}
        </Group>
      </Empty>
    )
  return (
    <>
      <div aria-hidden className={listHead}>
        <span className="w-20">Map</span>
        <span className="flex-1">Recording</span>
        <span className="w-27.5 text-end">File date</span>
        <span className="w-17.5 text-end max-xl:hidden">Size</span>
        <span className="w-7" />
      </div>
      <ul className="m-0 flex list-none flex-col gap-1 p-0">
        {demos.map(demo => {
          const header = library.header(demo)
          const place = placeOf(demo, header)
          const server = header && plainName(header.server) !== "" ? header.server : null
          const name = cleanName(demo.name, 200)
          const date = stamp(demo.file.lastModified)
          return (
            <li key={demo.name} className={listRow}>
              <MapScene map={header?.map ?? demo.mapHint ?? demo.name} className="h-15 w-20 rounded-control" />
              <span className="flex min-w-0 flex-1 flex-col gap-1.25">
                <span className="truncate text-sm font-bold text-heading"><FileName>{name}</FileName></span>
                <span className="truncate text-xs text-muted-foreground">
                  {place}
                  {server !== null && <> · <RecordedName name={server} /></>}
                </span>
              </span>
              <span className="w-27.5 text-end font-mono text-control text-muted-foreground uppercase">{date}</span>
              <span className="w-17.5 text-end text-control text-tertiary tabular-nums max-xl:hidden">{demo.size}</span>
              <a
                href={recordingHash(demo.name)}
                aria-label={`Open ${name}`}
                title="Open"
                className="flex size-7 items-center justify-center rounded-full text-chip-icon outline-none after:absolute after:inset-0 after:rounded-panel focus-visible:after:outline-3 focus-visible:after:-outline-offset-2 focus-visible:after:outline-ring/75 focus-visible:after:outline-solid"
              >
                <ChevronRightIcon aria-hidden className="size-3.5" strokeWidth={2} />
              </a>
            </li>
          )
        })}
      </ul>
      <p className="t-help m-0 max-w-215 px-1.5 pbs-4">
        {demos.length === 1 ? "1 recording" : `${demos.length} recordings`}, {totalSize(demos)}, kept in this browser. Clearing this site’s data deletes them.
      </p>
    </>
  )
}

/* Screenshots */

function Screenshots({ screenshots }: { screenshots: readonly LibraryItem[] }) {
  if (screenshots.length === 0)
    return (
      <Empty title="No screenshots" className="pbs-32">
        <p className="t-sub m-0 max-w-105">Take one in a match with F12. It appears here when you come back.</p>
        <FindServer />
      </Empty>
    )
  return (
    <>
      <ul className="m-0 grid list-none grid-cols-4 gap-4.5 p-0 max-md:grid-cols-2">
        {screenshots.map(shot => <Screenshot key={shot.name} shot={shot} />)}
      </ul>
      <p className="t-help m-0 px-1.5 pbs-4">They are kept in this browser until you clear this site’s data.</p>
    </>
  )
}

/** The picture as it was taken, never cut. One that the browser can't draw keeps the map's drawing. */
function Screenshot({ shot }: { shot: LibraryItem }) {
  const [url, setUrl] = useState<string | null>(null)
  useEffect(() => {
    const address = URL.createObjectURL(shot.file)
    setUrl(address)
    return () => {
      setUrl(null)
      URL.revokeObjectURL(address)
    }
  }, [shot])
  const title = shot.mapHint === null ? cleanName(shot.name, 200) : mapName(shot.mapHint)
  const date = stamp(shot.file.lastModified)
  return (
    <li>
      <figure className="m-0 overflow-hidden rounded-crate border border-border bg-card">
        <span className="relative block aspect-4/3">
          <MapScene map={shot.mapHint ?? shot.name} className="absolute inset-0" />
          {url !== null && (
            <img
              src={url}
              alt={`Screenshot, ${title}, ${date}`}
              loading="lazy"
              decoding="async"
              className="absolute inset-0 size-full bg-crate object-contain"
              onError={() => setUrl(null)}
            />
          )}
        </span>
        <figcaption className="flex items-center justify-between gap-3 px-3.5 py-2.5 text-xs">
          <span className="min-w-0 truncate font-semibold"><bdi>{title}</bdi></span>
          <span className="shrink-0 font-mono text-muted-foreground uppercase">{date}</span>
        </figcaption>
      </figure>
    </li>
  )
}
