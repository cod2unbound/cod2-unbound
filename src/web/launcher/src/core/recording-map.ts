import { mapName } from "./maps.ts"
import type { RecordingFacts } from "./recording-facts.ts"
import { groundAt, percent, placeRules } from "./recording-places.ts"
import type {
  GroundKind,
  HeatKind,
  HeatMap,
  PartPlaces,
  PlaceIndex,
  PlayerMark,
  Share,
  Side,
} from "./recording-places.ts"
import { isolated, plainName, recordingTime, spokenTime } from "./recording-text.ts"

// The map of a recording in words, and its time line. recording-places.ts knows who was where.

/** “0:09 ago”, “Dead”. Nothing for somebody who is on the map. */
export function presenceWord({ presence, since }: PlayerMark): string {
  if (presence === "seen") {
    return ""
  }
  if (presence === "dead") {
    return "Dead"
  }
  return presence === "lost" ? `${recordingTime(since)} ago` : "Not seen yet"
}

/** The same in the list of players, as a screen reader says it. */
export function spokenPresence(name: string, mark: PlayerMark, isUpstairs: boolean): string {
  const word =
    mark.presence === "lost" ? `last seen ${spokenTime(mark.since)} ago` : presenceWord(mark).toLowerCase()
  return [name, word === "" ? "on the map" : word, isUpstairs && mark.presence !== "dead" ? "upstairs" : ""]
    .filter((part) => part !== "")
    .join(", ")
}

export const sideName = (side: Side): string | null =>
  side === "allies" ? "Allies" : side === "axis" ? "Axis" : null

/** “4 alive”: those who can be seen and those who can't. */
export const aliveWord = (marks: ReadonlyArray<PlayerMark>): string =>
  `${marks.filter(({ presence }) => presence !== "dead").length} alive`

const isComplete = (share: Share): boolean => (percent(share) ?? 100) >= placeRules.complete

/** Under a side's name. Empty when nearly nothing of it is missing. */
export const shareWord = (share: Share): string =>
  isComplete(share) ? "" : `On the map ${percent(share)}% of the time`

/** What a map's words are about: who recorded, and how much of the time each side is there. */
export interface MapFacts {
  /** The name of the player who recorded, as it is shown. */
  readonly recorder: string | null
  readonly shares: ReadonlyMap<Side, Share>
  readonly players: number
}

export function mapFacts(index: PlaceIndex, names: ReadonlyMap<number, string>): MapFacts {
  const { recorder, stays } = index.part
  const sides = [...new Set(stays.map(({ side }) => side))]
  return {
    recorder: recorder === null ? null : isolated(plainName(names.get(recorder) ?? "Player")),
    shares: new Map(sides.map((side) => [side, index.share(side)])),
    players: index.everyone.length,
  }
}

const recorderOf = ({ recorder }: MapFacts): string => recorder ?? "the player who recorded"

/** Those of whom something is missing: one side, or “the others”. */
function missing({ shares }: MapFacts): string | null {
  const sides = [...shares].filter(([, share]) => !isComplete(share)).map(([side]) => side)
  const only = sides.length === 1 ? sideName(sides[0] ?? "none") : null
  return sides.length === 0 ? null : (only ?? "the others")
}

/** Under the list of players. */
export function footWord(facts: MapFacts, isNarrow: boolean): string {
  if (facts.players === 1) {
    return `Only ${recorderOf(facts)} is in this recording.`
  }
  const who = missing(facts)
  if (who === null) {
    return "Every living player is in this recording all the time."
  }
  return isNarrow
    ? `Hollow: last known place. The server sent ${who} only near ${recorderOf(facts)} or in sight.`
    : `The server sent ${who} only when they were near ${recorderOf(facts)} or in sight. A hollow dot is the last known place; a path breaks off where nothing was sent.`
}

/** What a heat map is of, as the page names it. */
export interface HeatWords {
  readonly kind: HeatKind
  /** The player's name, a side, or null for everyone. */
  readonly player: string | null
  readonly side: Side | null
  /** “13 rounds”, “round 7”; empty in a mode without rounds. */
  readonly rounds: string
}

export const roundsWord = (count: number, chosen: number | null): string =>
  chosen !== null ? `round ${chosen}` : count === 0 ? "" : `${count} round${count === 1 ? "" : "s"}`

