import { isHtmlElement } from "@/lib/targets.ts"
import { cn } from "cn"
import {
  ChevronLeftIcon,
  ChevronRightIcon,
  InfoIcon,
  LoaderCircleIcon,
  PlayIcon,
  TriangleAlertIcon,
} from "lucide-react"
import { useEffect, useState } from "react"
import type { KeyboardEvent as ReactKeyboardEvent, ReactNode } from "react"

import { choiceRow, Segments } from "@/components/configs-parts"
import { RecordingMap } from "@/components/library-map"
import { FileName, MapScene, RecordedName, SideMark } from "@/components/library-parts"
import { Banner, Empty } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { mapName } from "@/core/maps"
import type { RecordingHeader } from "@/core/recording-facts"
import { killsIn, killsTitle, notRecorded, recordingWords } from "@/core/recording-page"
import type {
  PageKill,
  PagePart,
  PagePlayer,
  PageRound,
  PageTeam,
  RecordingPage,
  RoundChoice,
} from "@/core/recording-page"
import {
  aboutPlayer,
  playerColumns,
  playerFigures,
  playersNote,
  roundWord,
  shotsNote,
  shotsTitle,
  spokenRound,
  weaponsNote,
} from "@/core/recording-statistics"
import type { PlayerRound } from "@/core/recording-statistics"
import { cleanName, recordingPlace } from "@/core/recording-text"
import { features } from "@/lib/features.ts"
import { stamp } from "@/lib/library"
import type { LibraryItem, OpenRecording } from "@/lib/library"
import { MapClock } from "@/lib/map-clock"
import { tabHash } from "@/lib/library-route"
import { useWide } from "@/lib/use-wide"

/* The page of one recording: its rounds, kills and players. The words and figures come ready from core. */

type Side = "kills" | "players" | "map"

const backLink =
  "flex h-7 w-fit items-center gap-1 rounded-capsule px-1.5 text-control font-semibold text-link no-underline hover:underline"
/* The heads stand in the same columns as the rows: what the row's button holds, then the place of the play symbol. */
const listLabels = "t-label flex shrink-0 items-center border-x border-transparent px-2.5 pbe-2"
const chooserColumns = "flex min-w-0 flex-1 items-center"
const row = cn(choiceRow, "relative h-9 shrink-0 rounded-well px-2.5 text-control")
/** The small play symbol at the end of a row. Tab reaches the one of the chosen row. */
function WatchHere({
  from,
  chosen,
  className,
  onWatch,
}: {
  from: string
  chosen: boolean
  className?: string
  onWatch: () => void
}) {
  return (
    <Button
      variant="icon"
      size="icon-sm"
      className={cn("z-1", chosen ? "text-brand" : "text-tertiary", className)}
      tabIndex={chosen ? 0 : -1}
      aria-label={`Watch from ${from}`}
      title="Watch From Here"
      onClick={onWatch}
    >
      <PlayIcon aria-hidden className="size-3 fill-current" />
    </Button>
  )
}

/* The button that chooses a row covers the whole of it. */
const chooser =
  "flex h-full min-w-0 flex-1 cursor-pointer items-center border-0 bg-transparent p-0 text-start text-inherit outline-none after:absolute after:inset-0 after:rounded-well focus-visible:after:outline-3 focus-visible:after:-outline-offset-2 focus-visible:after:outline-ring/75 focus-visible:after:outline-solid"

