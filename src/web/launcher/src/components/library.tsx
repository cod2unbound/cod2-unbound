import { cn } from "cn"
import { Checkbox } from "@base-ui/react/checkbox"
import { ContextMenu } from "@base-ui/react/context-menu"
import {
  CheckIcon,
  ChevronRightIcon,
  CirclePauseIcon,
  DownloadIcon,
  EllipsisIcon,
  LoaderCircleIcon,
  LockIcon,
  MinusIcon,
  PlayIcon,
  PlusIcon,
  Trash2Icon,
  TriangleAlertIcon,
  XIcon,
} from "lucide-react"
import { useEffect, useRef, useState, useSyncExternalStore } from "react"
import type { ReactNode } from "react"

import weaponList from "../../../../../launcher/Resources/WeaponNames.json"

import { barItem, barPill, pageBar } from "@/components/configs-parts"
import { useConfirm } from "@/components/confirm"
import { checkLook } from "@/components/controls"
import type { LibraryProps } from "@/components/library-door"
import { DropToAdd } from "@/components/library-drop"
import { FileName, listHead, listRow, MapScene, RecordedName, usePicture } from "@/components/library-parts"
import { RecordingLink } from "@/components/recording-link"
import { watchPrefix } from "@/lib/recording-link"
import { RecordingView } from "@/components/library-recording"
import { RenameSheet, ScreenshotSheet, StatisticsSheet } from "@/components/library-sheets"
import { Banner, Empty, Group, Row, Status } from "@/components/parts"
import { Button, buttonVariants } from "@/components/ui/button"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuItem,
  DropdownMenuSeparator,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import {
  deleteMatchesTitle,
  matchConnection,
  matchDay,
  matchDuration,
  matchHistoryState,
} from "@/core/matches"
import type { MatchConnection, MatchSummary } from "@/core/matches"
import { mapName, modeName } from "@/core/maps"
import type { RecordingHeader } from "@/core/recording-facts"
import { weaponNames } from "@/core/recording-page"
import { cleanName, plainName, recordingPlace } from "@/core/recording-text"
import { checkupHash } from "@/lib/configs-door"
import { ProfileFiles } from "@/lib/configs-files"
import { features } from "@/lib/features.ts"
import { deleteSummaries } from "@/lib/last-match"
import { isNearlyFull, Library, stamp, totalSize } from "@/lib/library"
import type { LibraryItem } from "@/lib/library"
import { takeSent } from "@/lib/library-door"
import { libraryRoute, recordingHash, tabHash } from "@/lib/library-route"
import type { LibraryTab } from "@/lib/library-route"
import { MapPlans } from "@/lib/map-plans"
import { RecordingReader } from "@/lib/recording-reader"
import { saveEach } from "@/lib/save-files"
import { useStore } from "@/lib/use-store"
import { wordsOf } from "@/lib/storage-words.ts"

/* The Library: the matches, recordings and screenshots that the game saved in this browser. */

const files = new ProfileFiles()
const plans = new MapPlans(new RecordingReader())
const library = new Library({
  files,
  newReader: () => new RecordingReader(),
  planOf: (map) => plans.of(map),
  weapons: weaponNames(weaponList),
  storage: navigator.storage,
})

const headings: Record<LibraryTab, { readonly title: string; readonly sub: string }> = {
  matches: { title: "Matches", sub: "How your recent matches ran: ping and connection." },
  demos: {
    title: "Demos",
    sub: `Recorded matches play back in the game${features.jumpsInRecordings ? ", from any point" : ""}. Open one for its rounds and kills.`,
  },
  screenshots: { title: "Screenshots", sub: "Screenshots you take in a match." },
}

function useHash(): string {
  return useSyncExternalStore(
    (listener) => {
      addEventListener("hashchange", listener)
      return () => removeEventListener("hashchange", listener)
    },
    () => location.hash
  )
}

const pill =
  "glass flex h-11 shrink-0 cursor-pointer items-center gap-2 rounded-capsule px-4 text-control font-semibold text-foreground outline-none hover:text-heading focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-1 focus-visible:outline-ring/75 [&_svg]:size-4"

const save = (items: ReadonlyArray<LibraryItem>) => void saveEach(items.map(({ file }) => file))