/** Whether places may be missing from a heat map: it is drawn in dots then. The one who recorded was always there. */
export function isPartial({ player, side }: Pick<HeatWords, "player" | "side">, facts: MapFacts): boolean {
  if (player !== null && isolated(plainName(player)) === facts.recorder) {
    return false
  }
  return side === null ? missing(facts) !== null : !isComplete(facts.shares.get(side) ?? { seen: 0, all: 0 })
}

/** The two lines under a heat map: what it shows, and what it can't. */
export function heatWords(
  { kind, player, side, rounds }: HeatWords,
  { count, points }: Pick<HeatMap, "count" | "points">,
  facts: MapFacts
): readonly [string, string] {
  const one = player === null ? null : isolated(plainName(player))
  const who = one ?? (side === null ? null : sideName(side)) ?? "everyone"
  const Who = who === "everyone" ? "Everyone" : who
  const after = rounds === "" ? "" : `, ${rounds}`
  if (kind === "places") {
    if (isPartial({ player, side }, facts)) {
      return [
        `Where ${who} ${who === "Allies" || who === "Axis" ? "were" : "was"} seen${after}`,
        `A place without dots may only mean that ${recorderOf(facts)} wasn’t near.`,
      ]
    }
    return [
      `Where ${who} spent their time${after}`,
      (one === facts.recorder && one !== null) || who === "everyone"
        ? ""
        : `${Who} ${one ? "is" : "are"} in this recording all the time that ${recorderOf(facts)} lived.`,
    ]
  }
  const word = kind === "kills" ? "kill" : "death",
    some = one ?? "a player"
  const amount = `${count} ${word}${count === 1 ? "" : "s"}, ${points.length} with a place`
  const sign = kind === "kills" ? `a dot is where ${some} stood` : `a cross is where ${some} fell`
  const note =
    count === points.length
      ? ""
      : `A kill has a place only if the server was sending that player to ${recorderOf(facts)} just then.`
  return [`${Who} · ${amount} · ${sign}`, note]
}

/** Over the heat map of a side's places when much of its time is missing. Null when there is nothing to say. */
export function heatNote({ kind, side, player }: HeatWords, { shares }: MapFacts): string | null {
  const share = side === null ? undefined : shares.get(side),
    name = side === null ? null : sideName(side)
  if (kind !== "places" || player !== null || !share || isComplete(share) || name === null) {
    return null
  }
  return `This is ${percent(share)}% of ${name}’${name === "Axis" ? "s" : ""} time. The recording doesn’t hold the rest.`
}

export const mapWords = {
  reading: "Reading where everyone was…",
  noPicture:
    "This map isn’t on this computer, so there is no picture of it. Players, paths and kills are still shown.",
  noPlaces:
    "Where everyone was couldn’t be read from this recording. Its rounds, kills and players are all here.",
}

// ---- The time line -----------------------------------------------------------------------------------------

export interface Segment {
  readonly part: number
  readonly start: number
  readonly end: number
  /** “7”, “Toujane · 1”, “9, cut off”; empty between rounds and in a mode without them. */
  readonly label: string
  /** The round's number. Null for what lies between rounds. */
  readonly round: number | null
  readonly isCut: boolean
}

/** The whole recording, one piece after the other: rounds, and what lies between them. */
export function segments(
  facts: RecordingFacts,
  shown: ReadonlyArray<number>,
  stopsEarly: boolean
): ReadonlyArray<Segment> {
  const parts = shown.flatMap((id) => {
    const part = facts.parts[id]
    return part ? [{ id, part }] : []
  })
  return parts.flatMap(({ id, part }, place): Array<Segment> => {
    const name = parts.length > 1 ? mapName(part.map) : ""
    const plain = { part: id, round: null, isCut: false }
    if (part.rounds.length === 0) {
      return [{ ...plain, start: part.start, end: part.end, label: name }]
    }
    const result: Array<Segment> = []
    let at = part.start
    for (const [index, round] of part.rounds.entries()) {
      if (round.start > at) {
        result.push({ ...plain, start: at, end: round.start, label: "" })
      }
      const isCut =
        stopsEarly && place === parts.length - 1 && index === part.rounds.length - 1 && round.end === null
      const label = `${name !== "" && index === 0 ? `${name} · ` : ""}${round.number}${isCut ? ", cut off" : ""}`
      result.push({ part: id, start: round.start, end: round.until, label, round: round.number, isCut })
      at = round.until
    }
    if (at < part.end) {
      result.push({ ...plain, start: at, end: part.end, label: "" })
    }
    return result
  })
}