export function RecordingView({
  name,
  known,
  header,
  recording,
  notes,
  menu,
  onWatch,
  onRetry,
  onMap,
}: {
  name: string
  /** Its row in the list. Null when the file is not there. */
  known: LibraryItem | null
  header: RecordingHeader | null
  recording: OpenRecording | null
  notes: ReactNode
  menu: ReactNode
  /** From the beginning, or from a time in the recording. */
  onWatch: (time?: number) => void
  onRetry: () => void
  /** The player wants to see the match from above. */
  onMap: () => void
}) {
  const [side, setSide] = useState<Side>("kills")
  // The map needs the room in a small window.
  const spare = side === "map" ? "max-xl:hidden" : undefined
  useEffect(() => {
    const leave = (event: KeyboardEvent) => {
      if (
        event.key !== "Escape" ||
        event.defaultPrevented ||
        document.querySelector("[role=dialog], [role=alertdialog], [role=menu]")
      ) {
        return
      }
      location.hash = tabHash("demos")
    }
    addEventListener("keydown", leave)
    return () => removeEventListener("keydown", leave)
  }, [])

  const back = (
    <a href={tabHash("demos")} className={backLink}>
      <ChevronLeftIcon aria-hidden className="size-3.5" strokeWidth={2} />
      Demos
    </a>
  )
  if (!known) {
    return (
      <main className="flex min-h-0 flex-1 flex-col px-6">
        <div className="ps-2">{back}</div>
        <Empty title="Recording not found" className="pbs-32">
          <p className="m-0 max-w-105 t-sub">
            It isn’t in this browser under this name. It may have been renamed or deleted.
          </p>
        </Empty>
      </main>
    )
  }

  const { state, version } = recording?.reading ?? { state: "loading", version: "" }
  const page = recording?.page ?? null
  const file = cleanName(name, 200)
  const map = page?.map ?? header?.map ?? known.mapHint
  // A recording that can't be read has only its file's name.
  const title =
    page?.title ??
    (state === "cannotBeRead"
      ? null
      : header
        ? recordingPlace(header.map, header.mode)
        : known.mapHint && mapName(known.mapHint))
  return (
    <main aria-label={title ?? file} className="flex min-h-0 flex-1 flex-col gap-4 px-6 pbe-5">
      <div className="flex shrink-0 flex-col gap-2.5">
        <div className="ps-2">{back}</div>
        <header className="flex items-center gap-5 ps-3.5 pe-1">
          <MapScene map={map ?? name} className={cn("h-22.5 w-30 rounded-banner", spare)} />
          <div className="flex min-w-0 flex-1 flex-col gap-1.5">
            <h1 className="m-0 truncate t-page">
              <bdi>{title ?? file}</bdi>
            </h1>
            {page && (
              <p className={cn("m-0 truncate text-sm", spare)}>
                {page.server !== "" && (
                  <>
                    <RecordedName name={page.server} />
                    <span className="text-muted-foreground"> · </span>
                  </>
                )}
                <span className="text-muted-foreground">{page.facts}</span>
              </p>
            )}
            {state === "otherVersion" && (
              <p className="m-0 truncate text-sm text-muted-foreground">version {version}</p>
            )}
            <p className={cn("m-0 truncate t-sub", spare)}>
              {title !== null && (
                <>
                  <FileName>{file}</FileName> ·{" "}
                </>
              )}
              {known.size} · file date {stamp(known.file.lastModified)}
            </p>
          </div>
          {menu}
          {state === "cannotBeRead" && (
            <Button size="md" onClick={() => onWatch()}>
              <PlayIcon aria-hidden className="fill-current" />
              Try to Watch
            </Button>
          )}
          {state !== "cannotBeRead" && state !== "otherVersion" && (
            <Button size="md" variant="prominent" onClick={() => onWatch()}>
              <PlayIcon aria-hidden className="fill-current" />
              Watch
            </Button>
          )}
        </header>
      </div>
      {notes}
      <Notice state={state} version={version} length={page?.length ?? ""} onRetry={onRetry} />
      {state === "loading" && (
        <p role="status" className="m-0 flex items-center justify-center gap-2.5 pbs-42 t-sub">
          <LoaderCircleIcon aria-hidden className="size-4 animate-spin" />
          Reading the recording…
        </p>
      )}
      {page && recording && (
        <Lists
          page={page}
          recording={recording}
          side={side}
          onSide={setSide}
          onWatch={onWatch}
          onMap={onMap}
        />
      )}
    </main>
  )
}

const info = (text: string) => (
  <Banner role="status" className="shrink-0" icon={<InfoIcon aria-hidden />}>
    {text}
  </Banner>
)

