import type { RecordedKill, RecordedPart } from "./recording-facts.ts"
import type { PagePart, PagePlayer } from "./recording-page.ts"
import { isolated, plainName } from "./recording-text.ts"

// The numbers for each player of a recording, counted from its kills and shots, and the words around them. The desktop
// launchers count by the same rules; the shared cases in core-parity hold them together.

/** All of it for the player who recorded; of the others a recording has what the server sent to that player, so it is the least. */
export interface Count {
  readonly value: number
  readonly atLeast: boolean
}

export interface PlayerRound {
  readonly number: number
  readonly kills: number
  readonly grenadeKills: number
  /** Null when the recording doesn't show how the round ended for this player. */
  readonly died: boolean | null
}

/** What one player did on one map. An unknown number is null, never 0. */
export interface PlayerNumbers {
  /** Of the other team; a team kill is not among them. */
  readonly kills: number
  readonly deaths: number
  readonly headShots: number
  readonly meleeKills: number
  readonly grenadeKills: number
  /** Null in a mode without rounds, as the next. */
  readonly firstKills: number | null
  /** Rounds with three or more kills. */
  readonly bigRounds: number | null
  /** Null in a mode without teams. */
  readonly teamKills: number | null
  readonly shots: Count | null
  readonly grenades: Count | null
  /** The most used first. */
  readonly weapons: ReadonlyArray<{ readonly name: string; readonly kills: number }>
  /** One of them is a head shot or a melee kill whose weapon the game didn't record. */
  readonly weaponMissing: boolean
  readonly rounds: ReadonlyArray<PlayerRound>
}

const bigRound = 3

const counted = (value: number, word: string): string => `${value} ${word}${value === 1 ? "" : "s"}`

/** The numbers of every player of one map, by their number in the recording. */
export function countPlayers(
  part: RecordedPart,
  players: ReadonlyArray<number>,
  teams: boolean,
  weaponOf: (kill: RecordedKill) => { weapon: string; missing: boolean }
): ReadonlyMap<number, PlayerNumbers> {
  const hasRounds = part.rounds.length > 0
  // The first kill of a round that began before the recording isn't known.
  const open = new Set(part.rounds.filter((round) => round.startSeen).map((round) => round.number))
  const tallies = new Map(
    players.map((id) => [
      id,
      {
        kills: 0,
        deaths: 0,
        headShots: 0,
        meleeKills: 0,
        grenadeKills: 0,
        firstKills: 0,
        teamKills: 0,
        weaponMissing: false,
        weapons: new Map<string, number>(),
        rounds: new Map<number, { kills: number; grenades: number; died: boolean }>(),
      },
    ])
  )
  type Tally = NonNullable<ReturnType<typeof tallies.get>>
  const roundOf = (tally: Tally, number: number) => {
    const here = tally.rounds.get(number) ?? { kills: 0, grenades: 0, died: false }
    tally.rounds.set(number, here)
    return here
  }
  for (const kill of part.kills) {
    const victim = tallies.get(kill.victim)
    if (victim) {
      victim.deaths++
      if (kill.round !== null) {
        roundOf(victim, kill.round).died = true
      }
    }
    const player =
      kill.withBomb || kill.attacker === null || kill.attacker === kill.victim
        ? undefined
        : tallies.get(kill.attacker)
    if (!player) {
      continue
    }
    if (teams && kill.teamKill) {
      player.teamKills++
      continue
    }
    const { weapon, missing } = weaponOf(kill)
    const grenade = kill.weaponName?.toLowerCase().includes("grenade") === true
    player.kills++
    if (kill.way === "headShot") {
      player.headShots++
    }
    if (kill.way === "melee") {
      player.meleeKills++
    }
    if (grenade) {
      player.grenadeKills++
    }
    if (missing && (kill.way === "headShot" || kill.way === "melee")) {
      player.weaponMissing = true
    }
    player.weapons.set(weapon, (player.weapons.get(weapon) ?? 0) + 1)
    if (kill.round === null) {
      continue
    }
    if (open.delete(kill.round)) {
      player.firstKills++
    }
    const here = roundOf(player, kill.round)
    here.kills++
    if (grenade) {
      here.grenades++
    }
  }
  return new Map(
    [...tallies].map(([id, tally]): [number, PlayerNumbers] => {
      const own = id === part.recorder
      const fired = part.fired?.filter((entry) => entry.player === id)
      const known = (values: ReadonlyArray<number> | undefined): Count | null => {
        const value = values?.reduce((sum, more) => sum + more, 0)
        return value === undefined || (value === 0 && !own) ? null : { value, atLeast: !own }
      }
      return [
        id,
        {
          kills: tally.kills,
          deaths: tally.deaths,
          headShots: tally.headShots,
          meleeKills: tally.meleeKills,
          grenadeKills: tally.grenadeKills,
          firstKills: hasRounds ? tally.firstKills : null,
          bigRounds: hasRounds
            ? [...tally.rounds.values()].filter((round) => round.kills >= bigRound).length
            : null,
          teamKills: teams ? tally.teamKills : null,
          shots: known(fired?.map((entry) => entry.shots)),
          grenades: known(fired?.map((entry) => entry.grenades)),
          // Those with as many kills stay in the order of their first one.
          weapons: [...tally.weapons]
            .map(([name, kills]) => ({ name, kills }))
            .toSorted((left, right) => right.kills - left.kills),
          weaponMissing: tally.weaponMissing,
          rounds: part.rounds.map((round) => {
            const here = tally.rounds.get(round.number)
            const died = here?.died === true ? true : round.played.includes(id) ? false : null
            return { number: round.number, kills: here?.kills ?? 0, grenadeKills: here?.grenades ?? 0, died }
          }),
        },
      ]
    })
  )
}

