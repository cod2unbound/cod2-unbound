import type { RecordingFacts, RecordingState } from "./recording-facts.ts"
import { notRecorded } from "./recording-page.ts"
import type { PagePlayer, RecordingPage } from "./recording-page.ts"
import type { Count } from "./recording-statistics.ts"
import { cleanName, plainName } from "./recording-text.ts"

// Save Statistics…: a table with one row for each player, or JSON with everything the page shows. All launchers write
// the same file, letter for letter.

export type ExportKind = "table" | "json"

export const exportWords = {
  title: "Save the statistics",
  message: (title: string): string => `Of ${title}, for teams that keep their own.`,
  detail: {
    table: "One row for each player, for Numbers, Excel or another spreadsheet.",
    json: "Everything the page shows: rounds, kills and players, for a program to read.",
  },
  note: "Missing values stay blank. The file includes player names. You can include recorded chat in JSON.",
}

/** One recording as it was read. */
export interface ReadRecording {
  readonly state: RecordingState
  readonly facts: RecordingFacts | null
}

/** “toujane_sd_1110_2114.csv” */
export const exportName = (recording: string, kind: ExportKind): string =>
  recording.replace(/(?<=.)\.[^.]*$/, "") + (kind === "table" ? ".csv" : ".json")

/** Text for a spreadsheet's cell. A name can come from a stranger: one that begins like a formula, or goes on like one
 *  after something a spreadsheet may split at, gets an apostrophe before that place, which makes it text. */
export const tableCell = (text: string): string =>
  `"${text.replaceAll(/(^|[,;|\t]) *(?=[=+\-@＝＋－＠])/g, "$&'").replaceAll('"', '""')}"`

const whole = (count: Count | null): number | null => (count === null || count.atLeast ? null : count.value)
const least = (count: Count | null): number | null => (count === null || !count.atLeast ? null : count.value)

const heads = [
  "Map",
  "Player",
  "Team",
  "Made the recording",
  "Score",
  "Kills",
  "Deaths",
  "Head shots",
  "Melee kills",
  "Grenade kills",
  "First kills",
  "Rounds with 3 or more kills",
  "Team kills",
  "Shots",
  "Shots at least",
  "Grenades thrown",
  "Grenades thrown at least",
]

function table(page: RecordingPage): string {
  const rows = page.parts.flatMap((part) =>
    part.teams
      .flatMap((team) => team.players)
      .map(({ name, team, madeRecording, score, numbers }) => [
        ...[plainName(part.mapName), plainName(name), team ?? "", madeRecording ? "Yes" : ""].map(tableCell),
        ...[
          score,
          numbers.kills,
          numbers.deaths,
          numbers.headShots,
          numbers.meleeKills,
          numbers.grenadeKills,
          numbers.firstKills,
          numbers.bigRounds,
          numbers.teamKills,
          whole(numbers.shots),
          least(numbers.shots),
          whole(numbers.grenades),
          least(numbers.grenades),
        ].map((value) => value ?? ""),
      ])
  )
  // The mark at the start tells a spreadsheet how the letters are written.
  return `\uFEFF${[heads.map(tableCell), ...rows].map((row) => `${row.join(",")}\r\n`).join("")}`
}

const clean = (text: string | null): string | null => (text === null ? null : cleanName(text))

const savedPlayer = ({ id, name, team, madeRecording, score, numbers }: PagePlayer) => ({
  id,
  name: plainName(name),
  team: team?.toLowerCase() ?? null,
  madeRecording,
  score,
  kills: numbers.kills,
  deaths: numbers.deaths,
  headShots: numbers.headShots,
  meleeKills: numbers.meleeKills,
  grenadeKills: numbers.grenadeKills,
  firstKills: numbers.firstKills,
  roundsWith3Kills: numbers.bigRounds,
  teamKills: numbers.teamKills,
  shots: whole(numbers.shots),
  shotsAtLeast: least(numbers.shots),
  grenadesThrown: whole(numbers.grenades),
  grenadesThrownAtLeast: least(numbers.grenades),
  weapons: numbers.weapons,
  rounds: numbers.rounds.map(({ number, kills, grenadeKills, died }) => ({
    number,
    kills,
    grenadeKills,
    result: died === null ? null : died ? "died" : "lived",
  })),
})

function json(
  { state, facts }: ReadRecording,
  page: RecordingPage,
  recording: string,
  includeChat = false
): string {
  if (facts === null) {
    return ""
  }
  const maps = page.parts.map((shown) => {
    const part = facts.parts[shown.id]
    return {
      map: clean(part.map),
      mapName: plainName(shown.mapName),
      mode: clean(part.mode),
      server: plainName(part.server),
      start: part.start,
      end: part.end,
      rounds: part.rounds.map(({ number, start, end, winner, how, allies, axis }) => ({
        number,
        start,
        end,
        winner: clean(winner),
        how: clean(how),
        allies,
        axis,
      })),
      kills: part.kills.map((kill, index) => {
        const { weapon } = shown.kills[index]
        return {
          time: kill.time,
          round: kill.round,
          player: kill.withBomb ? null : kill.attacker,
          killed: kill.victim,
          weapon: weapon === notRecorded ? null : weapon,
          weaponFile: clean(kill.weaponName),
          way: clean(kill.way),
          teamKill: kill.teamKill,
        }
      }),
      players: shown.teams.flatMap((team) => team.players).map(savedPlayer),
    }
  })
  return `${JSON.stringify(
    {
      format: "CoD2 Unbound recording statistics",
      version: 1,
      recording: clean(recording),
      edition: clean(facts.edition),
      gameVersion: clean(facts.version),
      length: facts.length,
      complete: state === "facts",
      killsMayBeMissing: page.hasKillCams,
      maps,
      ...(includeChat
        ? {
            chat: (facts.chat ?? []).map(({ time, team, text }) => ({
              time,
              team,
              text: cleanName(text, 1024),
            })),
          }
        : {}),
    },
    null,
    2
  )}\n`
}

/** `recording` is the name of the recording's file. */
export const exportText = (
  kind: ExportKind,
  reading: ReadRecording,
  page: RecordingPage,
  recording: string,
  includeChat = false
): string => (kind === "table" ? table(page) : json(reading, page, recording, includeChat))
