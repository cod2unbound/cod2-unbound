import type { JsonValue } from "./json.ts"
import { isJsonArray, parseJson } from "./json.ts"
import { answered, reader, UnexpectedError } from "./recording-facts.ts"
import type { RecordedPart, RecordingAnswer } from "./recording-facts.ts"

// Where everyone was in a recording, for the map from above. The program that reads recordings answers with places four
// times a second (--places); here they are unpacked, and here is what the page may say about a moment, a stretch of
// time and a heat map. All of it counts in whole numbers, so every launcher comes to the same.

export type Point = readonly [number, number, number]
export type Side = "allies" | "axis" | "none"

/** One player's places, or one grenade's, in the order of time. The arrays go together. */
export interface Path {
  readonly times: Int32Array
  readonly x: Int16Array
  readonly y: Int16Array
  readonly z: Int16Array
  /** Where the player looks: 256 steps, 0 is east, 64 is north. */
  readonly looks: Uint8Array
  /** The side at each place. */
  readonly sides: ReadonlyArray<Side>
}

export interface Stay {
  readonly player: number
  readonly side: Side
  readonly start: number
  readonly end: number
}

export type MarkKind = "siteA" | "siteB" | "bomb" | "mark"

export interface ObjectiveMark {
  readonly start: number
  readonly end: number
  readonly what: MarkKind
  readonly at: Point
}

/** A kill of the recording's own list, with what is known of the two places. */
export interface PlacedKill {
  readonly time: number
  readonly victim: number
  readonly attacker: number | null
  readonly victimAt: Point | null
  readonly attackerAt: Point | null
}

export interface Span {
  readonly start: number
  readonly end: number
}

/** The places on one map of a recording. */
export interface PartPlaces {
  readonly start: number
  readonly end: number
  /** Who made the recording. */
  readonly recorder: number | null
  /** From the start of each round until the next one begins. Empty in a mode without rounds. */
  readonly rounds: ReadonlyArray<Span>
  readonly players: ReadonlyMap<number, Path>
  readonly stays: ReadonlyArray<Stay>
  readonly flights: ReadonlyArray<Path>
  readonly kills: ReadonlyArray<PlacedKill>
  readonly marks: ReadonlyArray<ObjectiveMark>
  readonly planted: ReadonlyArray<number>
  readonly killCams: ReadonlyArray<Span>
}

/** Two places belong together when they are at most `gap` apart in time, and no farther than a player or a grenade goes. */
export const placeRules = {
  gap: 750,
  held: 500,
  trail: 5000,
  killLine: 2000,
  feed: 5000,
  step: 500,
  cell: 32,
  complete: 99,
}

const digits = new Uint8Array(128).fill(64)
for (const [value, digit] of Array.from(
  "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
).entries()) {
  digits[digit.charCodeAt(0)] = value
}

/** Base64 as our programs write it. */
export function unpacked(text: string): Uint8Array {
  if (text.length % 4 !== 0) {
    throw new UnexpectedError()
  }
  const missing = text.endsWith("==") ? 2 : text.endsWith("=") ? 1 : 0
  const bytes = new Uint8Array((text.length / 4) * 3 - missing)
  let bits = 0,
    count = 0,
    at = 0
  for (let index = 0; index < text.length - missing; index++) {
    const value = digits[text.charCodeAt(index)] ?? 64
    if (value === 64) {
      throw new UnexpectedError()
    }
    bits = ((bits << 6) | value) & 0xff_ff_ff
    count += 6
    if (count < 8) {
      continue
    }
    count -= 8
    bytes[at++] = (bits >> count) & 255
  }
  return bytes
}

