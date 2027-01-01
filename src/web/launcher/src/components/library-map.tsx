import { isElement } from "@/lib/targets.ts"
import { lookup } from "../core/lookup.ts"
import { Popover } from "@base-ui/react/popover"
import { cn } from "cn"
import {
  EyeIcon,
  EyeOffIcon,
  FastForwardIcon,
  InfoIcon,
  KeyboardIcon,
  LoaderCircleIcon,
  MaximizeIcon,
  MinusIcon,
  PauseIcon,
  PlayIcon,
  PlusIcon,
  RewindIcon,
  SkipBackIcon,
  SkipForwardIcon,
} from "lucide-react"
import { useCallback, useEffect, useEffectEvent, useMemo, useRef, useState } from "react"
import type { PointerEvent as ReactPointerEvent, ReactNode } from "react"

import { choiceRow, PopUp, Segments } from "@/components/configs-parts"
import type { Option } from "@/components/configs-parts"
import { RecordedName, SideMark } from "@/components/library-parts"
import { Banner } from "@/components/parts"
import { Button } from "@/components/ui/button"
import type { RecordingFacts } from "@/core/recording-facts"
import {
  aliveWord,
  footWord,
  heatNote,
  heatWords,
  isPartial,
  mapFacts,
  mapWords,
  nextRound,
  presenceWord,
  previousRound,
  roundsWord,
  scoreBefore,
  segments,
  shareWord,
  sideName,
  speeds,
  spokenMoment,
  spokenPresence,
} from "@/core/recording-map"
import type { MapFacts, Segment } from "@/core/recording-map"
import type { RecordingPage } from "@/core/recording-page"
import { heatMap, isUpstairs, PlaceIndex, placeRules, sideAt } from "@/core/recording-places"
import type { HeatKind, HeatOf, MapPlan, PartPlaces, PlayerMark, Side } from "@/core/recording-places"
import { cleanName, nameRuns, plainName, recordingTime } from "@/core/recording-text"
import { features } from "@/lib/features.ts"
import type { OpenMap } from "@/lib/library"
import type { MapClock } from "@/lib/map-clock"
import {
  boundsOf,
  drawGround,
  drawHeat,
  drawMoment,
  groundPicture,
  moved,
  wholeMap,
  zoomed,
} from "@/lib/map-drawing"
import type { Drawing, Size, View } from "@/lib/map-drawing"
import { useLight } from "@/lib/use-light"
import { useStore } from "@/lib/use-store"
import { useWide } from "@/lib/use-wide"

/* The match of a recording seen from above: the map with everyone on it, its time line, and the players beside it.
   Who is where, and every word about it, comes from core; the pictures from lib/map-drawing. */

const sides: ReadonlyArray<Side> = ["allies", "axis", "none"]
const plate = "rounded-capsule border border-glass-stroke bg-glass backdrop-blur-glass"
const panel = "flex flex-col overflow-hidden rounded-panel border border-border bg-card"
const speedOptions = speeds.map(({ value, label }): Option => ({ value: String(value), label }))

interface MapProps {
  readonly facts: RecordingFacts
  readonly page: RecordingPage
  readonly stopsEarly: boolean
  readonly clock: MapClock
  /** The player the map stays with. */
  readonly followed: number | null
  readonly onFollow: (player: number | null) => void
  /** Kills, Players or Map. */
  readonly chooser: ReactNode
  readonly onWatch: (time: number) => void
}

export function RecordingMap({
  map,
  onRetry,
  ...props
}: MapProps & { map: OpenMap | null; onRetry: () => void }) {
  if (map?.state === "ready") {
    return <ReadyMap {...props} parts={map.parts} plans={map.plans} />
  }
  return (
    <div className="flex min-h-0 flex-1 gap-4 max-xl:gap-3">
      <section aria-label="Map" className={cn(panel, "min-w-0 flex-1 items-center justify-center")}>
        {map?.state === "failed" ? (
          <Banner role="alert" className="mx-6 items-center" icon={<InfoIcon aria-hidden />}>
            <div className="flex items-center gap-3">
              <span className="flex-1">{mapWords.noPlaces}</span>
              <Button onClick={onRetry}>Try Again</Button>
            </div>
          </Banner>
        ) : (
          <p role="status" className={cn(plate, "m-0 flex items-center gap-2.5 px-4.5 py-2.5 text-control")}>
            <LoaderCircleIcon aria-hidden className="size-4 animate-spin" />
            {mapWords.reading}
          </p>
        )}
      </section>
      <section
        aria-label="Players on the map"
        className={cn(panel, "w-75 shrink-0 px-2.5 pbs-3 max-xl:w-59")}
      >
        <div className="flex shrink-0 justify-end pe-1.5">{props.chooser}</div>
      </section>
    </div>
  )
}

/** What a heat map adds up. */
interface HeatChoice {
  readonly kind: HeatKind
  readonly of: HeatOf
  /** Of the part that is shown; null for all of its rounds. */
  readonly round: number | null
}

const isTyping = (target: EventTarget | null): boolean =>
  isElement(target) &&
  target.closest("input:not([type=range]), textarea, select, [role=menu], [role=dialog]") !== null
const isControl = (target: EventTarget | null): boolean =>
  isElement(target) && target.closest("button, a") !== null