/** The word under a round: how it ended for this player. */
export function roundWord(round: PlayerRound): string {
  if (round.died === null) {
    return ""
  }
  return round.died ? "Died" : "Lived"
}

export const spokenRound = (round: PlayerRound): string =>
  [
    `Round ${round.number}`,
    counted(round.kills, "kill"),
    round.grenadeKills > 0 ? `${round.grenadeKills} with a grenade` : "",
    roundWord(round).toLowerCase(),
  ]
    .filter(Boolean)
    .join(", ")

export interface PlayerColumn {
  readonly title: string
  /** For a narrow window. */
  readonly short: string
  readonly value: (player: PagePlayer) => number | null
}

/** The table's heads and one player's numbers under them, without what this map can't have. */
export const playerColumns = (part: PagePart): ReadonlyArray<PlayerColumn> => [
  ...(part.hasScoreboard
    ? [{ title: "Score", short: "Score", value: (player: PagePlayer) => player.score }]
    : []),
  { title: "Kills", short: "Kills", value: (player) => player.numbers.kills },
  { title: "Deaths", short: "Deaths", value: (player) => player.numbers.deaths },
  { title: "Head shots", short: "Head", value: (player) => player.numbers.headShots },
  ...(part.rounds.length > 0
    ? [
        { title: "First kills", short: "First", value: (player: PagePlayer) => player.numbers.firstKills },
        { title: "3+ kills", short: "3+", value: (player: PagePlayer) => player.numbers.bigRounds },
      ]
    : []),
]

/** Under the table of the players. */
export function playersNote(part: PagePart, noScoreboard: string): string {
  if (part.teams.reduce((sum, team) => sum + team.players.length, 0) === 1) {
    return "Nobody else is in this recording."
  }
  const start = part.hasScoreboard
    ? "Score is the last scoreboard the server sent. The rest is counted from the recording"
    : `${noScoreboard} The numbers are counted from the recording`
  return start + (part.hasKillCams ? "; kills during this player’s kill cams may be missing." : ".")
}

/** The large numbers of one player. */
export function playerFigures({ numbers }: PagePlayer): ReadonlyArray<readonly [string, string]> {
  const { shots } = numbers
  const figures: ReadonlyArray<readonly [string, number | null]> = [
    ["Kills", numbers.kills],
    ["Deaths", numbers.deaths],
    ["Head shots", numbers.headShots],
    ["First kills", numbers.firstKills],
    ["3+ rounds", numbers.bigRounds],
    ["Team kills", numbers.teamKills],
  ]
  return [
    ...figures
      .filter(([, value]) => value !== null)
      .map(([title, value]): [string, string] => [title, String(value)]),
    ["Shots", shots === null ? "–" : `${shots.atLeast ? "At least " : ""}${shots.value}`],
  ]
}

/** “Allies · made this recording” */
export const aboutPlayer = (player: PagePlayer): string =>
  [player.team, player.madeRecording && "made this recording"].filter(Boolean).join(" · ")

/** Under the kills by weapon. */
export function weaponsNote({ numbers: { weapons, grenades, weaponMissing } }: PagePlayer): string {
  const words = weapons.length === 0 ? ["No kills."] : []
  if (grenades !== null && !grenades.atLeast) {
    words.push(grenades.value === 0 ? "No grenades thrown." : `${counted(grenades.value, "grenade")} thrown.`)
  }
  if (weaponMissing) {
    words.push("The game doesn’t record which weapon made a head shot or a melee kill.")
  }
  return words.join(" ")
}

export const shotsTitle = (player: PagePlayer): string => (player.madeRecording ? "Own shots" : "Shots")

/** What the number of shots is, and what the recording can't know about it. */
export function shotsNote({ numbers: { shots } }: PagePlayer, part: PagePart): string {
  const recorder = part.recorder === null ? null : isolated(plainName(part.recorder))
  if (shots === null) {
    return recorder === null
      ? "This recording has no shots of this player, so how many there were isn’t known."
      : `The server sent ${recorder}, who made this recording, no shots of this player, so how many there were isn’t known.`
  }
  if (!shots.atLeast) {
    return `${counted(shots.value, "shot")}, counted from the magazine. How many of them hit isn’t shown.`
  }
  return (
    "Of other players a recording has only the shots the server sent to the player who made it, " +
    `${recorder === null ? "" : `here ${recorder}, `}so there may have been more.`
  )
}

/** A row of the table as a screen reader says it. */
export function spokenPlayer({ name, madeRecording, score, numbers }: PagePlayer): string {
  return [
    plainName(name),
    madeRecording && "made this recording",
    score !== null && `score ${score}`,
    counted(numbers.kills, "kill"),
    counted(numbers.deaths, "death"),
    counted(numbers.headShots, "head shot"),
    numbers.firstKills !== null && counted(numbers.firstKills, "first kill"),
    numbers.bigRounds !== null && `${counted(numbers.bigRounds, "round")} with 3 or more kills`,
  ]
    .filter(Boolean)
    .join(", ")
}
