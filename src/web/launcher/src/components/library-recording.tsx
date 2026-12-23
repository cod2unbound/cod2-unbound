import { cn } from "cn"
import { ChevronLeftIcon, InfoIcon, LoaderCircleIcon, PlayIcon, TriangleAlertIcon } from "lucide-react"
import { useEffect, useState } from "react"
import type * as React from "react"

import { choiceRow, Segments } from "@/components/configs-parts"
import { FileName, MapScene, RecordedName } from "@/components/library-parts"
import { Banner, Empty } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { mapName } from "@/core/maps"
import type { RecordingHeader } from "@/core/recording-facts"
import { killsIn, killsTitle, notRecorded, recordingWords } from "@/core/recording-page"
import type { PageKill, PagePart, PagePlayer, PageRound, RecordingPage, RoundChoice } from "@/core/recording-page"
import { cleanName, recordingPlace } from "@/core/recording-text"
import { features } from "@/lib/features.ts"
import { stamp } from "@/lib/library"
import type { LibraryItem, OpenRecording } from "@/lib/library"
import { tabHash } from "@/lib/library-route"

/* The page of one recording: its rounds, kills and players. The words and figures come ready from core. */

type Side = "kills" | "players"

const backLink = "flex h-7 w-fit items-center gap-1 rounded-capsule px-1.5 text-control font-semibold text-link no-underline hover:underline"
/* The heads stand in the same columns as the rows: what the row's button holds, then the place of the play symbol. */
const listLabels = "t-label flex shrink-0 items-center border-x border-transparent px-2.5 pbe-2"
const chooserColumns = "flex min-w-0 flex-1 items-center"
const row = cn(choiceRow, "relative h-9 shrink-0 rounded-well px-2.5 text-control")
/** The small play symbol at the end of a row. Tab reaches the one of the chosen row. */
function WatchHere({ from, chosen, className, onWatch }: { from: string; chosen: boolean; className?: string; onWatch: () => void }) {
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
const chooser = "flex h-full min-w-0 flex-1 cursor-pointer items-center border-0 bg-transparent p-0 text-start text-inherit outline-none after:absolute after:inset-0 after:rounded-well focus-visible:after:outline-3 focus-visible:after:-outline-offset-2 focus-visible:after:outline-ring/75 focus-visible:after:outline-solid"

export function RecordingView({ name, known, header, recording, notes, menu, onWatch, onRetry }: {
  name: string
  /** Its row in the list. Null when the file is not there. */
  known: LibraryItem | null
  header: RecordingHeader | null
  recording: OpenRecording | null
  notes: React.ReactNode
  menu: React.ReactNode
  /** From the beginning, or from a time in the recording. */
  onWatch: (time?: number) => void
  onRetry: () => void
}) {
  useEffect(() => {
    const leave = (event: KeyboardEvent) => {
      if (event.key !== "Escape" || event.defaultPrevented || document.querySelector("[role=dialog], [role=alertdialog], [role=menu]")) return
      location.hash = tabHash("demos")
    }
    addEventListener("keydown", leave)
    return () => removeEventListener("keydown", leave)
  }, [])

  const back = <a href={tabHash("demos")} className={backLink}><ChevronLeftIcon aria-hidden className="size-3.5" strokeWidth={2} />Demos</a>
  if (!known)
    return (
      <main className="flex min-h-0 flex-1 flex-col px-6">
        <div className="ps-2">{back}</div>
        <Empty title="Recording not found" className="pbs-32">
          <p className="t-sub m-0 max-w-105">It isn’t in this browser under this name. It may have been renamed or deleted.</p>
        </Empty>
      </main>
    )

  const { state, version } = recording?.reading ?? { state: "loading", version: "" }
  const page = recording?.page ?? null
  const file = cleanName(name, 200)
  const map = page?.map ?? header?.map ?? known.mapHint
  // A recording that can't be read has only its file's name.
  const title = page?.title ?? (state === "cannotBeRead" ? null : header ? recordingPlace(header.map, header.mode) : known.mapHint && mapName(known.mapHint))
  return (
    <main aria-label={title ?? file} className="flex min-h-0 flex-1 flex-col gap-4 px-6 pbe-5">
      <div className="flex shrink-0 flex-col gap-2.5">
        <div className="ps-2">{back}</div>
        <header className="flex items-center gap-5 ps-3.5 pe-1">
          <MapScene map={map ?? name} className="h-22.5 w-30 rounded-banner" />
          <div className="flex min-w-0 flex-1 flex-col gap-1.5">
            <h1 className="t-page m-0 truncate"><bdi>{title ?? file}</bdi></h1>
            {page && (
              <p className="m-0 truncate text-sm">
                {page.server !== "" && <><RecordedName name={page.server} /><span className="text-muted-foreground"> · </span></>}
                <span className="text-muted-foreground">{page.facts}</span>
              </p>
            )}
            {state === "otherVersion" && <p className="m-0 truncate text-sm text-muted-foreground">version {version}</p>}
            <p className="t-sub m-0 truncate">
              {title !== null && <><FileName>{file}</FileName> · </>}
              {known.size} · file date {stamp(known.file.lastModified)}
            </p>
          </div>
          {menu}
          {state === "cannotBeRead" && <Button size="md" onClick={() => onWatch()}><PlayIcon aria-hidden className="fill-current" />Try to Watch</Button>}
          {state !== "cannotBeRead" && state !== "otherVersion" && (
            <Button size="md" variant="prominent" onClick={() => onWatch()}><PlayIcon aria-hidden className="fill-current" />Watch</Button>
          )}
        </header>
      </div>
      {notes}
      <Notice state={state} version={version} length={page?.length ?? ""} onRetry={onRetry} />
      {state === "loading" && (
        <p role="status" className="t-sub m-0 flex items-center justify-center gap-2.5 pbs-42">
          <LoaderCircleIcon aria-hidden className="size-4 animate-spin" />
          Reading the recording…
        </p>
      )}
      {page && <Lists page={page} onWatch={onWatch} />}
    </main>
  )
}

function Notice({ state, version, length, onRetry }: { state: string; version: string; length: string; onRetry: () => void }) {
  const info = (text: string) => <Banner role="status" className="shrink-0" icon={<InfoIcon aria-hidden />}>{text}</Banner>
  if (state === "stopsEarly") return info(recordingWords.stopsEarly(length))
  if (state === "tooLong") return info(recordingWords.tooLong(length))
  if (state === "otherVersion") return info(recordingWords.otherVersion(version))
  if (state === "cannotBeRead")
    return <Banner role="status" className="shrink-0" icon={<TriangleAlertIcon aria-hidden />}>{recordingWords.cannotBeRead}</Banner>
  if (state === "missing") return info("This version of the page can’t list the rounds and kills of a recording.")
  if (state !== "notLoaded") return null
  return (
    <Banner role="alert" className="shrink-0 items-center" icon={<TriangleAlertIcon aria-hidden />}>
      <div className="flex items-center gap-3">
        <span className="flex-1">The rounds and kills of this recording didn’t load. Check your connection, then try again.</span>
        <Button onClick={onRetry}>Try Again</Button>
      </div>
    </Banner>
  )
}

/* Up and Down go through a list, Left and Right from one list to the other. The focus is on the button that chooses. */
function moveFocus(event: React.KeyboardEvent<HTMLElement>): void {
  if (event.altKey || event.ctrlKey || event.metaKey || !(event.target instanceof HTMLElement) || !event.target.matches("[data-choice]")) return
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
  if (side === undefined || list.dataset.list === side) return
  const other = document.querySelector<HTMLElement>(`[data-list=${side}] [data-choice][tabindex="0"]`)
  if (!other) return
  event.preventDefault()
  other.focus()
}

/* The weapon has more to say than the names beside it, all the more in a narrow window. */
const weaponColumn = "flex-5 max-xl:flex-11"

const heading = (name: string) => <h3 className="t-label m-0 flex h-9 shrink-0 items-end px-2.5 pbe-1">{name}</h3>

function Lists({ page, onWatch }: { page: RecordingPage; onWatch: (time: number) => void }) {
  const [round, setRound] = useState<RoundChoice>(null)
  const [side, setSide] = useState<Side>("kills")
  const hasRounds = page.parts.some(part => part.rounds.length > 0)
  const chosen = round && `${round.part} ${round.number}`
  return (
    <div className="flex min-h-0 flex-1 gap-4">
      {hasRounds && <Rounds page={page} chosen={chosen} onChoose={setRound} onWatch={onWatch} />}
      <section aria-label={side === "kills" ? "Kills" : "Players"} className="flex min-w-0 flex-1 flex-col rounded-panel border border-border bg-card px-2.5 pbs-3">
        <div className="flex shrink-0 items-center justify-between gap-3 ps-2.5 pe-1.5 pbe-3">
          <h2 className="t-panel m-0 truncate" aria-live="polite">{side === "players" ? "Players" : killsTitle(page, round)}</h2>
          <Segments label="Show" value={side} options={[{ value: "kills", label: "Kills" }, { value: "players", label: "Players" }]} onPick={setSide} />
        </div>
        {side === "players"
          ? <Players parts={round === null ? page.parts : page.parts.filter(part => part.id === round.part)} severalMaps={page.parts.length > 1} />
          : <Kills key={chosen} page={page} round={round} onWatch={onWatch} />}
      </section>
    </div>
  )
}

function Rounds({ page, chosen, onChoose, onWatch }: { page: RecordingPage; chosen: string | null; onChoose: (round: RoundChoice) => void; onWatch: (time: number) => void }) {
  const line = (round: PageRound | null) => {
    const id = round && `${round.part} ${round.number}`
    return (
      <li key={id ?? "all"} className={row} aria-current={id === chosen ? "true" : undefined}>
        <button
          type="button" data-choice="" className={cn(chooser, "gap-2.5")} tabIndex={id === chosen ? 0 : -1}
          aria-pressed={id === chosen} aria-label={round?.spoken ?? "All rounds"} onClick={() => onChoose(round)}
        >
          <span className="flex-1 font-semibold whitespace-nowrap tabular-nums">{round?.number ?? "All rounds"}</span>
          {round && (
            <>
              <span className="w-21 text-center tabular-nums">{round.score}</span>
              <span className="w-10 text-end text-xs whitespace-nowrap text-muted-foreground tabular-nums">{round.length}</span>
            </>
          )}
        </button>
        {features.jumpsInRecordings && (round ? (
          <WatchHere from={`round ${round.number}`} chosen={id === chosen} onWatch={() => {
            onChoose(round)
            onWatch(round.start)
          }} />
        ) : <span className="w-7" />)}
      </li>
    )
  }
  return (
    <section aria-label="Rounds" className="flex w-82.5 shrink-0 flex-col overflow-hidden rounded-panel border border-border bg-card px-2.5 pbs-3.5 max-xl:w-67.5">
      <div aria-hidden className={listLabels}>
        <span className={cn(chooserColumns, "gap-2.5")}><span className="flex-1">Round</span><span className="w-21 text-center">Allies – Axis</span><span className="w-10 text-end">Length</span></span>
        {features.jumpsInRecordings && <span className="w-7" />}
      </div>
      <div data-list="rounds" className="min-h-0 flex-1 overflow-y-auto pbe-2.5" onKeyDown={moveFocus}>
        <ul className="m-0 flex list-none flex-col p-0">
          {line(null)}
          {page.parts.flatMap(part => [
            ...(page.parts.length > 1 ? [<li key={part.id}>{heading(part.mapName)}</li>] : []),
            ...part.rounds.map(line),
          ])}
        </ul>
      </div>
    </section>
  )
}

function Kills({ page, round, onWatch }: { page: RecordingPage; round: RoundChoice; onWatch: (time: number) => void }) {
  const [chosen, setChosen] = useState<PageKill | null>(null)
  const parts = killsIn(page, round)
  const first = parts.find(part => part.kills.length > 0)?.kills[0]
  if (page.parts.every(part => part.kills.length === 0))
    return <p className="m-0 flex-1 pbs-30 text-center text-control text-muted-foreground">{recordingWords.nobodyKilled}</p>
  const time = page.length.length > 5 ? "w-13.5" : "w-11"
  return (
    <>
      <div aria-hidden className={listLabels}>
        <span className={cn(chooserColumns, "gap-3")}><span className={cn(time, "shrink-0")}>Time</span><span className="flex-4">Player</span><span className={weaponColumn}>Weapon</span><span className="flex-4">Killed</span></span>
        {features.jumpsInRecordings && <span className="w-32.5 max-xl:w-7" />}
      </div>
      <div data-list="kills" className="min-h-0 flex-1 overflow-y-auto pbe-2.5" onKeyDown={moveFocus}>
        <ul className="m-0 flex list-none flex-col p-0">
          {parts.flatMap(part => [
            ...(page.parts.length > 1 && round === null ? [<li key={part.id}>{heading(part.mapName)}</li>] : []),
            ...part.kills.map((kill, index) => (
              <li key={`${part.id} ${index}`} className={row} aria-current={kill === chosen ? "true" : undefined}>
                <button
                  type="button" data-choice="" className={cn(chooser, "gap-3")} tabIndex={kill === (chosen ?? first) ? 0 : -1}
                  aria-pressed={kill === chosen} aria-label={kill.spoken} onClick={() => setChosen(kill)}
                >
                  <span className={cn(time, "shrink-0 whitespace-nowrap text-muted-foreground tabular-nums")}>{kill.time}</span>
                  <Who name={kill.player} className="font-semibold" />
                  <span className={cn(weaponColumn, "min-w-0 truncate")}>
                    {kill.weapon !== notRecorded && <bdi>{kill.weapon}</bdi>}
                    {kill.weaponMissing && (
                      <span className="text-tertiary">{kill.weapon === notRecorded ? "" : " · "}{notRecorded}</span>
                    )}
                  </span>
                  <Who name={kill.killed} />
                </button>
                {features.jumpsInRecordings && (
                  <span className="flex w-32.5 justify-end max-xl:w-7">
                    {kill === chosen && (
                      <Button size="sm" className="z-1 max-xl:hidden" aria-label={`Watch from ${kill.time}`} onClick={() => onWatch(kill.start)}>Watch From Here</Button>
                    )}
                    <WatchHere from={kill.time} chosen={kill === chosen} className={kill === chosen ? "xl:hidden" : undefined} onWatch={() => {
                      setChosen(kill)
                      onWatch(kill.start)
                    }} />
                  </span>
                )}
              </li>
            )),
          ])}
        </ul>
      </div>
      {page.hasKillCams && <p className="t-help m-0 shrink-0 px-2.5 pbs-2 pbe-3.5">{recordingWords.killCams}</p>}
    </>
  )
}

const Who = ({ name, className }: { name: string | null; className?: string }) => (
  <span className={cn("min-w-0 flex-4 truncate", className)}>{name === null ? "–" : <RecordedName name={name} />}</span>
)

function Players({ parts, severalMaps }: { parts: readonly PagePart[]; severalMaps: boolean }) {
  return (
    <div className="min-h-0 flex-1 overflow-y-auto">
      {parts.map(part => (
        <div key={part.id} className="pbe-3.5">
          {severalMaps && <h3 className="m-0 px-2.5 pbs-1.5 pbe-2.5 text-intro font-semibold">{part.mapName}</h3>}
          {part.teams.map((team, index) => (
            <table key={index} className="mbe-3.5 w-full table-fixed border-separate border-spacing-0 text-control">
              <thead>
                <tr>
                  <th scope="col" className="t-sec px-2.5 pbe-1.5 text-start">{team.name ?? <span className="sr-only">Player</span>}</th>
                  {part.hasScoreboard && ["Score", "Deaths"].map(label => <th key={label} scope="col" className="t-label w-20.5 pe-2.5 pbe-1.5 text-end">{label}</th>)}
                </tr>
              </thead>
              <tbody>{team.players.map((player, place) => <PlayerRow key={place} player={player} scores={part.hasScoreboard} />)}</tbody>
            </table>
          ))}
          <p className="t-help m-0 px-2.5">{part.hasScoreboard ? recordingWords.scoreboard : recordingWords.noScoreboard}</p>
        </div>
      ))}
    </div>
  )
}

function PlayerRow({ player, scores }: { player: PagePlayer; scores: boolean }) {
  return (
    <tr className="h-8.5 hover:bg-hover">
      <th scope="row" className="truncate rounded-s-well px-2.5 text-start font-semibold">
        <RecordedName name={player.name} />
        {player.madeRecording && <span className="font-normal text-tertiary">  made this recording</span>}
      </th>
      {scores && (
        <>
          <td className="pe-2.5 text-end tabular-nums">{player.score ?? "–"}</td>
          <td className="rounded-e-well pe-2.5 text-end text-muted-foreground tabular-nums">{player.deaths ?? "–"}</td>
        </>
      )}
    </tr>
  )
}