function ReadyMap({
  facts,
  page,
  stopsEarly,
  clock,
  followed,
  onFollow,
  chooser,
  onWatch,
  parts,
  plans,
}: MapProps & {
  parts: ReadonlyArray<PartPlaces>
  plans: ReadonlyMap<number, MapPlan | null>
}) {
  const { time, isPlaying, speed } = useStore(clock)
  const isWide = useWide()
  const [hidden, setHidden] = useState<ReadonlySet<number>>(new Set())
  const [isUpper, setIsUpper] = useState(false)
  const [heat, setHeat] = useState<HeatChoice | null>(null)
  const shown = useMemo(() => page.parts.map(({ id }) => id), [page])
  const pieces = useMemo(() => segments(facts, shown, stopsEarly), [facts, shown, stopsEarly])
  // On the map a name has no colors of its own.
  const plain = useMemo(
    () => new Map(facts.players.map(({ id, name }) => [id, plainName(name) || "Player"])),
    [facts]
  )
  const names = useMemo(
    () =>
      new Map(
        facts.players.map(({ id, name }) => [id, nameRuns(name).length === 0 ? "Player" : cleanName(name)])
      ),
    [facts]
  )
  const part = shown.findLast((id) => (parts[id]?.start ?? Infinity) <= time) ?? shown[0] ?? 0
  const places = parts[part]
  const index = useMemo(() => (places ? new PlaceIndex(places) : null), [places])
  const about = useMapFacts(index, names)
  const plan = plans.get(part) ?? null
  useEffect(() => () => clock.pause(), [clock])
  // Nobody is in the first moments of a recording yet.
  useEffect(() => {
    const first = places?.stays.toSorted((one, other) => one.start - other.start)[0]
    if (first && clock.time < first.start) {
      clock.seek(first.start)
    }
  }, [clock, places])

  const [size, setSize] = useState<{ readonly step: "larger" | "smaller" | "whole"; readonly count: number }>(
    { step: "whole", count: 0 }
  )
  const resize = (next: "larger" | "smaller" | "whole") => {
    if (next === "whole") {
      onFollow(null)
    }
    setSize({ step: next, count: size.count + 1 })
  }
  const marks = index?.players(time) ?? []
  const inOrder = sides.flatMap((side) =>
    marks.filter((mark) => mark.side === side).map(({ player }) => player)
  )
  const jump = (to: number | null) => {
    if (to !== null) {
      clock.seek(to)
    }
  }
  const follow = (player: number | null) => {
    onFollow(player)
    if (player !== null && hidden.has(player)) {
      setHidden(new Set([...hidden].filter((id) => id !== player)))
    }
  }
  const changeSpeed = (by: number) =>
    clock.setSpeed(speeds[speeds.findIndex(({ value }) => value === speed) + by]?.value ?? speed)
  const step = useEffectEvent((event: KeyboardEvent) => {
    if (!places || !index) {
      return
    }
    if (event.defaultPrevented || event.altKey || event.ctrlKey || event.metaKey || isTyping(event.target)) {
      return
    }
    const run = lookup(
      {
        "0": () => resize("whole"),
        ...(heat === null && {
          " ": isControl(event.target) ? undefined : () => clock.toggle(),
          Enter: isControl(event.target) || !features.jumpsInRecordings ? undefined : () => onWatch(time),
          ArrowLeft: () => jump(event.shiftKey ? previousRound(pieces, time) : clock.time - 5000),
          ArrowRight: () => jump(event.shiftKey ? nextRound(pieces, time) : clock.time + 5000),
          ArrowUp: () =>
            follow(inOrder[followed === null ? inOrder.length - 1 : inOrder.indexOf(followed) - 1] ?? null),
          ArrowDown: () => follow(inOrder[followed === null ? 0 : inOrder.indexOf(followed) + 1] ?? null),
          "-": () => changeSpeed(-1),
          "+": () => changeSpeed(1),
          "=": () => changeSpeed(1),
        }),
      },
      event.key
    )
    if (!run) {
      return
    }
    event.preventDefault()
    run()
  })
  useEffect(() => {
    const press = (event: KeyboardEvent) => step(event)
    addEventListener("keydown", press)
    return () => removeEventListener("keydown", press)
  }, [])
  if (!places || !index) {
    return null
  }
  const roundIndex = index.roundAt(time)
  const round = facts.parts[part]?.rounds[roundIndex]?.number ?? null
  const showHeat = (on: boolean) => {
    clock.pause()
    setHeat(on ? { kind: "places", of: null, round: null } : null)
  }

  return (
    <div className="flex min-h-0 flex-1 gap-4 max-xl:gap-3">
      <section aria-label="Map" className={cn(panel, "min-w-0 flex-1")}>
        <div className="relative min-h-0 flex-1 overflow-hidden">
          <Stage
            clock={clock}
            index={index}
            names={plain}
            plan={plan}
            isUpper={isUpper && plan?.upstairs !== undefined && plan.upstairs !== null}
            hidden={hidden}
            followed={heat ? null : followed}
            heat={heat}
            about={about}
            size={size}
            onFollow={follow}
          />
          <div className="absolute start-5 inset-bs-5 flex items-center gap-2">
            <div className={cn(plate, "p-0.75")}>
              <Segments
                isPlain
                label="What the map shows"
                value={heat ? "heat" : "match"}
                options={[
                  { value: "match", label: "Match" },
                  { value: "heat", label: "Heat Map" },
                ]}
                onPick={(picked) => showHeat(picked === "heat")}
              />
            </div>
            {heat ? (
              <HeatRounds
                facts={facts}
                page={page}
                part={part}
                heat={heat}
                onPick={(to, chosen) => {
                  if (to !== part) {
                    clock.seek(parts[to]?.start ?? 0)
                  }
                  setHeat({ ...heat, of: to === part ? heat.of : null, round: chosen })
                }}
              />
            ) : (
              <Now facts={facts} page={page} part={part} round={round} isWide={isWide} />
            )}
          </div>
          {plan?.upstairs && (
            <div className={cn(plate, "absolute end-5 inset-bs-5 p-0.75")}>
              <Segments
                isPlain
                label="Floor"
                value={isUpper ? "upper" : "ground"}
                options={[
                  { value: "ground", label: "Ground" },
                  { value: "upper", label: "Upstairs" },
                ]}
                onPick={(picked) => setIsUpper(picked === "upper")}
              />
            </div>
          )}
          <div
            role="group"
            aria-label="Size of the map"
            className={cn(plate, "absolute end-5 inset-be-5 flex flex-col p-0.5")}
          >
            <Button
              variant="icon"
              size="icon"
              aria-label="Larger"
              title="Larger"
              onClick={() => resize("larger")}
            >
              <PlusIcon aria-hidden />
            </Button>
            <Button
              variant="icon"
              size="icon"
              aria-label="Smaller"
              title="Smaller"
              onClick={() => resize("smaller")}
            >
              <MinusIcon aria-hidden />
            </Button>
            <Button
              variant="icon"
              size="icon"
              aria-label="Whole map"
              title="Whole Map"
              onClick={() => resize("whole")}
            >
              <MaximizeIcon aria-hidden />
            </Button>
          </div>
          {!heat && <Feed index={index} page={page} part={part} time={time} />}
          <MapNote
            text={
              plans.has(part) && plan === null
                ? mapWords.noPicture
                : heat && about
                  ? heatNote(heatAbout(heat, index, names, facts, part), about)
                  : null
            }
          />
        </div>
        {heat ? (
          <Legend
            index={index}
            heat={heat}
            about={about}
            words={heatAbout(heat, index, names, facts, part)}
          />
        ) : (
          <div className="flex shrink-0 flex-col gap-1 border-bs border-separator px-5 py-2">
            <TimeLine
              pieces={pieces}
              parts={parts}
              clock={clock}
              time={time}
              said={spokenMoment(places, marks, time, round)}
            />
            <div className="flex h-9.5 items-center">
              <span className="flex-1 basis-0 text-control whitespace-nowrap tabular-nums">
                <b className="font-semibold">{recordingTime(time)}</b>
                <span className="text-tertiary"> / {recordingTime(clock.end)}</span>
              </span>
              <div role="group" aria-label="Playing" className="flex items-center gap-0.5">
                {round !== null || pieces.some((piece) => piece.round !== null) ? (
                  <Button
                    variant="icon"
                    size="icon"
                    aria-label="Previous round"
                    title="Previous Round"
                    onClick={() => jump(previousRound(pieces, time))}
                  >
                    <SkipBackIcon aria-hidden className="fill-current" />
                  </Button>
                ) : null}
                <Button
                  variant="icon"
                  className="px-2 text-foreground tabular-nums"
                  aria-label="5 seconds back"
                  onClick={() => jump(clock.time - 5000)}
                >
                  <RewindIcon aria-hidden className="fill-current" />5 s
                </Button>
                <Button
                  size="icon"
                  aria-label={isPlaying ? "Pause" : "Play"}
                  title={isPlaying ? "Pause" : "Play"}
                  onClick={() => clock.toggle()}
                >
                  {isPlaying ? (
                    <PauseIcon aria-hidden className="fill-current" />
                  ) : (
                    <PlayIcon aria-hidden className="fill-current" />
                  )}
                </Button>
                <Button
                  variant="icon"
                  className="px-2 text-foreground tabular-nums"
                  aria-label="5 seconds forward"
                  onClick={() => jump(clock.time + 5000)}
                >
                  5 s<FastForwardIcon aria-hidden className="fill-current" />
                </Button>
                {round !== null || pieces.some((piece) => piece.round !== null) ? (
                  <Button
                    variant="icon"
                    size="icon"
                    aria-label="Next round"
                    title="Next Round"
                    disabled={nextRound(pieces, time) === null}
                    onClick={() => jump(nextRound(pieces, time))}
                  >
                    <SkipForwardIcon aria-hidden className="fill-current" />
                  </Button>
                ) : null}
              </div>
              <div className="flex flex-1 basis-0 items-center justify-end gap-2">
                {isWide ? (
                  <Segments
                    label="Speed"
                    value={String(speed)}
                    options={speedOptions}
                    onPick={(picked) => clock.setSpeed(Number(picked))}
                  />
                ) : (
                  <PopUp
                    label="Speed"
                    value={String(speed)}
                    options={speedOptions}
                    onPick={(picked) => clock.setSpeed(Number(picked))}
                  />
                )}
                <Keys />
                {features.jumpsInRecordings && <Button onClick={() => onWatch(time)}>Watch From Here</Button>}
              </div>
            </div>
          </div>
        )}
      </section>
      <section
        aria-label="Players on the map"
        className={cn(panel, "w-75 shrink-0 px-2.5 pbs-3 pbe-2.5 max-xl:w-59")}
      >
        <div className="flex shrink-0 justify-end pe-1.5 pbe-2.5">{chooser}</div>
        {heat ? (
          <HeatSide index={index} names={names} about={about} heat={heat} onPick={setHeat} />
        ) : (
          <>
            <div className="min-h-0 flex-1 overflow-y-auto">
              {sides.map((side) => {
                const mine = marks.filter((mark) => mark.side === side),
                  word = shareWord(about?.shares.get(side) ?? { seen: 0, all: 0 })
                return (
                  mine.length > 0 && (
                    <div key={side} className="pbe-2">
                      <SideHead side={side} count={aliveWord(mine)} share={word} />
                      <ul className="m-0 list-none p-0">
                        {mine.map((mark) => (
                          <PlayerRow
                            key={mark.player}
                            mark={mark}
                            name={names.get(mark.player) ?? "Player"}
                            isFollowed={mark.player === followed}
                            isHidden={hidden.has(mark.player)}
                            isUpstairs={plan !== null && mark.at !== null && isUpstairs(plan, mark.at)}
                            onFollow={() => follow(mark.player === followed ? null : mark.player)}
                            onHide={() => {
                              if (mark.player === followed) {
                                onFollow(null)
                              }
                              setHidden(
                                new Set(
                                  hidden.has(mark.player)
                                    ? [...hidden].filter((id) => id !== mark.player)
                                    : [...hidden, mark.player]
                                )
                              )
                            }}
                          />
                        ))}
                      </ul>
                    </div>
                  )
                )
              })}
            </div>
            {about && <p className="t-help m-0 shrink-0 px-2.5 pbs-2 pbe-1">{footWord(about, !isWide)}</p>}
          </>
        )}
      </section>
    </div>
  )
}

