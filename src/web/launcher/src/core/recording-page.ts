import type { JsonValue } from "./json.ts"
import { isObject } from "./json.ts"
import { mapName } from "./maps.ts"
import type { RecordedKill, RecordedPart, RecordedRound, RecordingFacts } from "./recording-facts.ts"
import { countPlayers } from "./recording-statistics.ts"
import type { PlayerNumbers } from "./recording-statistics.ts"
import {
  cleanName,
  nameRuns,
  plainName,
  recordingPlace,
  recordingTime,
  spokenTime,
} from "./recording-text.ts"

// One recording as its page shows it: rounds, kills and players, in words. The page only lays it out.

export interface PageRound {
  readonly part: number
  readonly number: number
  readonly score: string
  readonly length: string
  readonly spoken: string
  /** Where watching it begins. */
  readonly start: number
  /** Why it ended, in the list: “Bomb exploded”. Empty when it isn't known. */
  readonly why: string
  /** The same in words: “Axis won · bomb exploded”. */
  readonly ended: string
}

export interface PageKill {
  readonly part: number
  readonly round: number | null
  readonly time: string
  /** Null for the world, shown as an en dash. */
  readonly player: string | null
  readonly weapon: string
  /** The kill itself is known but not what it was made with. */
  readonly weaponMissing: boolean
  readonly killed: string | null
  readonly spoken: string
  /** Two seconds before it. */
  readonly start: number
}

export interface PagePlayer {
  /** The number in the recording. */
  readonly id: number
  readonly name: string
  readonly madeRecording: boolean
  /** “Allies” or “Axis”; null without teams. */
  readonly team: string | null
  /** From the last scoreboard. */
  readonly score: number | null
  readonly numbers: PlayerNumbers
}

export interface PageTeam {
  readonly name: string | null
  readonly players: ReadonlyArray<PagePlayer>
}

export interface PagePart {
  /** The place among the recording's maps. */
  readonly id: number
  readonly mapName: string
  readonly rounds: ReadonlyArray<PageRound>
  readonly kills: ReadonlyArray<PageKill>
  readonly teams: ReadonlyArray<PageTeam>
  readonly hasScoreboard: boolean
  readonly hasKillCams: boolean
  /** The name of the player who made the recording. */
  readonly recorder: string | null
}

export interface RecordingPage {
  /** The first map, for its picture. */
  readonly map: string
  readonly title: string
  /** With its color codes; empty when the server gave none. */
  readonly server: string
  /** “Original 1.3 · 10 players · 21:30”, with “2 maps” before the players when there are. */
  readonly facts: string
  /** Where the list ends. */
  readonly length: string
  readonly parts: ReadonlyArray<PagePart>
  readonly hasKillCams: boolean
}

export type RoundChoice = Pick<PageRound, "part" | "number"> | null

export const notRecorded = "Weapon not recorded"

export const recordingWords = {
  killCams: "Kills during this player’s kill cams may be missing.",
  nobodyKilled: "Nobody was killed in this recording.",
  noScoreboard: "This recording has no scoreboard: the server sends one only when someone looks at it.",
  roundsNote:
    "A square is a kill, a ring a kill with a grenade. The word below says how the round ended for this player.",
  cannotBeRead:
    "This recording couldn’t be read, so there is nothing to show about it. It may be damaged. " +
    "You can still try to watch it; the game goes back to its menu if it can’t.",
  stopsEarly: (length: string): string =>
    `This recording stops early, at ${length}. Everything before that is here and can be watched.`,
  tooLong: (length: string): string =>
    `This recording is too long to list in full. The list ends at ${length}; you can watch all of it.`,
  otherVersion: (version: string): string =>
    `This recording was made with version ${version} of the game. CoD2 Unbound plays recordings made with 1.3 and with CoD2x.`,
}

/** The game's own English names by weapon file, from WeaponNames.json. */
export type WeaponNames = ReadonlyMap<string, string>

export const weaponNames = (data: JsonValue): WeaponNames =>
  new Map(
    isObject(data)
      ? Object.entries(data).filter((entry): entry is [string, string] => typeof entry[1] === "string")
      : []
  )

/** A weapon the list doesn't know, a mod's, shows its file name without _mp. */
export function weaponName(names: WeaponNames, file: string): string {
  const plain = plainName(file)
  return names.get(file.toLowerCase()) ?? (plain.length > 3 ? plain.replace(/_mp$/i, "") : plain)
}

type NameOf = (id: number) => string | null