function Notice({
  state,
  version,
  length,
  onRetry,
}: {
  state: string
  version: string
  length: string
  onRetry: () => void
}) {
  if (state === "stopsEarly") {
    return info(recordingWords.stopsEarly(length))
  }
  if (state === "tooLong") {
    return info(recordingWords.tooLong(length))
  }
  if (state === "otherVersion") {
    return info(recordingWords.otherVersion(version))
  }
  if (state === "cannotBeRead") {
    return (
      <Banner role="status" className="shrink-0" icon={<TriangleAlertIcon aria-hidden />}>
        {recordingWords.cannotBeRead}
      </Banner>
    )
  }
  if (state === "missing") {
    return info("This version of the page can’t list the rounds and kills of a recording.")
  }
  if (state !== "notLoaded") {
    return null
  }
  return (
    <Banner role="alert" className="shrink-0 items-center" icon={<TriangleAlertIcon aria-hidden />}>
      <div className="flex items-center gap-3">
        <span className="flex-1">
          The rounds and kills of this recording didn’t load. Check your connection, then try again.
        </span>
        <Button onClick={onRetry}>Try Again</Button>
      </div>
    </Banner>
  )
}

/* Up and Down go through a list, Left and Right from one list to the other. The focus is on the button that chooses. */
function moveFocus(event: ReactKeyboardEvent<HTMLElement>): void {
  if (
    event.altKey ||
    event.ctrlKey ||
    event.metaKey ||
    !isHtmlElement(event.target) ||
    !event.target.matches("[data-choice]")
  ) {
    return
  }
  const list = event.currentTarget
  const choices = [...list.querySelectorAll<HTMLElement>("[data-choice]")]
  const step = { ArrowUp: -1, ArrowDown: 1 }[event.key]
  if (step !== undefined) {
    event.preventDefault()
    const next = choices[choices.indexOf(event.target) + step]
    next?.focus()
    next?.click()
    return
  }
  const side = { ArrowLeft: "rounds", ArrowRight: "kills" }[event.key]
  if (side === undefined || list.dataset.list === side) {
    return
  }
  const other = document.querySelector<HTMLElement>(`[data-list=${side}] [data-choice][tabindex="0"]`)
  if (!other) {
    return
  }
  event.preventDefault()
  other.focus()
}

/* The weapon has more to say than the names beside it, all the more in a narrow window. */
const weaponColumn = "flex-5 max-xl:flex-11"

const heading = (name: string) => (
  <h3 className="m-0 flex h-9 shrink-0 items-end px-2.5 pbe-1 t-label">{name}</h3>
)

function Lists({
  page,
  recording,
  side,
  onSide,
  onWatch,
  onMap,
}: {
  page: RecordingPage
  recording: OpenRecording
  side: Side
  onSide: (side: Side) => void
  onWatch: (time: number) => void
  onMap: () => void
}) {
  const [round, setRound] = useState<RoundChoice>(null)
  const { facts, map, reading } = recording
  // The moment stays when the player looks at the lists and comes back.
  const [clock] = useState(
    () =>
      new MapClock(
        facts?.parts[0]?.start ?? 0,
        facts?.parts.at(-1)?.end ?? 0,
        facts?.parts[0]?.rounds[0]?.start
      )
  )
  const [followed, setFollowed] = useState<number | null>(null)
  const [opened, setOpened] = useState<PlayerChoice>(null)
  const hasRounds = page.parts.some((part) => part.rounds.length > 0)
  const chosen = round && `${round.part} ${round.number}`
  const parts = round === null ? page.parts : page.parts.filter((part) => part.id === round.part)
  const ended =
    round &&
    page.parts.find((part) => part.id === round.part)?.rounds.find(({ number }) => number === round.number)
      ?.ended
  const show = (picked: Side) => {
    onSide(picked)
    setOpened(null)
    if (picked !== "map") {
      return
    }
    onMap()
    // The round that was chosen in the list, unless the map is in it already.
    const from = round && facts?.parts[round.part]?.rounds.find(({ number }) => number === round.number)
    if (from && (clock.time < from.start || clock.time >= from.until)) {
      clock.seek(from.start)
    }
  }
  const chooser = (
    <Segments
      label="Show"
      value={side}
      options={[
        { value: "kills", label: "Kills" },
        { value: "players", label: "Players" },
        { value: "map", label: "Map" },
      ]}
      onPick={show}
    />
  )
  if (side === "map" && facts) {
    return (
      <RecordingMap
        map={map}
        facts={facts}
        page={page}
        stopsEarly={reading.state === "stopsEarly"}
        clock={clock}
        followed={followed}
        chooser={chooser}
        onFollow={setFollowed}
        onRetry={onMap}
        onWatch={onWatch}
      />
    )
  }
  return (
    <div className="flex min-h-0 flex-1 gap-4">
      {hasRounds && <Rounds page={page} chosen={chosen} onChoose={setRound} onWatch={onWatch} />}
      <section
        aria-label={side === "kills" ? "Kills" : "Players"}
        className="flex min-w-0 flex-1 flex-col rounded-panel border border-border bg-card px-2.5 pbs-3"
      >
        <div className="flex shrink-0 items-center justify-between gap-3 ps-2.5 pe-1.5 pbe-3">
          <div className="flex min-w-0 items-baseline gap-2.5" aria-live="polite">
            <h2 className="m-0 truncate t-panel">
              {side === "players" ? "Players" : killsTitle(page, round)}
            </h2>
            {side === "kills" && ended && (
              <span className="shrink-0 text-control text-muted-foreground">{ended}</span>
            )}
          </div>
          {chooser}
        </div>
        {side === "players" ? (
          <Players
            parts={parts}
            severalMaps={page.parts.length > 1}
            opened={opened}
            onOpen={setOpened}
            onShowOnMap={(player) => {
              const there = facts?.parts[player.part]
              show("map")
              setFollowed(player.id)
              if (there && (clock.time < there.start || clock.time >= there.end)) {
                clock.seek(there.start)
              }
            }}
          />
        ) : (
          <Kills key={chosen} page={page} round={round} onWatch={onWatch} />
        )}
      </section>
    </div>
  )
}