/** How much of each side's time is on the map. An hour of a full server takes a moment to add up, so the map is there first. */
function useMapFacts(index: PlaceIndex | null, names: ReadonlyMap<number, string>): MapFacts | null {
  const [found, setFound] = useState<{ readonly index: PlaceIndex; readonly facts: MapFacts } | null>(null)
  useEffect(() => {
    if (!index) {
      return undefined
    }
    const timer = setTimeout(() => setFound({ index, facts: mapFacts(index, names) }), 0)
    return () => clearTimeout(timer)
  }, [index, names])
  return found?.index === index ? found.facts : null
}

const heatAbout = (
  { kind, of, round }: HeatChoice,
  index: PlaceIndex,
  names: ReadonlyMap<number, string>,
  facts: RecordingFacts,
  part: number
) => {
  const player = of !== null && "player" in of ? of.player : null
  return {
    kind,
    player: player === null ? null : (names.get(player) ?? "Player"),
    side:
      player !== null
        ? sideAt(index.part, player, index.part.end)
        : of !== null && "side" in of
          ? of.side
          : null,
    rounds: roundsWord(facts.parts[part]?.rounds.length ?? 0, round),
  }
}

// ---- The map itself ----------------------------------------------------------------------------------------

/** Follows at this many times the size of the whole map. */
const followZoom = 1.75