/** Where “Previous round” goes: to the start of this one, or, when that was just now, to the one before. */
export const previousRound = (pieces: ReadonlyArray<Segment>, time: number): number =>
  pieces.findLast(({ round, start }) => round !== null && start < time - 2000)?.start ?? pieces[0]?.start ?? 0

/** Null after the last one. */
export const nextRound = (pieces: ReadonlyArray<Segment>, time: number): number | null =>
  pieces.find(({ round, start }) => round !== null && start > time)?.start ?? null

export const speeds: ReadonlyArray<{ readonly value: number; readonly label: string }> = [
  { value: 0.5, label: "½×" },
  { value: 1, label: "1×" },
  { value: 2, label: "2×" },
  { value: 4, label: "4×" },
  { value: 8, label: "8×" },
]

/** The score before a round: “Allies 4 – 2 Axis”. Empty when the recording doesn't say. */
export function scoreBefore(facts: RecordingFacts, part: number, round: number): string {
  const rounds = facts.parts[part]?.rounds ?? []
  const index = rounds.findIndex(({ number }) => number === round)
  if (index < 0) {
    return ""
  }
  if (index === 0) {
    return round === 1 ? "Allies 0 – 0 Axis" : ""
  }
  const { allies, axis } = rounds[index - 1] ?? { allies: null, axis: null }
  return allies === null || axis === null ? "" : `Allies ${allies} – ${axis} Axis`
}

/** The moment as a screen reader says it, when it asks. */
export function spokenMoment(
  part: PartPlaces,
  marks: ReadonlyArray<PlayerMark>,
  time: number,
  round: number | null
): string {
  const sides = (["allies", "axis", "none"] as const).filter((side) =>
    marks.some((mark) => mark.side === side)
  )
  return [
    spokenTime(time),
    round === null ? "" : `round ${round}`,
    ...sides.map((side) =>
      [sideName(side), aliveWord(marks.filter((mark) => mark.side === side))].filter(Boolean).join(" ")
    ),
    part.marks.some(({ what, start, end }) => what === "bomb" && start <= time && time < end)
      ? "bomb planted"
      : "",
  ]
    .filter((word) => word !== "")
    .join(", ")
}

// ---- Its names ----------------------------------------------------------------------------------------------

/** A name that wants to stand at a mark. Lengths are points of the screen. */
export interface NameWish {
  readonly player: number
  /** The middle of the mark. */
  readonly x: number
  readonly y: number
  /** Half of the text's width. */
  readonly half: number
  /** Two for a player who was seen last: “0:09 ago” stands under the name. */
  readonly lines: number
  /** 0 is somebody the player follows or points at, 1 who recorded, 2 the living, 3 the last seen, 4 the dead. */
  readonly rank: number
}

/** How far a mark reaches from its middle, and what a name needs more before it comes back, so that none flickers. */
const markReach = 9,
  nameRoom = 4

/**
 * Which names are written, and whether each stands above its mark instead of below. A name that would cover another
 * one or a mark is left out; the list beside the map has them all. One that was there keeps its place while it fits.
 */
export function placeNames(
  wishes: ReadonlyArray<NameWish>,
  before: ReadonlyMap<number, boolean>
): ReadonlyMap<number, boolean> {
  const placed = new Map<number, boolean>()
  const boxes: Array<readonly [number, number, number, number]> = []
  for (const wish of wishes.toSorted((one, other) => one.rank - other.rank || one.player - other.player)) {
    const box = (isAbove: boolean): readonly [number, number, number, number] => {
      const height = 14 * wish.lines,
        top = isAbove ? wish.y - 14 - height : wish.y + 14
      return [wish.x - wish.half, top, wish.x + wish.half, top + height]
    }
    const last = before.get(wish.player)
    const fits = (isAbove: boolean): boolean => {
      const [left, top, right, bottom] = box(isAbove),
        room = last === isAbove ? 0 : nameRoom
      return (
        boxes.every(
          (taken) =>
            left - room >= taken[2] || right + room <= taken[0] || top >= taken[3] || bottom <= taken[1]
        ) &&
        wishes.every(
          ({ player, x, y }) =>
            player === wish.player ||
            left - room >= x + markReach ||
            right + room <= x - markReach ||
            top - room >= y + markReach ||
            bottom + room <= y - markReach
        )
      )
    }
    const first = last ?? false
    const isAbove = fits(first) ? first : fits(!first) ? !first : wish.rank === 0 ? first : null
    if (isAbove === null) {
      continue
    }
    placed.set(wish.player, isAbove)
    boxes.push(box(isAbove))
  }
  return placed
}