const scoreColumn = "w-21 shrink-0 text-center xl:w-18"

function Rounds({
  page,
  chosen,
  onChoose,
  onWatch,
}: {
  page: RecordingPage
  chosen: string | null
  onChoose: (round: RoundChoice) => void
  onWatch: (time: number) => void
}) {
  const line = (round: PageRound | null) => {
    const id = round && `${round.part} ${round.number}`
    return (
      <li key={id ?? "all"} className={row} aria-current={id === chosen ? "true" : undefined}>
        <button
          type="button"
          data-choice=""
          className={cn(chooser, "gap-2.5")}
          tabIndex={id === chosen ? 0 : -1}
          aria-pressed={id === chosen}
          aria-label={round?.spoken ?? "All rounds"}
          onClick={() => onChoose(round)}
        >
          <span className="min-w-0 flex-1 truncate">
            <span className="font-semibold tabular-nums">{round?.number ?? "All rounds"}</span>
            {round && <span className="ps-2 text-xs text-tertiary max-xl:hidden">{round.why}</span>}
          </span>
          {round && (
            <>
              <span className={cn(scoreColumn, "tabular-nums")}>{round.score}</span>
              <span className="w-10 text-end text-xs whitespace-nowrap text-muted-foreground tabular-nums">
                {round.length}
              </span>
            </>
          )}
        </button>
        {features.jumpsInRecordings &&
          (round ? (
            <WatchHere
              from={`round ${round.number}`}
              chosen={id === chosen}
              onWatch={() => {
                onChoose(round)
                onWatch(round.start)
              }}
            />
          ) : (
            <span className="w-7" />
          ))}
      </li>
    )
  }
  return (
    <section
      aria-label="Rounds"
      className="flex w-82.5 shrink-0 flex-col overflow-hidden rounded-panel border border-border bg-card px-2.5 pbs-3.5 max-xl:w-67.5"
    >
      <div aria-hidden className={listLabels}>
        <span className={cn(chooserColumns, "gap-2.5")}>
          <span className="flex-1">Round</span>
          <span className={scoreColumn}>Allies – Axis</span>
          <span className="w-10 text-end">Length</span>
        </span>
        {features.jumpsInRecordings && <span className="w-7" />}
      </div>
      <div data-list="rounds" className="min-h-0 flex-1 overflow-y-auto pbe-2.5" onKeyDown={moveFocus}>
        <ul className="m-0 flex list-none flex-col p-0">
          {line(null)}
          {page.parts.flatMap((part) => [
            ...(page.parts.length > 1 ? [<li key={part.id}>{heading(part.mapName)}</li>] : []),
            ...part.rounds.map(line),
          ])}
        </ul>
      </div>
    </section>
  )
}