function Stage({
  clock,
  index,
  names,
  plan,
  isUpper,
  hidden,
  followed,
  heat,
  about,
  size: asked,
  onFollow,
}: {
  clock: MapClock
  index: PlaceIndex
  names: ReadonlyMap<number, string>
  plan: MapPlan | null
  isUpper: boolean
  hidden: ReadonlySet<number>
  followed: number | null
  heat: HeatChoice | null
  about: MapFacts | null
  size: { readonly step: "larger" | "smaller" | "whole"; readonly count: number }
  onFollow: (player: number | null) => void
}) {
  const theme = useLight() ? "light" : "dark"
  const ground = useRef<HTMLCanvasElement>(null)
  const marks = useRef<HTMLCanvasElement>(null)
  const view = useRef<View | null>(null)
  const drawing = useRef<Drawing>({ spots: [], names: new Map() })
  const [pointed, setPointed] = useState<number | null>(null)
  const [size, setSize] = useState<Size | null>(null)
  const picture = useMemo(() => plan && groundPicture(plan, theme, isUpper), [plan, theme, isUpper])
  const bounds = useMemo(() => boundsOf(index.part, plan), [index, plan])
  const whole = useMemo(() => size && wholeMap(bounds, size), [bounds, size])
  const added = useMemo(() => {
    if (!heat) {
      return null
    }
    const round = heat.round === null ? undefined : index.part.rounds[heat.round - 1]
    return heatMap(index.part, heat.kind, heat.of, round)
  }, [index, heat])
  const heatSide = heat?.of && "side" in heat.of ? heat.of.side : null
  const heatPlayer = heat?.of && "player" in heat.of ? heat.of.player : null
  const isDotted =
    heat?.kind === "places" &&
    about !== null &&
    isPartial(
      {
        player: heatPlayer === null ? null : (names.get(heatPlayer) ?? "Player"),
        side: heatPlayer === null ? heatSide : sideAt(index.part, heatPlayer, index.part.end),
      },
      about
    )

  useEffect(() => {
    const canvas = marks.current
    if (!canvas) {
      return undefined
    }
    const observer = new ResizeObserver(([entry]) => {
      if (entry) {
        setSize({ width: Math.round(entry.contentRect.width), height: Math.round(entry.contentRect.height) })
      }
    })
    observer.observe(canvas)
    return () => observer.disconnect()
  }, [])

  /** What the last drawing of the ground showed. It is drawn again only when that changes. */
  const drawn = useRef("")
  const pictureId = useRef<{ of: HTMLCanvasElement | null; id: number }>({ of: null, id: 0 })
  const draw = useCallback(() => {
    if (!size || !whole || size.width === 0 || size.height === 0) {
      return
    }
    const pixels = devicePixelRatio
    const contexts = [ground.current, marks.current].map((canvas) => {
      if (!canvas) {
        return null
      }
      const [width, height] = [Math.round(size.width * pixels), Math.round(size.height * pixels)]
      if (canvas.width !== width || canvas.height !== height) {
        canvas.width = width
        canvas.height = height
        drawn.current = ""
      }
      const context = canvas.getContext("2d")
      context?.setTransform(pixels, 0, 0, pixels, 0, 0)
      return context ?? null
    })
    const [below, above] = contexts
    if (!below || !above) {
      return
    }
    const time = Math.floor(clock.time)
    const at = followed === null ? null : (index.player(followed, time)?.at ?? null)
    view.current ??= whole
    if (at) {
      view.current = following(view.current, whole, size, at)
    }
    if (pictureId.current.of !== picture) {
      pictureId.current = { of: picture, id: pictureId.current.id + 1 }
    }
    const { x, y, scale } = view.current
    const now = [x, y, scale, theme, pictureId.current.id, size.width, size.height, pixels].join()
    if (drawn.current !== now) {
      drawGround(below, plan, picture, view.current, size, theme)
    }
    drawn.current = now
    if (heat && added) {
      drawHeat(above, added, heat.kind, isDotted, { index, time: index.part.end }, view.current, size, theme)
      drawing.current = { spots: [], names: new Map() }
    } else {
      drawing.current = drawMoment(
        above,
        { index, time, names, plan, isUpper, hidden, followed, pointed },
        view.current,
        size,
        theme,
        drawing.current.names
      )
    }
  }, [
    size,
    whole,
    clock,
    followed,
    index,
    picture,
    theme,
    plan,
    heat,
    added,
    isDotted,
    names,
    isUpper,
    hidden,
    pointed,
  ])
  const drawFrame = useEffectEvent(draw)
  // Another map or another size of the window starts with all of the map again.
  useEffect(() => {
    view.current = whole
  }, [whole])
  const resize = useEffectEvent((step: typeof asked.step) => {
    if (!whole || !size || !view.current) {
      return
    }
    view.current =
      step === "whole" ? whole : zoomed(view.current, step === "larger" ? 1.5 : 1 / 1.5, whole, size)
  })
  useEffect(() => {
    resize(asked.step)
  }, [asked])
  useEffect(() => draw(), [draw, asked])
  useEffect(() => clock.onFrame(() => drawFrame()), [clock])
  // A screen of another kind, or the window moved to one.
  useEffect(() => {
    const screen = matchMedia(`(resolution: ${devicePixelRatio}dppx)`)
    const again = () => drawFrame()
    screen.addEventListener("change", again)
    return () => screen.removeEventListener("change", again)
  }, [])

  // The wheel makes the map larger under the pointer. React's own listener could not keep the page from scrolling.
  useEffect(() => {
    const canvas = marks.current
    if (!canvas) {
      return undefined
    }
    const turn = (event: WheelEvent) => {
      if (!whole || !size || !view.current) {
        return
      }
      event.preventDefault()
      view.current = zoomed(
        view.current,
        Math.exp(-event.deltaY * (event.ctrlKey ? 0.01 : 0.002)),
        whole,
        size,
        { x: event.offsetX, y: event.offsetY }
      )
      drawFrame()
    }
    canvas.addEventListener("wheel", turn, { passive: false })
    return () => canvas.removeEventListener("wheel", turn)
  }, [whole, size])

  const under = ({ clientX, clientY, currentTarget }: ReactPointerEvent): number | null => {
    const box = currentTarget.getBoundingClientRect()
    return (
      drawing.current.spots
        .map(({ player, x, y }) => ({ player, away: Math.hypot(x - clientX + box.x, y - clientY + box.y) }))
        .filter(({ away }) => away < 18)
        .toSorted((one, other) => one.away - other.away)[0]?.player ?? null
    )
  }
  const drag = useRef<{ readonly x: number; readonly y: number; isMoving: boolean } | null>(null)
  return (
    <>
      <canvas ref={ground} aria-hidden className="absolute inset-0 size-full" />
      <canvas
        ref={marks}
        role="img"
        aria-label={
          heat ? "The map from above with a heat map" : "The map from above with the players of this moment"
        }
        className={cn("absolute inset-0 size-full touch-none", pointed !== null && "cursor-pointer")}
        onPointerDown={(event) => {
          if (event.button !== 0) {
            return
          }
          event.currentTarget.setPointerCapture(event.pointerId)
          drag.current = { x: event.clientX, y: event.clientY, isMoving: false }
        }}
        onPointerMove={(event) => {
          const from = drag.current
          if (!from) {
            setPointed(under(event))
          }
          if (!from || !view.current) {
            return
          }
          const [right, below] = [event.clientX - from.x, event.clientY - from.y]
          if (!from.isMoving && Math.hypot(right, below) < 4) {
            return
          }
          if (!from.isMoving && followed !== null) {
            onFollow(null)
          }
          drag.current = { x: event.clientX, y: event.clientY, isMoving: true }
          view.current = moved(view.current, right, below, bounds)
          draw()
        }}
        onPointerLeave={() => setPointed(null)}
        onPointerCancel={() => {
          drag.current = null
        }}
        onPointerUp={(event) => {
          const from = drag.current
          drag.current = null
          if (!from || from.isMoving) {
            return
          }
          const player = under(event)
          if (player !== null) {
            onFollow(player === followed ? null : player)
          }
        }}
      />
    </>
  )
}