/** A track: from each place to the next the time and the three steps, seven bits a byte and folded, then the look. */
function track(text: string, start: number, end: number, side: Side): Path {
  const bytes = unpacked(text)
  const times: Array<number> = [],
    places: [Array<number>, Array<number>, Array<number>] = [[], [], []],
    looks: Array<number> = []
  let at = 0,
    time = start
  const from = [0, 0, 0]
  const number = (): number => {
    let value = 0
    for (let shift = 1, count = 0; count < 5; count++, shift *= 128) {
      const byte = bytes[at++]
      if (byte === undefined) {
        break
      }
      value += (byte & 127) * shift
      if (byte < 128) {
        return value % 2 === 1 ? -(value + 1) / 2 : value / 2
      }
    }
    throw new UnexpectedError()
  }
  while (at < bytes.length) {
    const step = number()
    time += step
    if (step < 0 || time > end) {
      throw new UnexpectedError()
    }
    times.push(time)
    for (const [axis, list] of places.entries()) {
      const value = (from[axis] ?? 0) + number()
      if (Math.abs(value) > 32_000) {
        throw new UnexpectedError()
      }
      from[axis] = value
      list.push(value)
    }
    const look = bytes[at++]
    if (look === undefined) {
      throw new UnexpectedError()
    }
    looks.push(look)
  }
  return {
    times: Int32Array.from(times),
    x: Int16Array.from(places[0]),
    y: Int16Array.from(places[1]),
    z: Int16Array.from(places[2]),
    looks: Uint8Array.from(looks),
    sides: times.map(() => side),
  }
}

const both = <List extends Int32Array | Int16Array | Uint8Array>(
  list: List,
  one: List,
  other: List
): List => {
  list.set(one)
  list.set(other, one.length)
  return list
}

/** The places of a player who was on both sides, one after the other. */
function joined(first: Path, second: Path): Path {
  if ((first.times.at(-1) ?? 0) > (second.times[0] ?? 0)) {
    throw new UnexpectedError()
  }

  const count = first.times.length + second.times.length
  return {
    times: both(new Int32Array(count), first.times, second.times),
    x: both(new Int16Array(count), first.x, second.x),
    y: both(new Int16Array(count), first.y, second.y),
    z: both(new Int16Array(count), first.z, second.z),
    looks: both(new Uint8Array(count), first.looks, second.looks),
    sides: [...first.sides, ...second.sides],
  }
}

const sideOf = (team: string | null): Side => (team === "allies" || team === "axis" ? team : "none")
const markKinds: ReadonlyArray<MarkKind> = ["siteA", "siteB", "bomb", "mark"]

/** One map's places beside what the list says about it. The two answers are about the same file, so they have to agree. */
function partPlaces(value: JsonValue, part: RecordedPart): PartPlaces {
  const found = reader(value)
  if (found.time("start") !== part.start) {
    throw new UnexpectedError()
  }
  const players = new Map<number, Path>()
  for (const item of found.list("tracks")) {
    const entry = reader(item)
    const player = entry.neededWhole("player"),
      before = players.get(player)
    const path = track(entry.neededText("places"), part.start, part.end, sideOf(entry.text("team")))
    players.set(player, before ? joined(before, path) : path)
  }
  const kills = found.list("kills")
  if (kills.length !== part.kills.length) {
    throw new UnexpectedError()
  }
  return {
    start: part.start,
    end: part.end,
    recorder: part.recorder,
    players,
    // The last moment of the recording belongs to its last round.
    rounds: part.rounds.map(({ start, until }) => ({ start, end: until === part.end ? until + 1 : until })),
    stays: found.list("stays").map((item) => {
      const stay = reader(item)
      return {
        player: stay.neededWhole("player"),
        side: sideOf(stay.text("team")),
        start: stay.time("start"),
        end: stay.time("end"),
      }
    }),
    flights: found.list("flights").map((item) => {
      if (typeof item !== "string") {
        throw new UnexpectedError()
      }
      return track(item, part.start, part.end, "none")
    }),
    kills: part.kills.map(({ time, victim, attacker }, index) => {
      const kill = reader(kills[index])
      return { time, victim, attacker, victimAt: kill.point("victim"), attackerAt: kill.point("attacker") }
    }),
    marks: found.list("objectives").map((item) => {
      const mark = reader(item)
      const kind = mark.neededText("what"),
        what = markKinds.find((name) => name === kind),
        at = mark.point("at")
      if (what === undefined || at === null) {
        throw new UnexpectedError()
      }
      return { start: mark.time("start"), end: mark.time("end"), what, at }
    }),
    planted: found.list("planted").map((time) => {
      if (typeof time !== "number" || !Number.isSafeInteger(time) || time < 0) {
        throw new UnexpectedError()
      }
      return time
    }),
    killCams: found.list("killCams").map((item) => {
      if (!isJsonArray(item) || item.length !== 2) {
        throw new UnexpectedError()
      }
      const [start, end] = item
      if (
        typeof start !== "number" ||
        typeof end !== "number" ||
        !Number.isSafeInteger(start) ||
        !Number.isSafeInteger(end)
      ) {
        throw new UnexpectedError()
      }
      return { start, end }
    }),
  }
}