/** `whole` is false when the recording goes on after the end of the list. */
export function recordingPage(facts: RecordingFacts, weapons: WeaponNames, whole = true): RecordingPage {
  // A name that cannot be shown still stands for somebody.
  const names = new Map(
    facts.players
      .toReversed()
      .map((player) => [player.id, nameRuns(player.name).length === 0 ? "Player" : cleanName(player.name)])
  )
  const nameOf: NameOf = (id) => names.get(id) ?? null

  // A map change as the recording stops leaves a part with nothing in it.
  const all = facts.parts.map((part, id) => ({ id, part }))
  const filled = all.filter(
    ({ part }) => part.end > part.start || part.kills.length > 0 || part.rounds.length > 0
  )
  const shown = filled.length === 0 ? all.slice(0, 1) : filled
  const playing = new Set<number>()
  const parts = shown.map(({ id, part }): PagePart => {
    const sides = teamsOf(part, shown.length === 1 ? facts : null, nameOf, weapons)
    for (const player of sides.playing) {
      playing.add(player)
    }
    const listEnds = (place: number): boolean =>
      !whole && id === facts.parts.length - 1 && place === part.rounds.length - 1
    return {
      id,
      mapName: mapName(part.map),
      rounds: part.rounds.map((round, place) => pageRound(round, part, id, listEnds(place))),
      kills: part.kills.map((kill) => pageKill(kill, part, id, nameOf, weapons)),
      teams: sides.teams,
      hasScoreboard: (part.scoreboard ?? []).length > 0,
      hasKillCams: part.killCams > 0,
      recorder: part.recorder === null ? null : nameOf(part.recorder),
    }
  })
  const first = shown[0].part
  const version = cleanName(facts.version, 16)
  const length = recordingTime(facts.length)
  return {
    map: first.map,
    title: recordingPlace(first.map, first.mode),
    server: nameRuns(first.server).length === 0 ? "" : cleanName(first.server),
    facts: [
      facts.edition === "cod2x" ? "CoD2x" : `Original ${version}`.trim(),
      ...(parts.length > 1 ? [`${parts.length} maps`] : []),
      `${playing.size} player${playing.size === 1 ? "" : "s"}`,
      ...(whole ? [length] : []),
    ].join(" · "),
    length,
    parts,
    hasKillCams: facts.parts.some((part) => part.killCams > 0),
  }
}

function pageRound(round: RecordedRound, part: RecordedPart, id: number, listEnds: boolean): PageRound {
  const at = { part: id, number: round.number, start: round.start, ...ending(round) }
  // The list ends in the middle of this round; the round itself goes on.
  if (round.end === null && listEnds) {
    return { ...at, score: "–", length: "–", spoken: `Round ${round.number}, not listed in full` }
  }
  const length = Math.max(0, (round.end ?? Math.min(round.until, part.end)) - round.start)
  let [score, spoken] = ["–", ""]
  if (round.end === null) {
    ;[score, spoken] = ["Cut off", "cut off"]
  } else if (round.allies !== null && round.axis !== null) {
    ;[score, spoken] = [`${round.allies} – ${round.axis}`, `Allies ${round.allies}, Axis ${round.axis}`]
  }
  return {
    ...at,
    score,
    length: recordingTime(length),
    spoken: [`Round ${round.number}`, spoken, at.why.toLowerCase(), spokenTime(length)]
      .filter(Boolean)
      .join(", "),
  }
}

const endings: ReadonlyMap<string, string> = new Map([
  ["eliminated", "Eliminated"],
  ["exploded", "Bomb exploded"],
  ["defused", "Bomb defused"],
  ["time", "Time ran out"],
])

function ending(round: RecordedRound): Pick<PageRound, "why" | "ended"> {
  const why = endings.get(round.how ?? "") ?? ""
  if (round.winner === "allies" || round.winner === "axis") {
    const won = round.winner === "allies" ? "Allies won" : "Axis won"
    return { why, ended: why === "" ? won : `${won} · ${why.toLowerCase()}` }
  }
  if (round.winner !== "draw") {
    return { why: "", ended: "" }
  }
  // Both teams were gone at once.
  return round.how === "time" ? { why, ended: "Draw · time ran out" } : { why: "Draw", ended: "Draw" }
}

function pageKill(
  kill: RecordedKill,
  part: RecordedPart,
  id: number,
  nameOf: NameOf,
  weapons: WeaponNames
): PageKill {
  const { weapon, missing } = weaponOf(kill, weapons)
  const player = kill.withBomb || kill.attacker === null ? null : nameOf(kill.attacker)
  const killed = nameOf(kill.victim)
  let deed = "a kill"
  if (killed !== null) {
    deed =
      player === null || kill.attacker === kill.victim
        ? `${plainName(killed)} died`
        : `${plainName(player)} killed ${plainName(killed)}`
  }
  const how = missing && weapon !== notRecorded ? `${weapon}, weapon not recorded` : weapon
  return {
    part: id,
    round: kill.round,
    time: recordingTime(kill.time),
    player,
    weapon,
    weaponMissing: missing,
    killed,
    spoken: `${spokenTime(kill.time)}, ${deed}, ${how}`,
    start: Math.max(part.start, kill.time - 2000),
  }
}