const reduced = matchMedia("(prefers-reduced-motion: reduce)")

/** The view that keeps a player in its middle. With less motion it stays until the player comes near its edge. */
function following(view: View, whole: View, size: Size, [x, y]: readonly [number, number, number]): View {
  const scale = Math.max(view.scale, whole.scale * followZoom)
  const [right, below] = [Math.abs(x - view.x) * scale, Math.abs(y - view.y) * scale]
  if (reduced.matches && scale === view.scale && right < size.width * 0.35 && below < size.height * 0.35) {
    return view
  }
  return { x, y, scale }
}

// ---- Over the map ------------------------------------------------------------------------------------------

function Now({
  facts,
  page,
  part,
  round,
  isWide,
}: {
  facts: RecordingFacts
  page: RecordingPage
  part: number
  round: number | null
  isWide: boolean
}) {
  const place = page.parts.length > 1 ? (page.parts.find(({ id }) => id === part)?.mapName ?? "") : ""
  const score = round === null ? "" : scoreBefore(facts, part, round)
  const words = [
    round === null ? "" : `Round ${round}`,
    isWide ? score : score.replaceAll(/[^\d– ]/g, "").trim(),
  ].filter((word) => word !== "")
  const [first = "", ...rest] = place === "" ? words : [place, words.join(" · ")]
  if (first === "") {
    return null
  }
  return (
    <span className={cn(plate, "flex h-8.5 items-center gap-2 px-3.5 text-control whitespace-nowrap")}>
      <b className="font-semibold">{first}</b>
      {rest.join("") !== "" && <span className="text-muted-foreground tabular-nums">{rest.join(" · ")}</span>}
    </span>
  )
}