/** The places of every map of the recording, in the order of its list. Null when there is no answer that fits. */
export const readPlaces = (
  answer: RecordingAnswer | null,
  parts: ReadonlyArray<RecordedPart>
): ReadonlyArray<PartPlaces> | null =>
  answered(answer, (value, _stopped, readable) => {
    const found = reader(value).list("parts")
    if (!readable || found.length !== parts.length) {
      return null
    }
    return found.map((item, index) => {
      const part = parts[index]
      if (!part) {
        throw new UnexpectedError()
      }
      return partPlaces(item, part)
    })
  })

// ---- A moment ----------------------------------------------------------------------------------------------

/** seen: the server was sending this player. lost: it wasn't; the last place is known. unseen: not seen in this round yet. */
export type Presence = "seen" | "lost" | "unseen" | "dead"

export interface PlayerMark {
  readonly player: number
  readonly side: Side
  readonly presence: Presence
  /** Null when no place is known. */
  readonly at: Point | null
  /** 4,096 steps around, 0 is east and 1,024 north. */
  readonly look: number
  /** Milliseconds since the last place, or since the death. */
  readonly since: number
}

/** The last entry whose time is not after `time`, or -1. */
export function lastAt(
  times: { readonly length: number; readonly [index: number]: number },
  time: number
): number {
  let low = 0,
    high = times.length
  while (low < high) {
    const middle = (low + high) >> 1
    if ((times[middle] ?? 0) <= time) {
      low = middle + 1
    } else {
      high = middle
    }
  }
  return low - 1
}

const placeAt = (path: Path, index: number): Point => [
  path.x[index] ?? 0,
  path.y[index] ?? 0,
  path.z[index] ?? 0,
]

/** Whether a player or a grenade went from one place to the next, and nothing is missing between them. */
export function linked(path: Path, index: number): boolean {
  if (index < 0 || index + 1 >= path.times.length) {
    return false
  }
  const apart = (path.times[index + 1] ?? 0) - (path.times[index] ?? 0)
  const [x, y] = placeAt(path, index),
    [nextX, nextY] = placeAt(path, index + 1)
  return apart <= placeRules.gap && (nextX - x) ** 2 + (nextY - y) ** 2 <= 4 * apart ** 2
}

type CameraPosition = { at: Point; look: number }

function between(path: Path, index: number, time: number): CameraPosition {
  const at = placeAt(path, index),
    look = (path.looks[index] ?? 0) * 16
  if (!linked(path, index)) {
    return { at, look }
  }
  const next = placeAt(path, index + 1),
    from = path.times[index] ?? 0
  const passed = time - from,
    whole = (path.times[index + 1] ?? 0) - from
  if (whole <= 0) {
    return { at, look }
  }
  const part = (one: number, other: number): number => one + Math.trunc(((other - one) * passed) / whole)
  // The short way around.
  const turn = (((path.looks[index + 1] ?? 0) * 16 - look + 6144) % 4096) - 2048
  return {
    at: [part(at[0], next[0]), part(at[1], next[1]), part(at[2], next[2])],
    look: (look + Math.trunc((turn * passed) / whole) + 4096) % 4096,
  }
}