// ---- Its colors --------------------------------------------------------------------------------------------

/** 0xRRGGBB. The floors have the most light a dark screen needs to tell them from walls and holes; the players stand out from all of it. */
export interface MapTones {
  readonly outside: number
  readonly wall: number
  readonly ground: Readonly<Record<GroundKind, number>>
  readonly text: number
  readonly dim: number
  /** Around marks and names. */
  readonly halo: number
  readonly site: number
  readonly allies: number
  readonly axis: number
  /** Players in a mode without teams. */
  readonly none: number
  readonly bomb: number
  /** From little to much. */
  readonly heat: readonly [number, number, number, number]
}

export const mapTones: Readonly<Record<"dark" | "light", MapTones>> = {
  dark: {
    outside: 0x14_17_0f,
    wall: 0x1d_20_17,
    ground: {
      earth: 0x50_4c_3d,
      grass: 0x46_53_36,
      wood: 0x5b_46_34,
      stone: 0x5a_57_4c,
      sand: 0x61_58_40,
      snow: 0x66_6b_6d,
      metal: 0x4c_53_56,
      water: 0x2a_46_49,
    },
    text: 0xf3_ec_dc,
    dim: 0xa9_a2_8f,
    halo: 0x14_17_0f,
    site: 0xf3_ec_dc,
    allies: 0x5b_9b_f0,
    axis: 0xe0_80_3a,
    none: 0xcf_c6_b1,
    bomb: 0xe8_c4_78,
    heat: [0x6b_53_27, 0xa3_7c_37, 0xe2_bd_72, 0xff_f1_cf],
  },
  light: {
    outside: 0xdd_d3_bd,
    wall: 0xb5_aa_8c,
    ground: {
      earth: 0xf4_ed_dc,
      grass: 0xe2_e5_c8,
      wood: 0xee_d9_bd,
      stone: 0xe6_e2_d6,
      sand: 0xf3_e6_c2,
      snow: 0xff_ff_ff,
      metal: 0xdf_e3_e2,
      water: 0xc9_dd_e0,
    },
    text: 0x1f_1e_17,
    dim: 0x61_5e_51,
    halo: 0xfb_f7_ec,
    site: 0x26_25_1d,
    allies: 0x2a_5d_b0,
    axis: 0xb4_48_1a,
    none: 0x55_52_3f,
    bomb: 0x8a_5a_12,
    heat: [0xc9_b9_8a, 0xa3_87_3f, 0x6b_4a_12, 0x33_23_0a],
  },
}

const channels: ReadonlyArray<number> = [16, 8, 0]

/** What a cell of the plan looks like: its kind of ground, the higher the lighter. */
export function groundTone(value: number, theme: "dark" | "light"): number {
  const tones = mapTones[theme],
    ground = groundAt(value)
  if (ground === null) {
    return value === 1 ? tones.wall : tones.outside
  }
  const light = theme === "dark" ? 2400 + 45 * ground.level : 2790 + 11 * ground.level
  return channels.reduce(
    (tone, shift) =>
      tone |
      (Math.min(255, Math.floor((((tones.ground[ground.kind] >> shift) & 255) * light) / 3000)) << shift),
    0
  )
}

type HeatTone = { readonly tone: number; readonly cover: number }

/** The color of a strength in a heat map, from 1 to 255, and how much it covers, in 255ths. */
export function heatTone(strength: number, theme: "dark" | "light"): HeatTone {
  const { heat } = mapTones[theme]
  const step = Math.min(2, Math.floor((strength * 3) / 255)),
    rest = strength * 3 - step * 255
  const [from, to] = [heat[step] ?? 0, heat[step + 1] ?? 0]
  const tone = channels.reduce((mixed, shift) => {
    const [one, other] = [(from >> shift) & 255, (to >> shift) & 255]
    return mixed | ((one + Math.trunc(((other - one) * rest) / 255)) << shift)
  }, 0)
  return { tone, cover: 64 + Math.floor((strength * 153) / 255) }
}