function HeatRounds({
  facts,
  page,
  part,
  heat,
  onPick,
}: {
  facts: RecordingFacts
  page: RecordingPage
  part: number
  heat: HeatChoice
  onPick: (part: number, round: number | null) => void
}) {
  const several = page.parts.length > 1
  const options = page.parts.flatMap(({ id, mapName }): ReadonlyArray<Option> => [
    { value: `${id}`, label: several ? mapName : "All rounds" },
    ...(facts.parts[id]?.rounds ?? []).map(({ number }, place) => ({
      value: `${id} ${place + 1}`,
      label: several ? `${mapName} · Round ${number}` : `Round ${number}`,
    })),
  ])
  if (options.length < 2) {
    return null
  }
  return (
    <PopUp
      label="Rounds"
      value={heat.round === null ? `${part}` : `${part} ${heat.round}`}
      options={options}
      className="h-8.5"
      onPick={(picked) => {
        const [to, round] = picked.split(" ").map(Number)
        onPick(to ?? 0, round ?? null)
      }}
    />
  )
}

function Feed({
  index,
  page,
  part,
  time,
}: {
  index: PlaceIndex
  page: RecordingPage
  part: number
  time: number
}) {
  const kills = page.parts.find(({ id }) => id === part)?.kills ?? []
  const recent = index.recent(time, placeRules.feed).slice(-3)
  if (recent.length === 0) {
    return null
  }
  return (
    <ul className="pointer-events-none absolute start-5 inset-be-4 m-0 flex list-none flex-col gap-0.75 p-0 text-xs">
      {recent.map((kill) => {
        const place = index.part.kills.indexOf(kill),
          words = kills[place]
        return (
          words && (
            <li
              key={place}
              className={cn(
                "flex items-center gap-1.75",
                time - kill.time > placeRules.killLine && "opacity-55"
              )}
            >
              {kill.attacker !== null && <SideMark side={sideAt(index.part, kill.attacker, kill.time)} />}
              {words.player !== null && (
                <b className="font-semibold">
                  <RecordedName name={words.player} />
                </b>
              )}
              <span className="text-muted-foreground">{words.weapon}</span>
              <SideMark side={sideAt(index.part, kill.victim, kill.time)} />
              {words.killed !== null && <RecordedName name={words.killed} />}
            </li>
          )
        )
      })}
    </ul>
  )
}

function MapNote({ text }: { text: string | null }) {
  return (
    text !== null && (
      <div role="status" className="pointer-events-none absolute inset-x-16 inset-be-3.5 flex justify-center">
        <p className="m-0 flex max-w-107.5 items-center gap-2.5 rounded-panel border border-glass-stroke bg-glass px-4 py-2.5 text-control leading-copy backdrop-blur-glass">
          <InfoIcon aria-hidden className="size-4.25 shrink-0 text-brand" />
          {text}
        </p>
      </div>
    )
  )
}

const keys: ReadonlyArray<readonly [string, string]> = [
  ["Space", "Play and pause"],
  ["Left, Right Arrow", "5 seconds back, forward"],
  ["Shift + the same", "Previous, next round"],
  ["Minus, Plus", "Slower, faster"],
  ["Up, Down Arrow", "Follow the previous, next player"],
  ["0", "Whole map"],
  ...(features.jumpsInRecordings ? [["Enter", "Watch From Here"] as const] : []),
]

function Keys() {
  return (
    <Popover.Root>
      <Popover.Trigger render={<Button variant="icon" size="icon-sm" aria-label="Keys" title="Keys" />}>
        <KeyboardIcon aria-hidden />
      </Popover.Trigger>
      <Popover.Portal>
        <Popover.Positioner className="isolate z-50 outline-none" side="top" align="end" sideOffset={12}>
          <Popover.Popup aria-label="Keys" className="glass rounded-panel px-4 py-3.5 text-xs outline-none">
            <h3 className="m-0 pbe-2.5 text-interface font-semibold text-heading">Keys</h3>
            <dl className="m-0 grid grid-cols-2 gap-x-3 gap-y-1.25">
              {keys.map(([key, what]) => (
                <div key={key} className="col-span-2 grid grid-cols-subgrid">
                  <dt className="font-semibold text-brand">{key}</dt>
                  <dd className="m-0">{what}</dd>
                </div>
              ))}
            </dl>
          </Popover.Popup>
        </Popover.Positioner>
      </Popover.Portal>
    </Popover.Root>
  )
}