/* What a player can do with a recording or a screenshot, wherever it is shown. */
interface Actions {
  readonly open: (item: LibraryItem) => void
  readonly watch: (item: LibraryItem, time?: number) => Promise<void>
  readonly rename: (item: LibraryItem) => void
  /** Asks first. Whether they are gone. */
  readonly remove: (items: ReadonlyArray<LibraryItem>) => Promise<boolean>
}

function useFreshLists() {
  // What the game saved is there when the player comes back to this page, and when the game closes.
  useEffect(() => {
    let waiting: AbortController | null = null
    const load = async () => {
      await library.load()
      if (!files.gameIsRunning || waiting?.signal.aborted === false) {
        return
      }
      waiting = new AbortController()
      const { signal } = waiting
      if (await files.whenFree(signal)) {
        waiting = null
        await load()
      }
    }
    const look = () => {
      if (document.visibilityState === "visible") {
        void load()
      }
    }
    void load()
    document.addEventListener("visibilitychange", look)
    return () => {
      document.removeEventListener("visibilitychange", look)
      waiting?.abort()
    }
  }, [])
}

export function LibraryPage({ launcher, onWatch }: LibraryProps) {
  const { matchSummaries: summariesOn } = useStore(launcher.settings, () => launcher.settings.preferences)
  const state = useStore(library)
  const hash = useHash()
  const { tab, recording } = libraryRoute(hash)
  const setup = useStore(launcher.setup)
  const page = useStore(launcher.page)
  const { demos, screenshots, matches, status } = state
  const showsMatches = features.matchSummaries || matches.length > 0
  const tabs: ReadonlyArray<LibraryTab> = showsMatches
    ? ["matches", "demos", "screenshots"]
    : ["demos", "screenshots"]
  const shown = tabs.includes(tab) ? tab : "demos"
  const confirm = useConfirm()
  const [renaming, setRenaming] = useState<LibraryItem | null>(null)
  const [savesStatistics, setSavesStatistics] = useState(false)
  const [viewing, setViewing] = useState<string | null>(null)
  const [chosen, setChosen] = useState<ReadonlySet<string> | null>(null)
  const [quiet, setQuiet] = useState(false)
  const picker = useRef<HTMLInputElement>(null)
  useFreshLists()
  useEffect(() => {
    const sent = takeSent()
    if (sent.length > 0) {
      void library.add(sent)
    }
  }, [])

  useEffect(() => {
    if (status !== "ready") {
      return
    }
    if (recording === null) {
      library.closeRecording()
    } else {
      void library.openRecording(recording)
    }
  }, [demos, recording, status])
  // What was said, and what was chosen, belongs to the place it was about.
  const [place, setPlace] = useState({ shown, recording })
  if (place.shown !== shown || place.recording !== recording) {
    setPlace({ shown, recording })
    setChosen(null)
    setSavesStatistics(false)
  }
  useEffect(() => {
    library.moved(recording)
  }, [shown, recording])

  const items = shown === "demos" ? demos : shown === "screenshots" ? screenshots : []
  const picked = chosen ? items.filter(({ name }) => chosen.has(name)) : []
  const known = recording === null ? undefined : demos.find(({ name }) => name === recording)
  const viewed = screenshots.findIndex(({ name }) => name === viewing)

  const actions: Actions = {
    open: ({ kind, name }) => {
      if (kind === "demo") {
        location.hash = recordingHash(name)
      } else {
        setViewing(name)
      }
    },
    watch: async (item, time = 0) => {
      if (await library.gameRuns()) {
        library.note("Close the game before watching a recording.")
        return
      }
      const recording = await library.prepare(item, time)
      if (recording) {
        onWatch(recording)
      }
    },
    rename: setRenaming,
    remove: async (removed) => {
      const [item] = removed
      if (!item || !(await confirm(questionFor(removed)))) {
        return false
      }
      const gone = await library.remove(removed)
      if (gone && item.kind === "demo" && item.name === recording) {
        location.replace(tabHash("demos"))
      }
      return gone
    },
  }
  const forget = async () => {
    const sure = await confirm({
      title: deleteMatchesTitle(matches.length),
      body: "Home forgets your last match and starts again from the next one. This can’t be undone.",
      action: "Delete Summaries",
      danger: true,
    })
    if (!sure) {
      return
    }
    const problem = await deleteSummaries().then(
      () => null,
      (error: unknown) => wordsOf(error, "Try again.")
    )
    await library.load()
    void launcher.lookAtMatches()
    if (problem !== null) {
      library.note(problem)
    }
  }

  const { title, sub } = headings[shown]
  const notes = (
    <>
      {state.notes.map(({ tone, text }) => (
        <Note key={text} tone={tone} text={text} onClose={() => library.dismiss()} />
      ))}
      {shown === "demos" && recording === null && !quiet && isNearlyFull(state.room) && (
        <Note
          tone="tip"
          text={`Storage is nearly full. This browser has about ${Math.round(state.room / 1_000_000)} MB left for this site, and a long match can take 20 MB. Save recordings to your computer, then delete them here.`}
          onClose={() => setQuiet(true)}
        >
          {demos.length > 0 && chosen === null && (
            <Button onClick={() => setChosen(new Set())}>Choose Several</Button>
          )}
        </Note>
      )}
    </>
  )
  return (
    <div className="relative z-1 flex min-h-0 flex-1 flex-col">
      <div className={cn(pageBar, "ps-6 max-xl:ps-6")}>
        <nav aria-label="Library section" className={barPill}>
          {tabs.map((name) => (
            <a
              key={name}
              className={barItem}
              href={tabHash(name)}
              aria-current={name === shown ? "page" : undefined}
            >
              {headings[name].title}
            </a>
          ))}
        </nav>
        <div className="flex-1" />
        {status === "ready" && known && (
          <button type="button" className={pill} onClick={() => save([known])}>
            <DownloadIcon aria-hidden />
            Save to Computer…
          </button>
        )}
        {status === "ready" && recording === null && (
          <>
            {chosen === null ? (
              <>
                {items.length > 0 && (
                  <button type="button" className={pill} onClick={() => setChosen(new Set())}>
                    Choose Several
                  </button>
                )}
                {shown === "demos" && (
                  <button type="button" className={pill} onClick={() => picker.current?.click()}>
                    <PlusIcon aria-hidden />
                    Add a Recording…
                  </button>
                )}
                {shown === "matches" && matches.length > 0 && (
                  <button type="button" className={pill} onClick={() => void forget()}>
                    <Trash2Icon aria-hidden />
                    Delete Summaries…
                  </button>
                )}
              </>
            ) : (
              <div
                role="toolbar"
                aria-label={shown === "demos" ? "Chosen recordings" : "Chosen screenshots"}
                className="glass flex h-11 shrink-0 items-center gap-2 rounded-capsule ps-4 pe-1.5"
              >
                <span role="status" className="text-control whitespace-nowrap tabular-nums">
                  {picked.length} chosen{picked.length > 0 && ` · ${totalSize(picked)}`}
                </span>
                <Button disabled={picked.length === 0} onClick={() => save(picked)}>
                  Save to Computer…
                </Button>
                <Button
                  variant="danger"
                  disabled={picked.length === 0}
                  onClick={() =>
                    void actions.remove(picked).then((gone) => {
                      if (gone) {
                        setChosen(null)
                      }
                    })
                  }
                >
                  Delete…
                </Button>
                <Button variant="quiet" onClick={() => setChosen(null)}>
                  Done
                </Button>
              </div>
            )}
          </>
        )}
      </div>
      <input
        ref={picker}
        type="file"
        multiple
        hidden
        accept=".dm_1"
        onChange={(event) => {
          const files = [...(event.target.files ?? [])]
          event.target.value = ""
          if (files.length > 0) {
            void library.add(files)
          }
        }}
      />
      {recording !== null && status === "ready" ? (
        <RecordingView
          key={recording}
          name={recording}
          recording={state.recording}
          known={known ?? null}
          header={known ? library.header(known) : null}
          notes={notes}
          menu={
            known && (
              <DemoMenu
                item={known}
                actions={actions}
                onSaveStatistics={state.recording?.saved ? () => setSavesStatistics(true) : undefined}
              />
            )
          }
          onWatch={(time) => {
            if (known) {
              void actions.watch(known, time)
            }
          }}
          onRetry={() => void library.openRecording(recording)}
          onMap={() => void library.openMap()}
        />
      ) : (
        <main className="flex min-h-0 flex-1 flex-col px-6">
          <header className="flex shrink-0 items-end justify-between gap-5 ps-4 pbs-1 pbe-4.5">
            <div className="flex min-w-0 flex-col gap-1.5">
              <h1 className="t-page m-0">{title}</h1>
              <p className="t-sub m-0">{sub}</p>
            </div>
            {shown === "matches" && matches.length > 0 && (
              <Status tone="none" className="font-normal" icon={<LockIcon aria-hidden />}>
                Kept in this browser · the last 200 matches
              </Status>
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
              <p className="t-sub m-0 max-w-105">
                Your recordings and screenshots couldn’t be read. Check that this browser may keep data for
                this site, then try again.
              </p>
              <Button size="md" className="mbs-2" onClick={() => void library.load()}>
                Try Again
              </Button>
            </Empty>
          )}
          {status === "ready" && (
            <>
              {notes}
              <div className="-mx-1 min-h-0 flex-1 overflow-y-auto px-1 pbe-6">
                {shown === "matches" && (
                  <Matches
                    matches={matches}
                    on={summariesOn}
                    onTurnOn={() => launcher.openSettings("privacy")}
                  />
                )}
                {shown === "demos" && (
                  <Demos
                    demos={demos}
                    actions={actions}
                    chosen={chosen}
                    onChoose={setChosen}
                    onAdd={() => picker.current?.click()}
                  />
                )}
                {shown === "screenshots" && (
                  <Screenshots
                    screenshots={screenshots}
                    actions={actions}
                    chosen={chosen}
                    onChoose={setChosen}
                  />
                )}
              </div>
            </>
          )}
        </main>
      )}
      {hash.startsWith(watchPrefix) && !setup.open && !page.settingsOpen && !page.sheet && (
        <RecordingLink key={hash} hash={hash} library={library} />
      )}
      <DropToAdd
        onFiles={(dropped) => {
          if (shown !== "demos" || recording !== null) {
            location.hash = tabHash("demos")
          }
          void library.add(dropped)
        }}
      />
      {renaming && (
        <RenameSheet
          item={renaming}
          onClose={() => setRenaming(null)}
          onRename={async (typed) => {
            const { name, problem } = await library.rename(renaming, typed)
            if (name !== null && recording === renaming.name && name !== recording) {
              location.replace(recordingHash(name))
            }
            return problem
          }}
        />
      )}
      {savesStatistics && recording !== null && state.recording?.saved && (
        <StatisticsSheet
          recording={recording}
          title={state.recording.page?.title ?? ""}
          saved={state.recording.saved}
          onClose={() => setSavesStatistics(false)}
        />
      )}
      {viewed >= 0 && (
        <ScreenshotSheet
          shot={screenshots[viewed]}
          title={titleOf(screenshots[viewed])}
          onCopy={() => copyImage(screenshots[viewed].file)}
          onSave={() => save([screenshots[viewed]])}
          onDelete={() => void actions.remove([screenshots[viewed]])}
          onStep={(step) => setViewing(screenshots[viewed + step]?.name ?? viewing)}
          onClose={() => setViewing(null)}
        />
      )}
    </div>
  )
}