function Kills({
  page,
  round,
  onWatch,
}: {
  page: RecordingPage
  round: RoundChoice
  onWatch: (time: number) => void
}) {
  const [chosen, setChosen] = useState<PageKill | null>(null)
  const parts = killsIn(page, round)
  const first = parts.find((part) => part.kills.length > 0)?.kills[0]
  if (page.parts.every((part) => part.kills.length === 0)) {
    return (
      <p className="m-0 flex-1 pbs-30 text-center text-control text-muted-foreground">
        {recordingWords.nobodyKilled}
      </p>
    )
  }
  const time = page.length.length > 5 ? "w-13.5" : "w-11"
  return (
    <>
      <div aria-hidden className={listLabels}>
        <span className={cn(chooserColumns, "gap-3")}>
          <span className={cn(time, "shrink-0")}>Time</span>
          <span className="flex-4">Player</span>
          <span className={weaponColumn}>Weapon</span>
          <span className="flex-4">Killed</span>
        </span>
        {features.jumpsInRecordings && <span className="w-32.5 max-xl:w-7" />}
      </div>
      <div data-list="kills" className="min-h-0 flex-1 overflow-y-auto pbe-2.5" onKeyDown={moveFocus}>
        <ul className="m-0 flex list-none flex-col p-0">
          {parts.flatMap((part) => [
            ...(page.parts.length > 1 && round === null
              ? [<li key={part.id}>{heading(part.mapName)}</li>]
              : []),
            ...part.kills.map((kill, index) => (
              <li
                key={`${part.id} ${index}`}
                className={row}
                aria-current={kill === chosen ? "true" : undefined}
              >
                <button
                  type="button"
                  data-choice=""
                  className={cn(chooser, "gap-3")}
                  tabIndex={kill === (chosen ?? first) ? 0 : -1}
                  aria-pressed={kill === chosen}
                  aria-label={kill.spoken}
                  onClick={() => setChosen(kill)}
                >
                  <span className={cn(time, "shrink-0 whitespace-nowrap text-muted-foreground tabular-nums")}>
                    {kill.time}
                  </span>
                  <Who name={kill.player} className="font-semibold" />
                  <span className={cn(weaponColumn, "min-w-0 truncate")}>
                    {kill.weapon !== notRecorded && <bdi>{kill.weapon}</bdi>}
                    {kill.weaponMissing && (
                      <span className="text-tertiary">
                        {kill.weapon === notRecorded ? "" : " · "}
                        {notRecorded}
                      </span>
                    )}
                  </span>
                  <Who name={kill.killed} />
                </button>
                {features.jumpsInRecordings && (
                  <span className="flex w-32.5 justify-end max-xl:w-7">
                    {kill === chosen && (
                      <Button
                        size="sm"
                        className="z-1 max-xl:hidden"
                        aria-label={`Watch from ${kill.time}`}
                        onClick={() => onWatch(kill.start)}
                      >
                        Watch From Here
                      </Button>
                    )}
                    <WatchHere
                      from={kill.time}
                      chosen={kill === chosen}
                      className={kill === chosen ? "xl:hidden" : undefined}
                      onWatch={() => {
                        setChosen(kill)
                        onWatch(kill.start)
                      }}
                    />
                  </span>
                )}
              </li>
            )),
          ])}
        </ul>
      </div>
      {page.hasKillCams && (
        <p className="m-0 shrink-0 px-2.5 pbs-2 pbe-3.5 t-help">{recordingWords.killCams}</p>
      )}
    </>
  )
}

const Who = ({ name, className }: { name: string | null; className?: string }) => (
  <span className={cn("min-w-0 flex-4 truncate", className)}>
    {name === null ? "–" : <RecordedName name={name} />}
  </span>
)

/** A player on one map, whose numbers are open. */
type PlayerChoice = { readonly part: number; readonly id: number } | null

/** The team by shape as well as color. */
function TeamMark({ team, className }: { team: string | null; className?: string }) {
  return team !== null && <SideMark side={team === "Allies" ? "allies" : "axis"} className={className} />
}