// ---- The time line -----------------------------------------------------------------------------------------

const tickTone: Readonly<Record<Side, string>> = {
  allies: "fill-allies",
  axis: "fill-axis",
  none: "fill-tertiary",
}

const middle = (piece: Segment): number => (piece.start + piece.end) / 2

function TimeLine({
  pieces,
  parts,
  clock,
  time,
  said,
}: {
  pieces: ReadonlyArray<Segment>
  parts: ReadonlyArray<PartPlaces>
  clock: MapClock
  time: number
  said: string
}) {
  const { start, end } = clock,
    whole = Math.max(1, end - start)
  const at = (moment: number): string => `${((moment - start) / whole) * 100}%`
  const hasRounds = pieces.some(({ round }) => round !== null)
  // A number needs a fiftieth of the line. The one of this moment is always there, and its neighbors make room.

  const now = pieces.find((piece) => time >= piece.start && time < piece.end)
  const hasRoom = (piece: Segment): boolean =>
    piece === now ||
    ((piece.end - piece.start) / whole > 0.02 &&
      (!now || now.label === "" || Math.abs(middle(piece) - middle(now)) / whole > 0.025))
  // What doesn't change while the match plays is laid out once.
  const events = useMemo(
    () =>
      parts.flatMap((part, id) => [
        ...part.kills.map((kill, place) => ({
          key: `${id} ${place}`,
          time: kill.time,
          tone: tickTone[kill.attacker === null ? "none" : sideAt(part, kill.attacker, kill.time)],
          isBomb: false,
        })),
        ...part.planted.map((planted) => ({
          key: `${id} bomb ${planted}`,
          time: planted,
          tone: "",
          isBomb: true,
        })),
      ]),
    [parts]
  )
  return (
    <div className="relative h-10">
      <div className="absolute -inset-x-1.75 inset-y-0 flex">
        <input
          type="range"
          aria-label="Time"
          aria-valuetext={said}
          min={start}
          max={end}
          step={1}
          value={time}
          className="time-line peer m-0 h-full w-full cursor-pointer"
          onChange={(event) => clock.seek(event.target.valueAsNumber)}
        />
        <span
          aria-hidden
          className="pointer-events-none absolute inset-0 rounded-well peer-focus-visible:outline-3 peer-focus-visible:outline-ring/75 peer-focus-visible:outline-solid"
        />
      </div>
      <svg aria-hidden className="pointer-events-none absolute inset-0 size-full overflow-visible">
        {pieces.map((piece) => {
          const share = (piece.end - piece.start) / whole,
            done = Math.min(1, Math.max(0, (time - piece.start) / Math.max(1, piece.end - piece.start)))
          const isNow = piece === now,
            isBetween = hasRounds && piece.round === null
          return (
            <g key={piece.start}>
              {piece.label !== "" && hasRoom(piece) && (
                <text
                  x={at(middle(piece))}
                  y="10"
                  textAnchor="middle"
                  className={cn("t-label tabular-nums", isNow ? "fill-brand" : "fill-tertiary")}
                >
                  {piece.label}
                </text>
              )}
              <svg x={at(piece.start)} y="23" width={`${share * 100}%`} height="6">
                <line
                  x1={hasRounds ? 2 : 0}
                  x2="100%"
                  y1="3"
                  y2="3"
                  strokeWidth="6"
                  strokeDasharray={isBetween ? "2 6" : piece.isCut ? "5 3" : undefined}
                  className="stroke-track"
                />
                {!isBetween && (
                  <rect
                    x={hasRounds ? 2 : 0}
                    width={`${done * 100}%`}
                    height="6"
                    rx="2"
                    className="fill-primary"
                  />
                )}
              </svg>
            </g>
          )
        })}
        {events.map((event) =>
          event.isBomb ? (
            <svg key={event.key} x={at(event.time)} y="35" className="overflow-visible">
              <rect x="-2.5" y="-2.5" width="5" height="5" transform="rotate(45)" className="fill-brand" />
            </svg>
          ) : (
            <svg key={event.key} x={at(event.time)} y="14" className="overflow-visible">
              <rect
                x="-1"
                width="2"
                height="7"
                rx="1"
                className={cn(event.tone, event.time > time && "opacity-55")}
              />
            </svg>
          )
        )}
        <circle cx={at(time)} cy="26" r="7" className="fill-knob stroke-black/25" />
      </svg>
    </div>
  )
}

// ---- Beside the map ----------------------------------------------------------------------------------------

const SideHead = ({ side, count, share }: { side: Side; count: string; share: string }) => (
  <div className="px-2.5 pbs-1 pbe-1">
    <h3 className="m-0 flex items-baseline justify-between">
      <span className="t-sec">{sideName(side) ?? "Players"}</span>
      <span className="t-label tabular-nums">{count}</span>
    </h3>
    {share !== "" && <p className="m-0 pbs-0.5 text-xs text-caution">{share}</p>}
  </div>
)