function questionFor(items: ReadonlyArray<LibraryItem>) {
  const [item] = items
  const kind = item?.kind === "screenshot" ? "screenshot" : "recording"
  const first = { label: "Save to Computer…", run: () => save(items) }
  if (items.length > 1) {
    return {
      title: `Delete ${items.length} ${kind}s?`,
      body: `${totalSize(items)}. They are deleted from this browser for good. Save them to your computer first if you want to keep them.`,
      action: `Delete ${items.length} ${kind === "recording" ? "Recordings" : "Screenshots"}`,
      danger: true,
      first,
    }
  }
  if (kind === "screenshot") {
    return {
      title: "Delete this screenshot?",
      body: "It is deleted from this browser for good.",
      action: "Delete",
      danger: true,
    }
  }
  return {
    title: `Delete “${cleanName(item?.name ?? "", 200)}”?`,
    body: "It is deleted from this browser for good. Save it to your computer first if you want to keep it.",
    action: "Delete",
    danger: true,
    first,
  }
}

function Note({
  tone,
  text,
  onClose,
  children,
}: {
  tone: "ok" | "bad" | "tip"
  text: string
  onClose: () => void
  children?: ReactNode
}) {
  return (
    <Banner
      role={tone === "bad" ? "alert" : "status"}
      tone={tone}
      icon={tone === "ok" ? <CheckIcon aria-hidden /> : <TriangleAlertIcon aria-hidden />}
      className="mbe-3.5 shrink-0 items-center"
    >
      <div className="flex items-center gap-2.5">
        <span className="min-w-0 flex-1 wrap-anywhere">{text}</span>
        {children}
        <Button
          variant="icon"
          size="icon-sm"
          className="-my-1"
          aria-label="Close this message"
          onClick={onClose}
        >
          <XIcon aria-hidden />
        </Button>
      </div>
    </Banner>
  )
}