function Players({
  parts,
  severalMaps,
  opened,
  onOpen,
  onShowOnMap,
}: {
  parts: ReadonlyArray<PagePart>
  severalMaps: boolean
  opened: PlayerChoice
  onOpen: (player: PlayerChoice) => void
  onShowOnMap: (player: NonNullable<PlayerChoice>) => void
}) {
  // The row to go back to.
  const [last, setLast] = useState<PlayerChoice>(null)
  const part = parts.find(({ id }) => id === opened?.part)
  const player = part?.teams.flatMap((team) => team.players).find(({ id }) => id === opened?.id)
  if (part && player) {
    return (
      <OnePlayer
        key={`${part.id} ${player.id}`}
        part={part}
        player={player}
        mapName={severalMaps ? part.mapName : null}
        onBack={() => onOpen(null)}
        onShowOnMap={() => onShowOnMap({ part: part.id, id: player.id })}
      />
    )
  }
  return (
    <div className="min-h-0 flex-1 overflow-y-auto">
      {parts.map((shown) => (
        <div key={shown.id} className="pbe-3.5">
          {severalMaps && (
            <h3 className="m-0 px-2.5 pbs-1.5 pbe-2.5 text-intro font-semibold">{shown.mapName}</h3>
          )}
          <PlayersTable
            part={shown}
            last={last?.part === shown.id ? last.id : null}
            onOpen={(id) => {
              setLast({ part: shown.id, id })
              onOpen({ part: shown.id, id })
            }}
          />
          <p className="m-0 px-2.5 pbs-2 t-help">{playersNote(shown, recordingWords.noScoreboard)}</p>
        </div>
      ))}
    </div>
  )
}

function PlayersTable({
  part,
  last,
  onOpen,
}: {
  part: PagePart
  last: number | null
  onOpen: (id: number) => void
}) {
  const wide = useWide()
  const columns = playerColumns(part)
  const line = (player: PagePlayer) => (
    <tr
      key={player.id}
      className="h-8.5 cursor-pointer hover:bg-hover hover:row-tones"
      onClick={() => onOpen(player.id)}
    >
      <th scope="row" className="rounded-s-well px-2.5 text-start font-semibold">
        <button
          type="button"
          autoFocus={player.id === last}
          className="flex h-7 w-full min-w-0 cursor-pointer items-center gap-3 rounded-well border-0 bg-transparent p-0 text-start font-semibold text-inherit outline-none focus-visible:outline-3 focus-visible:outline-ring/75 focus-visible:outline-solid"
        >
          <TeamMark team={player.team} />
          <span className="min-w-0 truncate">
            <RecordedName name={player.name} />
            {player.madeRecording && <span className="font-normal text-tertiary"> made this recording</span>}
          </span>
        </button>
      </th>
      {columns.map(({ title, value }) => {
        const number = value(player)
        return (
          <td key={title} className={cn("text-end tabular-nums", !number && "text-tertiary")}>
            {number ?? "–"}
          </td>
        )
      })}
      <td aria-hidden className="rounded-e-well pe-2.5">
        <ChevronRightIcon className="ms-auto size-3 text-tertiary" strokeWidth={2} />
      </td>
    </tr>
  )
  const group = ({ name, players }: PageTeam) => (
    <tbody key={name ?? "all"}>
      {name !== null && (
        <tr>
          <th scope="rowgroup" colSpan={columns.length + 2} className="px-2.5 pbs-2 pbe-1 text-start t-sec">
            {name}
          </th>
        </tr>
      )}
      {players.map(line)}
    </tbody>
  )
  return (
    <table className="w-full table-fixed border-separate border-spacing-0 text-control">
      <thead>
        <tr>
          <th scope="col" className="px-2.5 pbe-1.5 text-start t-label">
            Player
          </th>
          {columns.map(({ title, short }) => (
            <th
              key={title}
              scope="col"
              aria-label={title}
              className="w-22.5 pbe-1.5 text-end t-label max-xl:w-15"
            >
              {wide ? title : short}
            </th>
          ))}
          <td className="w-9" />
        </tr>
      </thead>
      {part.teams.map(group)}
    </table>
  )
}