const row = cn(choiceRow, "relative h-7.5 gap-2 rounded-well ps-2.5 pe-1 text-control")
const cover =
  "flex h-full min-w-0 flex-1 cursor-pointer items-center gap-2 border-0 bg-transparent p-0 text-start text-inherit outline-none after:absolute after:inset-0 after:rounded-well focus-visible:after:outline-3 focus-visible:after:-outline-offset-2 focus-visible:after:outline-ring/75 focus-visible:after:outline-solid"

function PlayerRow({
  mark,
  name,
  isFollowed,
  isHidden,
  isUpstairs: up,
  onFollow,
  onHide,
}: {
  mark: PlayerMark
  name: string
  isFollowed: boolean
  isHidden: boolean
  isUpstairs: boolean
  onFollow: () => void
  onHide: () => void
}) {
  const isDead = mark.presence === "dead"
  return (
    <li
      className={cn(row, (isDead || isHidden) && "text-tertiary")}
      aria-current={isFollowed ? "true" : undefined}
    >
      <button
        type="button"
        className={cover}
        aria-pressed={isFollowed}
        aria-label={spokenPresence(plainName(name), mark, up)}
        title={isFollowed ? "Stop Following" : "Follow"}
        onClick={onFollow}
      >
        <SideMark
          side={mark.side}
          isHollow={mark.presence === "lost" || mark.presence === "unseen"}
          className={isDead ? "opacity-45" : undefined}
        />
        <span className="min-w-0 flex-1 truncate font-semibold">
          <RecordedName name={name} />
        </span>
        <span className="shrink-0 text-xs text-tertiary tabular-nums">
          {isFollowed && presenceWord(mark) === "" ? "Following" : presenceWord(mark)}
        </span>
      </button>
      <Button
        variant="icon"
        size="icon-sm"
        className="z-1 size-6 text-tertiary"
        aria-label={`${isHidden ? "Show" : "Hide"} ${plainName(name)}`}
        title={isHidden ? "Show" : "Hide"}
        onClick={onHide}
      >
        {isHidden ? <EyeOffIcon aria-hidden /> : <EyeIcon aria-hidden />}
      </Button>
    </li>
  )
}

function HeatSide({
  index,
  names,
  about,
  heat,
  onPick,
}: {
  index: PlaceIndex
  names: ReadonlyMap<number, string>
  about: MapFacts | null
  heat: HeatChoice
  onPick: (heat: HeatChoice) => void
}) {
  const { part } = index
  const choice = (of: HeatOf, className: string, children: ReactNode) => {
    const isOn = JSON.stringify(of) === JSON.stringify(heat.of)
    return (
      <li key={JSON.stringify(of)} className={row} aria-current={isOn ? "true" : undefined}>
        <button
          type="button"
          className={cn(cover, className)}
          aria-pressed={isOn}
          onClick={() => onPick({ ...heat, of })}
        >
          {children}
        </button>
      </li>
    )
  }
  return (
    <>
      <div className="shrink-0 px-2.5 pbe-1.5">
        <h3 className="t-label m-0 pbe-1.5">Show</h3>
        <Segments
          label="What to add up"
          value={heat.kind}
          options={[
            { value: "places", label: "Places" },
            { value: "kills", label: "Kills" },
            { value: "deaths", label: "Deaths" },
          ]}
          onPick={(kind) => onPick({ ...heat, kind })}
        />
        <h3 className="t-label m-0 pbs-3">Of</h3>
      </div>
      <div className="min-h-0 flex-1 overflow-y-auto">
        <ul className="m-0 list-none p-0">{choice(null, "", "Everyone")}</ul>
        {sides.map((side) => {
          const mine = index.everyone.filter((player) => sideAt(part, player, part.end) === side),
            share = shareWord(about?.shares.get(side) ?? { seen: 0, all: 0 })
          return (
            mine.length > 0 && (
              <ul key={side} className="m-0 list-none p-0 pbs-1.5">
                {sideName(side) !== null && choice({ side }, "t-sec", sideName(side))}
                {share !== "" && <li className="px-2.5 pbe-1 text-xs text-caution">{share}</li>}
                {mine.map((player) =>
                  choice(
                    { player },
                    "font-semibold",
                    <>
                      <SideMark side={side} />
                      <span className="truncate">
                        <RecordedName name={names.get(player) ?? "Player"} />
                      </span>
                    </>
                  )
                )}
              </ul>
            )
          )
        })}
      </div>
    </>
  )
}

function Legend({
  index,
  heat,
  about,
  words,
}: {
  index: PlaceIndex
  heat: HeatChoice
  about: MapFacts | null
  words: Parameters<typeof heatWords>[0]
}) {
  const added = useMemo(
    () =>
      heatMap(
        index.part,
        heat.kind,
        heat.of,
        heat.round === null ? undefined : index.part.rounds[heat.round - 1]
      ),
    [index, heat]
  )
  const [shows, lacks] = about ? heatWords(words, added, about) : ["", ""]
  return (
    <div
      role="status"
      className="flex h-19 shrink-0 flex-col justify-center gap-1.5 border-bs border-separator px-5"
    >
      <p className="m-0 flex items-center gap-2.5 text-control">
        <span className="text-muted-foreground">Less</span>
        <span aria-hidden className="heat-ramp h-2.5 w-30 shrink-0 rounded-capsule" />
        <span className="text-muted-foreground">More</span>
        <span className="truncate ps-2.5">{shows}</span>
      </p>
      <p className="t-help m-0 truncate">{lacks}</p>
    </div>
  )
}