/** What can be said about one map at any moment. */
export class PlaceIndex {
  readonly part: PartPlaces
  readonly #deaths = new Map<number, Array<PlacedKill>>()
  readonly #stays = new Map<number, Array<Stay>>()

  constructor(part: PartPlaces) {
    this.part = part
    for (const kill of part.kills) {
      entries(this.#deaths, kill.victim).push(kill)
    }
    for (const stay of part.stays) {
      entries(this.#stays, stay.player).push(stay)
    }
  }

  /** The players of the list, by number. */
  get everyone(): ReadonlyArray<number> {
    return [...this.#stays.keys()].toSorted((one, other) => one - other)
  }

  /** The round a moment lies in, or -1. */
  roundAt(time: number): number {
    return this.part.rounds.findLastIndex(({ start, end }) => start <= time && time < end)
  }

  /** What happened before this moment's round, or before its warm-up, says nothing about it. */
  #begun(time: number): number {
    const round = this.part.rounds[this.roundAt(time)]
    return round
      ? round.start
      : this.part.rounds.reduce(
          (begun, { end }) => (end <= time ? Math.max(begun, end) : begun),
          this.part.start
        )
  }

  /** Null while the player isn't in the match. */
  player(player: number, time: number, begun = this.#begun(time)): PlayerMark | null {
    const stay = this.#stays.get(player)?.findLast(({ start }) => start <= time)
    if (!stay || time > stay.end) {
      return null
    }
    const path = this.part.players.get(player),
      deaths = this.#deaths.get(player) ?? []
    let index = path ? lastAt(path.times, time) : -1
    if (path && (path.times[index] ?? -1) < begun) {
      index = -1
    }
    const seen = path && index >= 0 ? (path.times[index] ?? 0) : -1
    const death = deaths.findLast((kill) => kill.time <= time && kill.time >= begun)
    const mark = { player, side: stay.side }
    if (death && seen <= death.time) {
      return { ...mark, presence: "dead", at: death.victimAt, look: 0, since: time - death.time }
    }
    if (!path || index < 0) {
      return { ...mark, presence: "unseen", at: null, look: 0, since: 0 }
    }
    const { at, look } = between(path, index, time)
    const here = linked(path, index) || time - seen <= placeRules.held
    return { ...mark, presence: here ? "seen" : "lost", at, look, since: here ? 0 : time - seen }
  }

  players(time: number): ReadonlyArray<PlayerMark> {
    const begun = this.#begun(time)
    return this.everyone.flatMap((player) => this.player(player, time, begun) ?? [])
  }

  /** The way of the last seconds, up to where the player is now, in pieces: a new one after a place that is missing. */
  trail(player: number, time: number): ReadonlyArray<ReadonlyArray<Trailed>> {
    const path = this.part.players.get(player)
    const now = this.player(player, time)
    if (!path || now?.presence !== "seen" || now.at === null) {
      return []
    }
    return trailOf(path, time, Math.max(this.#begun(time), time - placeRules.trail), now.at)
  }

  /** The grenades in the air, each with its way so far. */
  flights(
    time: number
  ): ReadonlyArray<{ readonly at: Point; readonly way: ReadonlyArray<ReadonlyArray<Trailed>> }> {
    return this.part.flights.flatMap((path) => {
      const index = lastAt(path.times, time)
      if (index < 0) {
        return []
      }
      if (time - (path.times[index] ?? 0) > placeRules.gap && index + 1 === path.times.length) {
        return []
      }
      const { at } = between(path, index, time)
      return [{ at, way: trailOf(path, time, path.times[0] ?? 0, at) }]
    })
  }

  /** Bomb sites and the bomb. The last ones stay until the end of the recording. */
  marks(time: number): ReadonlyArray<ObjectiveMark> {
    return this.part.marks.filter(
      ({ start, end }) => start <= time && (time < end || (end === this.part.end && time <= end))
    )
  }

  /** The kills whose line is drawn, and those named in the corner, the newest last. */
  recent(time: number, within: number): ReadonlyArray<PlacedKill> {
    const begun = this.#begun(time)
    return this.part.kills.filter(
      (kill) => kill.time <= time && time - kill.time <= within && kill.time >= begun
    )
  }

  /**
   * How much of the time of this side's living players is on the map, counted while the player who recorded lived: that
   * player isn't counted. A server sends the rest of it only to those who watch somebody else.
   */
  share(side: Side, { start, end }: Span = this.part): Share {
    let seen = 0,
      all = 0
    const { recorder, rounds, killCams } = this.part
    const playing = this.everyone.filter((player) => player !== recorder)
    for (
      let time = start + ((placeRules.step - (start % placeRules.step)) % placeRules.step);
      time < end;
      time += placeRules.step
    ) {
      if (rounds.length > 0 && this.roundAt(time) < 0) {
        continue
      }
      if (killCams.some((cam) => cam.start <= time && time < cam.end)) {
        continue
      }
      const begun = this.#begun(time)
      if (recorder !== null && this.player(recorder, time, begun)?.presence !== "seen") {
        continue
      }
      for (const player of playing) {
        const mark = this.player(player, time, begun)
        if (mark === null || mark.side !== side || mark.presence === "dead") {
          continue
        }
        all++
        if (mark.presence === "seen") {
          seen++
        }
      }
    }
    return { seen, all }
  }
}

export interface Trailed {
  readonly at: Point
  /** How long ago. */
  readonly ago: number
}

function trailOf(path: Path, time: number, from: number, now: Point): ReadonlyArray<ReadonlyArray<Trailed>> {
  const pieces: Array<Array<Trailed>> = [[]]
  const last = lastAt(path.times, time)
  for (let index = lastAt(path.times, from - 1) + 1; index <= last; index++) {
    pieces.at(-1)?.push({ at: placeAt(path, index), ago: time - (path.times[index] ?? 0) })
    if (index < last && !linked(path, index)) {
      pieces.push([])
    }
  }
  pieces.at(-1)?.push({ at: now, ago: 0 })
  return pieces.filter(({ length }) => length > 1)
}

function entries<Value>(map: Map<number, Array<Value>>, key: number): Array<Value> {
  const known = map.get(key)
  if (known) {
    return known
  }
  const list: Array<Value> = []
  map.set(key, list)
  return list
}

export interface Share {
  readonly seen: number
  readonly all: number
}

/** In whole hundredths, never more than there is. Null when nobody was there to be seen. */
export const percent = ({ seen, all }: Share): number | null =>
  all === 0 ? null : Math.floor((seen * 100) / all)

// ---- A heat map --------------------------------------------------------------------------------------------

export type HeatKind = "places" | "kills" | "deaths"

/** Everyone, one side or one player. */
export type HeatOf = { readonly player: number } | { readonly side: Side } | null

export interface HeatMap {
  /** The west and the north edge of the first cell. Cells go east, then south. */
  readonly left: number
  readonly top: number
  readonly columns: number
  readonly rows: number
  /** 0 for a cell that isn't drawn, up to 255 for the busiest ones. */
  readonly strengths: Uint8Array
  /** Kills or deaths among them that have a place, and where. */
  readonly points: ReadonlyArray<Point>
  /** All of them. For places, how many there are. */
  readonly count: number
}

const spread = [1, 4, 6, 4, 1] as const

/** Counted in cells of 32 units, each spread over its neighbors; the busiest two hundredths count as one strength. */
export function heatMap(part: PartPlaces, kind: HeatKind, of: HeatOf, { start, end }: Span = part): HeatMap {
  const points: Array<Point> = []
  let count = 0
  const wanted = (player: number, side: Side): boolean =>
    of === null || ("player" in of ? of.player === player : of.side === side)
  if (kind === "places") {
    for (const [player, path] of part.players) {
      for (
        let index = lastAt(path.times, start - 1) + 1;
        index < path.times.length && (path.times[index] ?? 0) < end;
        index++
      ) {
        if (wanted(player, path.sides[index] ?? "none")) {
          points.push(placeAt(path, index))
        }
      }
    }
    count = points.length
  } else {
    for (const kill of part.kills) {
      const player = kind === "kills" ? kill.attacker : kill.victim
      if (
        kill.time < start ||
        kill.time >= end ||
        player === null ||
        (kind === "kills" && player === kill.victim)
      ) {
        continue
      }
      if (!wanted(player, sideAt(part, player, kill.time))) {
        continue
      }
      const at = kind === "kills" ? kill.attackerAt : kill.victimAt
      count++
      if (at) {
        points.push(at)
      }
    }
  }
  if (points.length === 0) {
    return { left: 0, top: 0, columns: 0, rows: 0, strengths: new Uint8Array(), points: [], count }
  }
  const cell = placeRules.cell
  let west = 32_767,
    east = -32_768,
    south = 32_767,
    north = -32_768
  for (const [x, y] of points) {
    west = Math.min(west, Math.floor(x / cell))
    east = Math.max(east, Math.floor(x / cell))
    south = Math.min(south, Math.floor(y / cell))
    north = Math.max(north, Math.floor(y / cell))
  }
  // Two cells more on each side, for what spreads there.
  west -= 2
  north += 2
  const columns = east - west + 3,
    rows = north - south + 3
  const counts = new Float64Array(columns * rows)
  for (const [x, y] of points) {
    const at = (north - Math.floor(y / cell)) * columns + Math.floor(x / cell) - west
    counts[at] = (counts[at] ?? 0) + 1
  }
  const across = spreadOver(counts, 1),
    values = spreadOver(across, columns)
  const sorted = values.filter((value) => value > 0).toSorted()
  const most = sorted[Math.floor(((sorted.length - 1) * 98) / 100)] ?? 1
  // Less than an eighth of that is left out: it would only be a haze.
  const strengths = Uint8Array.from(values, (value) =>
    value * 8 < most ? 0 : Math.min(255, Math.floor((value * 255) / most))
  )
  return {
    left: west * cell,
    top: (north + 1) * cell,
    columns,
    rows,
    strengths,
    points: kind === "places" ? [] : points,
    count,
  }
}

function spreadOver(values: Float64Array, step: number): Float64Array {
  const result = new Float64Array(values.length)
  for (const [index, value] of values.entries()) {
    if (value === 0) {
      continue
    }
    // The two empty cells at each edge keep this inside.
    for (const [place, weight] of spread.entries()) {
      const at = index + (place - 2) * step
      result[at] = (result[at] ?? 0) + value * weight
    }
  }
  return result
}

/** The side a player was on, or "none" when that isn't known. */
export function sideAt(part: PartPlaces, player: number, time: number): Side {
  return part.stays.findLast((stay) => stay.player === player && stay.start <= time)?.side ?? "none"
}

// ---- The ground --------------------------------------------------------------------------------------------

export type GroundKind = "earth" | "grass" | "wood" | "stone" | "sand" | "snow" | "metal" | "water"

/** The map from above: cells from the north-west corner, row by row. */
export interface MapPlan {
  readonly left: number
  readonly top: number
  /** One cell, in units of the game. */
  readonly unit: number
  readonly width: number
  readonly height: number
  readonly low: number
  readonly high: number
  /** 0 is outside, 1 a wall; the others name a kind and one of 31 heights. */
  readonly ground: Uint8Array
  /** The floors above another, or null. */
  readonly upstairs: Uint8Array | null
}

export const groundKinds: ReadonlyArray<GroundKind> = [
  "earth",
  "grass",
  "wood",
  "stone",
  "sand",
  "snow",
  "metal",
  "water",
]
export const planLevels = 31
/** The largest plan the program draws is 4,096 cells wide and high. */
const mostSide = 4096

/** Which kind of ground a cell is and how high, from 0 to 30; null for a wall and what is outside. */
export function groundAt(value: number): { readonly kind: GroundKind; readonly level: number } | null {
  const kind = groundKinds[Math.floor((value - 2) / planLevels)]
  return value < 2 || kind === undefined ? null : { kind, level: (value - 2) % planLevels }
}

function cells(text: string, count: number): Uint8Array {
  const pairs = unpacked(text),
    result = new Uint8Array(count)
  let at = 0
  for (let index = 0; index + 1 < pairs.length; index += 2) {
    const length = (pairs[index] ?? 0) + 1,
      value = pairs[index + 1] ?? 0
    if (at + length > count || value >= 2 + groundKinds.length * planLevels) {
      throw new UnexpectedError()
    }
    result.fill(value, at, at + length)
    at += length
  }
  if (at !== count || pairs.length % 2 !== 0) {
    throw new UnexpectedError()
  }
  return result
}

/** The drawing of a map, from the program that draws it (tools/mapplan). Null when there is none. */
export function readPlan(answer: RecordingAnswer | null): MapPlan | null {
  if (answer === null || answer.status !== 0) {
    return null
  }
  try {
    const plan = reader(parseJson(answer.output))
    const [width, height, unit, low, high] = [
      plan.neededWhole("width"),
      plan.neededWhole("height"),
      plan.neededWhole("unit"),
      plan.neededWhole("low"),
      plan.neededWhole("high"),
    ]
    if (
      plan.neededWhole("format") !== 1 ||
      plan.neededWhole("levels") !== planLevels ||
      plan.list("kinds").join() !== groundKinds.join()
    ) {
      return null
    }
    const [left, top] = [plan.neededWhole("left"), plan.neededWhole("top")]
    if (
      width < 1 ||
      height < 1 ||
      width > mostSide ||
      height > mostSide ||
      unit < 1 ||
      unit > 1024 ||
      low >= high
    ) {
      return null
    }
    if ([left, top, low, high].some((value) => Math.abs(value) > 1_000_000)) {
      return null
    }
    const upstairs = plan.text("upstairs")
    return {
      left,
      top,
      unit,
      width,
      height,
      low,
      high,
      ground: cells(plan.neededText("ground"), width * height),
      upstairs: upstairs === null ? null : cells(upstairs, width * height),
    }
  } catch (error) {
    if (error instanceof UnexpectedError || error instanceof SyntaxError) {
      return null
    }
    throw error
  }
}

/** Whether somebody at this place is on an upper floor: nearer to it than to the ground below. */
export function isUpstairs(plan: MapPlan, [x, y, z]: Point): boolean {
  if (plan.upstairs === null) {
    return false
  }
  const column = Math.floor((x - plan.left) / plan.unit),
    row = Math.floor((plan.top - y) / plan.unit)
  if (column < 0 || row < 0 || column >= plan.width || row >= plan.height) {
    return false
  }
  const [above, below] = [plan.upstairs, plan.ground].map((floor) =>
    groundAt(floor[row * plan.width + column] ?? 0)
  )
  if (!above) {
    return false
  }
  if (!below) {
    return true
  }
  const middle = (above.level + below.level) * (plan.high - plan.low)
  // Both sides times twice the number of steps, to stay with whole numbers.
  return (z - plan.low) * 2 * (planLevels - 1) > middle
}