function OnePlayer({
  part,
  player,
  mapName,
  onBack,
  onShowOnMap,
}: {
  part: PagePart
  player: PagePlayer
  mapName: string | null
  onBack: () => void
  onShowOnMap: () => void
}) {
  const { rounds, weapons } = player.numbers
  const most = weapons[0]?.kills ?? 1
  return (
    <div
      className="flex min-h-0 flex-1 flex-col gap-4 overflow-y-auto px-2.5 pbs-1.5 pbe-3.5 max-xl:gap-2.5"
      onKeyDown={(event) => {
        if (event.key !== "Escape") {
          return
        }
        // Back to the players, and not yet to the list of recordings.
        event.preventDefault()
        onBack()
      }}
    >
      <header className="flex shrink-0 items-center gap-2.5">
        <Button autoFocus className="gap-1 ps-2 pe-3" onClick={onBack}>
          <ChevronLeftIcon aria-hidden />
          Players
        </Button>
        <TeamMark team={player.team} className="ms-1.5" />
        <h3 className="m-0 min-w-0 truncate t-panel">
          <RecordedName name={player.name} />
        </h3>
        <span className="shrink-0 text-control text-muted-foreground">
          {[aboutPlayer(player), mapName].filter(Boolean).join(" · ")}
        </span>
        <Button className="ms-auto" onClick={onShowOnMap}>
          Show on the Map
        </Button>
      </header>
      <dl className="m-0 flex shrink-0">
        {playerFigures(player).map(([title, value]) => (
          <div key={title} className="flex grow basis-0 flex-col gap-1">
            <dt className="t-help">{title}</dt>
            <dd className="m-0 text-xl leading-interface font-bold whitespace-nowrap text-numeral tabular-nums max-xl:text-base">
              {value}
            </dd>
          </div>
        ))}
      </dl>
      {rounds.length > 0 && (
        <section aria-label="Round by round" className="shrink-0">
          <h4 className="m-0 pbe-1.5 t-sec">Round by round</h4>
          <ul className="m-0 grid list-none grid-cols-rounds gap-1 p-0">
            {rounds.map((round) => (
              <RoundCell key={round.number} round={round} />
            ))}
          </ul>
          <p className="m-0 pbs-1.5 t-help">{recordingWords.roundsNote}</p>
        </section>
      )}
      <div className="flex shrink-0 gap-7">
        <section aria-label="Kills by weapon" className="min-w-0 flex-1">
          <h4 className="m-0 pbe-1 t-sec">Kills by weapon</h4>
          <ul className="m-0 list-none p-0">
            {weapons.map(({ name, kills }) => (
              <li key={name} className="flex h-7.5 items-center gap-3 text-control">
                <span className="w-32.5 shrink-0 truncate max-xl:w-26">
                  <bdi>{name}</bdi>
                </span>
                <svg aria-hidden className="h-1.5 min-w-0 flex-1">
                  <rect width={`${(kills / most) * 100}%`} height="100%" rx="3" className="fill-primary" />
                </svg>
                <span className="w-6 text-end font-semibold tabular-nums">{kills}</span>
              </li>
            ))}
          </ul>
          <p className="m-0 pbs-1.5 t-help">{weaponsNote(player)}</p>
        </section>
        <section aria-label={shotsTitle(player)} className="min-w-0 flex-2">
          <h4 className="m-0 pbe-1 t-sec">{shotsTitle(player)}</h4>
          <p className="m-0 max-w-115 pbs-1 t-help">{shotsNote(player, part)}</p>
        </section>
      </div>
    </div>
  )
}

/** A square for each kill, a ring for one with a grenade; a number when there are too many to draw. */
function RoundCell({ round }: { round: PlayerRound }) {
  const { number, kills, grenadeKills, died } = round
  return (
    <li className="flex min-w-0 flex-col items-center gap-1.5 rounded-control bg-well pbs-2 pbe-2.25">
      <span className="sr-only">{spokenRound(round)}</span>
      <span aria-hidden className="t-label tabular-nums">
        {number}
      </span>
      {kills > 6 ? (
        <span
          aria-hidden
          className="flex h-4.75 items-end text-control leading-none font-bold text-numeral tabular-nums"
        >
          {kills}
        </span>
      ) : (
        <span
          aria-hidden
          className={cn("grid h-4.75 content-end gap-0.75", kills > 4 ? "grid-cols-3" : "grid-cols-2")}
        >
          {Array.from({ length: kills }, (_, index) => (
            <span
              key={index}
              className={cn(
                "size-2",
                index < kills - grenadeKills
                  ? "rounded-xs bg-primary"
                  : "rounded-full border-2 border-primary"
              )}
            />
          ))}
        </span>
      )}
      <span
        aria-hidden
        className={cn(
          "min-h-4 t-label font-medium",
          died === false ? "text-positive" : "text-muted-foreground"
        )}
      >
        {roundWord(round)}
      </span>
    </li>
  )
}