/** Ways to die, and whether a weapon is missing with them. */
const ways: ReadonlyMap<string, { weapon: string; missing: boolean }> = new Map([
  ["headShot", { weapon: "Head shot", missing: true }],
  ["melee", { weapon: "Melee", missing: true }],
  ["fell", { weapon: "Fell", missing: false }],
  ["crushed", { weapon: "Crushed", missing: false }],
  ["suicide", { weapon: "Suicide", missing: false }],
])

// The original game sends either the weapon or the way, never both; nothing is guessed.
function weaponOf(kill: RecordedKill, weapons: WeaponNames) {
  if (kill.withBomb) {
    return { weapon: "Bomb explosion", missing: false }
  }
  if (kill.weaponName !== null && plainName(kill.weaponName) !== "") {
    return { weapon: weaponName(weapons, kill.weaponName), missing: false }
  }
  return ways.get(kill.way ?? "") ?? { weapon: notRecorded, missing: true }
}

type RecordingTeams = { teams: ReadonlyArray<PageTeam>; playing: ReadonlyArray<number> }

/** Who played on one map, by side: the scoreboard's rows first, in its order, then others who took part. Spectators
 *  are left out, except the one who made the recording. `only` has the players when there is no other map. */
function teamsOf(
  part: RecordedPart,
  only: RecordingFacts | null,
  nameOf: NameOf,
  weapons: WeaponNames
): RecordingTeams {
  const sides = new Map<number, string>()
  const add = (id: number | null, team: string | null): void => {
    if (id !== null && team !== null && team !== "spectator" && nameOf(id) !== null && !sides.has(id)) {
      sides.set(id, team)
    }
  }
  const scores = new Map((part.scoreboard ?? []).toReversed().map((row) => [row.player, row]))
  for (const { player } of part.scoreboard ?? []) {
    add(player, scores.get(player)?.team ?? null)
  }
  for (const kill of part.kills.toReversed()) {
    add(kill.victim, kill.victimTeam)
    add(kill.attacker, kill.attackerTeam)
  }
  for (const player of only?.players ?? []) {
    add(player.id, player.team)
  }
  const playing = [...sides.keys()]
  if (part.recorder !== null && nameOf(part.recorder) !== null && !sides.has(part.recorder)) {
    sides.set(part.recorder, "")
  }
  // Without a scoreboard the order is the recording's own.
  const order =
    scores.size === 0 ? [...sides.keys()].toSorted((left, right) => left - right) : [...sides.keys()]
  const hasTeams = [...sides.values()].some((side) => side === "allies" || side === "axis")
  const numbers = countPlayers(part, order, hasTeams, (kill) => weaponOf(kill, weapons))
  const group = (name: string | null, team: (side: string) => boolean): PageTeam => ({
    name,
    players: order.flatMap((id) => {
      const side = sides.get(id)
      const player = nameOf(id)
      const stats = numbers.get(id)
      if (side === undefined || !team(side) || player === null || !stats) {
        return []
      }
      return [
        {
          id,
          name: player,
          madeRecording: id === part.recorder,
          team: name,
          score: scores.get(id)?.score ?? null,
          numbers: stats,
        },
      ]
    }),
  })
  const teams = [
    group("Allies", (side) => side === "allies"),
    group("Axis", (side) => side === "axis"),
    group(null, (side) => side !== "allies" && side !== "axis"),
  ]
  return { teams: teams.filter((team) => team.players.length > 0), playing }
}

/** The maps a choice covers, with that round's kills only. Null is all rounds. */
export const killsIn = (page: RecordingPage, round: RoundChoice): ReadonlyArray<PagePart> =>
  round === null
    ? page.parts.filter((part) => part.kills.length > 0)
    : page.parts
        .filter((part) => part.id === round.part)
        .map((part) => ({ ...part, kills: part.kills.filter((kill) => kill.round === round.number) }))

/** “Round 7 · 8 kills”; without rounds “13 kills”, or “Kills” when there are none. */
export function killsTitle(page: RecordingPage, round: RoundChoice): string {
  const count = killsIn(page, round).reduce((sum, part) => sum + part.kills.length, 0)
  const kills = `${count} ${count === 1 ? "kill" : "kills"}`
  if (round !== null) {
    return `Round ${round.number} · ${kills}`
  }
  if (count === 0) {
    return "Kills"
  }
  return page.parts.some((part) => part.rounds.length > 0) ? `All rounds · ${kills}` : kills
}