/** Whether the picture is on the clipboard. A clipboard takes PNG, so a photo is turned into one. */
async function copyImage(file: File): Promise<boolean> {
  const png = async (): Promise<Blob> => {
    if (file.type === "image/png") {
      return file
    }
    const picture = await createImageBitmap(file)
    const canvas = new OffscreenCanvas(picture.width, picture.height)
    canvas.getContext("2d")?.drawImage(picture, 0, 0)
    picture.close()
    return canvas.convertToBlob({ type: "image/png" })
  }
  try {
    // The clipboard is asked for at once, while the browser still knows of the click.
    await navigator.clipboard.write([new ClipboardItem({ "image/png": png() })])
    return true
  } catch {
    library.note("The screenshot wasn’t copied. Allow this page to use the clipboard, then try again.")
    return false
  }
}

const FindServer = () => (
  <a href="#servers" className={cn(buttonVariants({ size: "md" }), "mbs-2")}>
    Find a Server
  </a>
)

/* Matches */

const connections: Record<
  MatchConnection,
  { readonly tone: "ok" | "warn" | "none"; readonly icon: ReactNode }
> = {
  Steady: { tone: "ok", icon: true },
  "Some dips": { tone: "warn", icon: true },
  "Not measured": { tone: "none", icon: <MinusIcon aria-hidden /> },
}

function Matches({
  matches,
  on,
  onTurnOn,
}: {
  matches: ReadonlyArray<MatchSummary>
  on: boolean
  onTurnOn: () => void
}) {
  const history = matchHistoryState(on, matches)
  const turnOn = (
    <Button size="md" className="shrink-0" onClick={onTurnOn}>
      Turn On in Settings…
    </Button>
  )
  if (history === "off") {
    return (
      <Empty title="Match summaries are off" className="pbs-32">
        <p className="t-sub m-0 max-w-105">
          Turn them on to see how each match ran. They stay in this browser.
        </p>
        <div className="mbs-2">{turnOn}</div>
      </Empty>
    )
  }
  if (history === "empty") {
    return (
      <Empty title="No matches yet" className="pbs-32">
        <p className="t-sub m-0 max-w-105">
          After each match the game notes how it ran, so Check-up can advise you. Play one and it shows up
          here.
        </p>
        <FindServer />
      </Empty>
    )
  }
  return (
    <>
      {history === "offWithHistory" && (
        <Banner icon={<CirclePauseIcon aria-hidden />} className="mbe-3.5 items-center">
          <div className="flex items-center gap-2.5">
            <span className="min-w-0 flex-1">
              Match summaries are off, so new matches aren’t added. These stay in this browser until you
              delete them.
            </span>
            {turnOn}
          </div>
        </Banner>
      )}
      <div aria-hidden className={cn(listHead, "max-md:hidden")}>
        <span className="w-20">Map</span>
        <span className="flex-1">Match</span>
        <span className="w-25 text-end">Ping</span>
        <span className="w-32.5 text-end">Connection</span>
        <span className="w-27.5" />
      </div>
      <ul className="m-0 flex list-none flex-col gap-1 p-0">
        {matches.map((match, index) => {
          const place = `${mapName(match.map)} · ${modeName(match.mode)}`
          const connection = matchConnection(match)
          const ended = new Date(match.endedAt)
          const time = Number.isNaN(ended.getTime())
            ? ""
            : ended.toLocaleTimeString("en-GB", { hour: "2-digit", minute: "2-digit" })
          const when = `${matchDay(match.endedAt)} ${time}`.trim()
          const ping = match.pingAverageMS === null ? null : Math.round(match.pingAverageMS)
          return (
            <li
              key={`${match.endedAt} ${match.serverAddress} ${index}`}
              className={cn(listRow, "max-md:flex-wrap")}
            >
              <MapScene map={match.map} className="h-15 w-20 rounded-control" />
              <span className="flex min-w-0 flex-1 flex-col gap-1.25">
                <span className="truncate text-intro font-semibold">{place}</span>
                <span className="truncate font-mono text-xs text-muted-foreground uppercase">
                  {[when, matchDuration(match.durationSeconds)].filter(Boolean).join(" · ")}
                </span>
              </span>
              {/* Without room beside the match, its figures and the button go under its words. */}
              <span className="flex items-center gap-4 max-md:basis-full max-md:ps-24">
                <span className="w-25 text-end max-md:w-auto">
                  <span className="text-subhead leading-none font-panel text-heading tabular-nums">
                    {ping ?? "–"}
                  </span>
                  {ping === null ? (
                    <span className="sr-only">not measured</span>
                  ) : (
                    <span className="t-help"> ms</span>
                  )}
                </span>
                <span className="flex w-32.5 justify-end max-md:w-auto">
                  <Status
                    tone={connections[connection].tone}
                    icon={connections[connection].icon}
                    circle={false}
                  >
                    {connection}
                  </Status>
                </span>
                <span className="flex w-27.5 justify-end max-md:ms-auto max-md:w-auto">
                  <a
                    className={buttonVariants()}
                    href={checkupHash(match.endedAt)}
                    aria-label={`Check-up for ${place}, ${when}`}
                  >
                    Check-up
                  </a>
                </span>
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
  if (header) {
    return recordingPlace(header.map, header.mode)
  }
  return [mapHint === null ? null : mapName(mapHint), "Recorded match"].filter(Boolean).join(" · ")
}

/** The menu of a recording, in its row and on its page. */
function DemoMenu({
  item,
  actions,
  inRow = false,
  onSaveStatistics,
}: {
  item: LibraryItem
  actions: Actions
  inRow?: boolean
  /** Only on the page of a recording that could be read. */
  onSaveStatistics?: (() => void) | undefined
}) {
  return (
    <DropdownMenu>
      <DropdownMenuTrigger
        render={
          inRow ? (
            <Button
              variant="icon"
              size="icon-sm"
              className="z-1"
              aria-label={`More actions for ${cleanName(item.name, 200)}`}
            />
          ) : (
            <Button size="icon" aria-label="More actions" />
          )
        }
      >
        <EllipsisIcon aria-hidden />
      </DropdownMenuTrigger>
      <DropdownMenuContent align="end">
        {inRow && <DropdownMenuItem onClick={() => actions.open(item)}>Open</DropdownMenuItem>}
        <DropdownMenuItem onClick={() => void actions.watch(item)}>Watch</DropdownMenuItem>
        <DropdownMenuSeparator />
        <DropdownMenuItem onClick={() => save([item])}>Save to Computer…</DropdownMenuItem>
        {onSaveStatistics && <DropdownMenuItem onClick={onSaveStatistics}>Save Statistics…</DropdownMenuItem>}
        <DropdownMenuItem onClick={() => actions.rename(item)}>Rename…</DropdownMenuItem>
        <DropdownMenuSeparator />
        <DropdownMenuItem onClick={() => void actions.remove([item])}>Delete…</DropdownMenuItem>
      </DropdownMenuContent>
    </DropdownMenu>
  )
}

type Chosen = ReadonlySet<string> | null

/** The box covers its whole row or picture, so a click anywhere on it chooses. */
function Choose({
  name,
  chosen,
  onChoose,
  className,
}: {
  name: string
  chosen: ReadonlySet<string>
  onChoose: (chosen: Chosen) => void
  className?: string
}) {
  return (
    <Checkbox.Root
      className={cn(checkLook, "after:absolute after:inset-0", className)}
      checked={chosen.has(name)}
      aria-label={`Choose ${cleanName(name, 200)}`}
      onCheckedChange={(on) =>
        onChoose(new Set(on ? [...chosen, name] : [...chosen].filter((other) => other !== name)))
      }
    >
      <Checkbox.Indicator>
        <CheckIcon aria-hidden strokeWidth={3} />
      </Checkbox.Indicator>
    </Checkbox.Root>
  )
}

const picked = "border-selection-stroke bg-selection row-tones hover:bg-selection"

function Demos({
  demos,
  actions,
  chosen,
  onChoose,
  onAdd,
}: {
  demos: ReadonlyArray<LibraryItem>
  actions: Actions
  chosen: Chosen
  onChoose: (chosen: Chosen) => void
  onAdd: () => void
}) {
  if (demos.length === 0) {
    return (
      <Empty title="No recordings" className="pbs-32">
        <p className="t-sub m-0 max-w-105">
          Record a match, then watch it back{features.jumpsInRecordings && " from any point"}. You can also
          drop a recording from your computer on this page.
        </p>
        <Group role="list" className="mbs-2 w-110 text-start">
          {steps.map(({ step, key }, index) => (
            <Row key={key} role="listitem" className="min-h-11">
              <span className="w-4 text-intro font-semibold text-brand tabular-nums">{index + 1}</span>
              <span className="flex-1 text-sm">{step}</span>
              <kbd className="inline-flex h-6.5 items-center rounded-capsule border border-button-stroke bg-button px-3 font-mono text-xs text-chip-text">
                {key}
              </kbd>
            </Row>
          ))}
        </Group>
        <Button size="md" className="mbs-2" onClick={onAdd}>
          Add a Recording…
        </Button>
      </Empty>
    )
  }
  return (
    <>
      <div aria-hidden className={listHead}>
        {chosen && <span className="w-4" />}
        <span className="w-20">Map</span>
        <span className="flex-1">Recording</span>
        <span className="w-27.5 text-end">File date</span>
        <span className="w-17.5 text-end max-xl:hidden">Size</span>
        <span className="w-42.5" />
      </div>
      <ul className="m-0 flex list-none flex-col gap-1 p-0">
        {demos.map((demo) => {
          const header = library.header(demo)
          const place = placeOf(demo, header)
          const server = header && plainName(header.server) !== "" ? header.server : null
          const name = cleanName(demo.name, 200)
          const date = stamp(demo.file.lastModified)
          return (
            <li key={demo.name} className={cn(listRow, chosen?.has(demo.name) && picked)}>
              {chosen && <Choose name={demo.name} chosen={chosen} onChoose={onChoose} />}
              <MapScene
                map={header?.map ?? demo.mapHint ?? demo.name}
                className="h-15 w-20 rounded-control"
              />
              <span className="flex min-w-0 flex-1 flex-col gap-1.25">
                <span className="truncate text-sm font-bold text-heading">
                  <FileName>{name}</FileName>
                </span>
                <span className="truncate text-xs text-muted-foreground">
                  {place}
                  {server !== null && (
                    <>
                      {" "}
                      · <RecordedName name={server} />
                    </>
                  )}
                </span>
              </span>
              <span className="w-27.5 text-end font-mono text-control text-muted-foreground uppercase">
                {date}
              </span>
              <span className="w-17.5 text-end text-control text-tertiary tabular-nums max-xl:hidden">
                {demo.size}
              </span>
              {chosen ? (
                <span className="w-42.5" />
              ) : (
                <span className="flex w-42.5 items-center justify-end gap-2">
                  <Button
                    className="z-1"
                    aria-label={`Watch ${name}`}
                    onClick={() => void actions.watch(demo)}
                  >
                    <PlayIcon aria-hidden className="fill-current" />
                    Watch
                  </Button>
                  <DemoMenu item={demo} actions={actions} inRow />
                  <a
                    href={recordingHash(demo.name)}
                    aria-label={`Open ${name}`}
                    title="Open"
                    className="flex size-7 items-center justify-center rounded-full text-chip-icon outline-none after:absolute after:inset-0 after:rounded-panel focus-visible:after:outline-3 focus-visible:after:-outline-offset-2 focus-visible:after:outline-ring/75 focus-visible:after:outline-solid"
                  >
                    <ChevronRightIcon aria-hidden className="size-3.5" strokeWidth={2} />
                  </a>
                </span>
              )}
            </li>
          )
        })}
      </ul>
      <p className="t-help m-0 max-w-215 px-1.5 pbs-4">
        {demos.length === 1 ? "1 recording" : `${demos.length} recordings`}, {totalSize(demos)}, kept in this
        browser. Clearing this site’s data deletes them, so save the ones you want to keep to your computer. A
        recording you drop on this page is added here.
      </p>
    </>
  )
}

/* Screenshots */

const titleOf = ({ name, mapHint }: LibraryItem): string =>
  mapHint === null ? cleanName(name, 200) : mapName(mapHint)

function Screenshots({
  screenshots,
  actions,
  chosen,
  onChoose,
}: {
  screenshots: ReadonlyArray<LibraryItem>
  actions: Actions
  chosen: Chosen
  onChoose: (chosen: Chosen) => void
}) {
  if (screenshots.length === 0) {
    return (
      <Empty title="No screenshots" className="pbs-32">
        <p className="t-sub m-0 max-w-105">
          Take one in a match with F12. It appears here when you come back.
        </p>
        <FindServer />
      </Empty>
    )
  }
  return (
    <>
      <ul className="m-0 grid list-none grid-cols-4 gap-4.5 p-0 max-md:grid-cols-2">
        {screenshots.map((shot) => (
          <Screenshot key={shot.name} shot={shot} actions={actions} chosen={chosen} onChoose={onChoose} />
        ))}
      </ul>
      <p className="t-help m-0 px-1.5 pbs-4">
        Click a screenshot to see it large. Right-click for Copy Image, Save to Computer and Delete. They are
        kept in this browser until you delete them or clear this site’s data.
      </p>
    </>
  )
}

/** The picture as it was taken, never cut. One that the browser can't draw keeps the map's drawing. */
function Screenshot({
  shot,
  actions,
  chosen,
  onChoose,
}: {
  shot: LibraryItem
  actions: Actions
  chosen: Chosen
  onChoose: (chosen: Chosen) => void
}) {
  const picture = usePicture(shot.file)
  const [undrawn, setUndrawn] = useState<File | null>(null)
  const title = titleOf(shot)
  const date = stamp(shot.file.lastModified)
  return (
    <ContextMenu.Root>
      <ContextMenu.Trigger
        render={
          <li
            className={cn(
              "relative overflow-hidden rounded-crate border border-border bg-card",
              chosen?.has(shot.name) && "border-selection-stroke"
            )}
          />
        }
      >
        <span className="relative block aspect-4/3">
          <MapScene map={shot.mapHint ?? shot.name} className="absolute inset-0" />
          {undrawn !== shot.file && (
            <img
              ref={picture}
              alt=""
              loading="lazy"
              decoding="async"
              className="absolute inset-0 size-full bg-crate object-contain"
              onError={() => setUndrawn(shot.file)}
            />
          )}
        </span>
        <span className="flex items-center justify-between gap-3 px-3.5 py-2.5 text-xs">
          <span className="min-w-0 truncate font-semibold">
            <bdi>{title}</bdi>
          </span>
          <span className="shrink-0 font-mono text-muted-foreground uppercase">{date}</span>
        </span>
        {chosen ? (
          <Choose
            name={shot.name}
            chosen={chosen}
            onChoose={onChoose}
            className="absolute inset-bs-3 inset-s-3"
          />
        ) : (
          <button
            type="button"
            aria-label={`Open screenshot, ${title}, ${date}`}
            className="absolute inset-0 cursor-pointer rounded-crate border-0 bg-transparent outline-none focus-visible:outline-3 focus-visible:-outline-offset-3 focus-visible:outline-ring/75 focus-visible:outline-solid"
            onClick={() => actions.open(shot)}
          />
        )}
      </ContextMenu.Trigger>
      <DropdownMenuContent>
        <DropdownMenuItem onClick={() => actions.open(shot)}>Open</DropdownMenuItem>
        <DropdownMenuItem onClick={() => void copyImage(shot.file)}>Copy Image</DropdownMenuItem>
        <DropdownMenuItem onClick={() => save([shot])}>Save to Computer…</DropdownMenuItem>
        <DropdownMenuSeparator />
        <DropdownMenuItem onClick={() => void actions.remove([shot])}>Delete…</DropdownMenuItem>
      </DropdownMenuContent>
    </ContextMenu.Root>
  )
}
