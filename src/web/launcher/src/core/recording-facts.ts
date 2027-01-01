import type { JsonObject, JsonValue } from "./json.ts"
import { isObject, isJsonArray, member, parseJson } from "./json.ts"
import { mapKey } from "./maps.ts"
import { cleanName } from "./recording-text.ts"

// What happened in one recording. The launcher never reads the file itself: a program of its own does and answers in
// JSON, format 1. Here its answer is checked. recording-page.ts has the words.

export interface RecordedPlayer {
  readonly id: number
  readonly name: string
  readonly team: string | null
}

export interface RecordedRound {
  readonly number: number
  readonly start: number
  readonly end: number | null
  readonly until: number
  readonly allies: number | null
  readonly axis: number | null
  readonly winner: string | null
  readonly how: string | null
  /** False: the recording began inside the round. */
  readonly startSeen: boolean
  /** Who was on a side from its start until it was decided. */
  readonly played: ReadonlyArray<number>
}

/** What a player fired and threw in one round, or outside of one. */
export interface RecordedShots {
  readonly player: number
  readonly shots: number
  readonly grenades: number
}

export interface RecordedKill {
  readonly time: number
  readonly round: number | null
  readonly victim: number
  readonly victimTeam: string | null
  readonly attacker: number | null
  readonly attackerTeam: string | null
  readonly weaponName: string | null
  readonly way: string | null
  readonly withBomb: boolean
  readonly teamKill: boolean
}

export interface RecordedScore {
  readonly player: number
  readonly team: string | null
  readonly score: number
  readonly deaths: number
}

/** One map of a recording. */
export interface RecordedPart {
  readonly map: string
  readonly mode: string
  readonly server: string
  readonly start: number
  readonly end: number
  readonly recorder: number | null
  readonly rounds: ReadonlyArray<RecordedRound>
  readonly kills: ReadonlyArray<RecordedKill>
  readonly killCams: number
  readonly scoreboard: ReadonlyArray<RecordedScore> | null
  /** Null when the program didn't count them. */
  readonly fired: ReadonlyArray<RecordedShots> | null
}

export interface RecordingFacts {
  readonly chat?: ReadonlyArray<{ time: number; team: boolean; text: string }>
  readonly edition: string
  readonly version: string
  readonly length: number
  readonly players: ReadonlyArray<RecordedPlayer>
  readonly parts: ReadonlyArray<RecordedPart>
}

/** What the program wrote and how it ended: 0 for a recording it could read, 1 for one it could not. */
export interface RecordingAnswer {
  readonly output: Uint8Array
  readonly status: number
}

/** The program gives up by itself after 20 seconds and writes what it has. */
export const recordingAnswerLimits = { seconds: 25, bytes: 8 * 1024 * 1024 }

/** stopsEarly: the file ends early or is damaged further on. tooLong: more than the program lists. */
export type RecordingState = "facts" | "stopsEarly" | "tooLong" | "cannotBeRead" | "otherVersion"

export interface RecordingReading {
  readonly state: RecordingState
  readonly facts: RecordingFacts | null
  /** The version of a recording that can't be played here. */
  readonly version: string
}

/** A field that is missing or of another kind makes the whole answer none. */
export class UnexpectedError extends Error {}

function fields(value: JsonValue | undefined): JsonObject {
  if (!isObject(value)) {
    throw new UnexpectedError()
  }
  return value
}

const needed = <Value>(found: Value | null): Value => {
  if (found === null) {
    throw new UnexpectedError()
  }
  return found
}

/** The readers of one object: a needed field throws, an optional one may be null or missing. */
export function reader(value: JsonValue | undefined) {
  const object = fields(value)
  const text = (name: string): string | null => {
    const found = member(object, name) ?? null
    if (found !== null && typeof found !== "string") {
      throw new UnexpectedError()
    }
    return found
  }
  const whole = (name: string): number | null => {
    const found = member(object, name) ?? null
    if (found !== null && (typeof found !== "number" || !Number.isSafeInteger(found))) {
      throw new UnexpectedError()
    }
    return found
  }

  return {
    text,
    whole,
    neededText: (name: string): string => needed(text(name)),
    neededWhole: (name: string): number => needed(whole(name)),
    /** Two weeks at most, so that times can be added up. */
    time: (name: string): number => {
      const time = needed(whole(name))
      if (time < 0 || time > 1_209_600_000) {
        throw new UnexpectedError()
      }
      return time
    },
    flag: (name: string): boolean => {
      const found = member(object, name)
      if (typeof found !== "boolean") {
        throw new UnexpectedError()
      }
      return found
    },
    /** The same, missing in an answer that doesn't have it. */
    optionalFlag: (name: string): boolean | null => {
      const found = member(object, name) ?? null
      if (found !== null && typeof found !== "boolean") {
        throw new UnexpectedError()
      }
      return found
    },
    optionalList: (name: string): ReadonlyArray<JsonValue> | null => {
      const found = member(object, name) ?? null
      if (found !== null && !isJsonArray(found)) {
        throw new UnexpectedError()
      }
      return found
    },
    list: (name: string): ReadonlyArray<JsonValue> => {
      const found = member(object, name)
      if (!isJsonArray(found)) {
        throw new UnexpectedError()
      }
      return found
    },
    /** Three whole numbers a map can have, or null. */
    point: (name: string): readonly [number, number, number] | null => {
      const found = member(object, name) ?? null
      if (found === null) {
        return null
      }
      if (!isJsonArray(found) || found.length !== 3) {
        throw new UnexpectedError()
      }
      const [x, y, z] = found
      if (typeof x !== "number" || typeof y !== "number" || typeof z !== "number") {
        throw new UnexpectedError()
      }
      if (![x, y, z].every((value) => Number.isInteger(value) && Math.abs(value) <= 32_000)) {
        throw new UnexpectedError()
      }
      return [x, y, z]
    },
    has: (name: string): boolean => (member(object, name) ?? null) !== null,
  }
}

function partFrom(value: JsonValue): RecordedPart {
  const part = reader(value)
  const [start, end] = [part.time("start"), part.time("end")]
  if (start > end) {
    throw new UnexpectedError()
  }
  return {
    map: part.neededText("map"),
    mode: part.neededText("mode"),
    server: part.neededText("server"),
    start,
    end,
    recorder: part.whole("recorder"),
    rounds: part.list("rounds").map((item) => {
      const round = reader(item)
      return {
        number: round.neededWhole("number"),
        start: round.time("start"),
        end: round.has("end") ? round.time("end") : null,
        until: round.time("until"),
        allies: round.whole("allies"),
        axis: round.whole("axis"),
        winner: round.text("winner"),
        how: round.text("how"),
        startSeen: round.optionalFlag("startSeen") ?? true,
        played: (round.optionalList("played") ?? []).map((id) => {
          if (typeof id !== "number") {
            throw new UnexpectedError()
          }
          return id
        }),
      }
    }),
    kills: part.list("kills").map((item) => {
      const kill = reader(item)
      return {
        time: kill.time("time"),
        round: kill.whole("round"),
        victim: kill.neededWhole("victim"),
        victimTeam: kill.text("victimTeam"),
        attacker: kill.whole("attacker"),
        attackerTeam: kill.text("attackerTeam"),
        weaponName: kill.text("weaponName"),
        way: kill.text("way"),
        withBomb: kill.flag("withBomb"),
        teamKill: kill.optionalFlag("teamKill") ?? false,
      }
    }),
    killCams: part.list("killCams").length,
    scoreboard: !part.has("scoreboard")
      ? null
      : reader(member(value, "scoreboard"))
          .list("rows")
          .map((item) => {
            const row = reader(item)
            return {
              player: row.neededWhole("player"),
              team: row.text("team"),
              score: row.neededWhole("score"),
              deaths: row.neededWhole("deaths"),
            }
          }),
    fired:
      part.optionalList("fired")?.map((item) => {
        const entry = reader(item)
        return {
          player: entry.neededWhole("player"),
          shots: entry.time("shots"),
          grenades: entry.time("grenades"),
        }
      }) ?? null,
  }
}

function factsFrom(value: JsonValue): RecordingFacts {
  const facts = reader(value)
  const parts = facts.list("parts").map(partFrom)
  if (parts.length === 0) {
    throw new UnexpectedError()
  }
  return {
    edition: facts.neededText("edition"),
    version: facts.neededText("version"),
    length: facts.time("length"),
    parts,
    chat: (facts.optionalList("chat") ?? []).map((item) => {
      const line = reader(item)
      return { time: line.time("time"), team: line.flag("team"), text: line.neededText("text") }
    }),
    players: facts.list("players").map((item) => {
      const player = reader(item)
      return { id: player.neededWhole("id"), name: player.neededText("name"), team: player.text("team") }
    }),
  }
}

/** Runs a reader on an answer of format 1 that fits how the program ended. */
export function answered<Result>(
  answer: RecordingAnswer | null,
  read: (value: JsonValue, stopped: string, readable: boolean) => Result | null
): Result | null {
  if (answer === null || (answer.status !== 0 && answer.status !== 1)) {
    return null
  }
  try {
    const value = parseJson(answer.output)
    const envelope = reader(value)
    const readable = envelope.flag("readable")
    if (envelope.neededWhole("format") !== 1 || readable !== (answer.status === 0)) {
      return null
    }
    return read(value, envelope.neededText("stopped"), readable)
  } catch (error) {
    if (error instanceof UnexpectedError || error instanceof SyntaxError) {
      return null
    }
    throw error
  }
}

export function readRecording(answer: RecordingAnswer | null): RecordingReading {
  const reading = answered(answer, (value, stopped, readable): RecordingReading | null => {
    if (stopped === "otherVersion" && !readable) {
      const version = cleanName(reader(value).text("version") ?? "", 16)
      return version === "" ? null : { state: "otherVersion", facts: null, version }
    }
    if (!readable || stopped === "header") {
      return null
    }
    const state =
      stopped === "cut" || stopped === "damaged" ? "stopsEarly" : stopped === "limit" ? "tooLong" : "facts"
    return { state, facts: factsFrom(value), version: "" }
  })
  return reading ?? { state: "cannotBeRead", facts: null, version: "" }
}

/** The first message of a recording: what its row in the list says. */
export interface RecordingHeader {
  readonly map: string
  readonly mode: string
  readonly server: string
}

export const readRecordingHeader = (answer: RecordingAnswer | null): RecordingHeader | null =>
  answered(answer, (value, _stopped, readable) => {
    const header = reader(value)
    const map = header.text("map")
    if (!readable || map === null || mapKey(map) === null) {
      return null
    }
    return {
      map,
      mode: cleanName(header.text("mode") ?? "", 32),
      server: cleanName(header.text("server") ?? ""),
    }
  })

export { UnexpectedError as Unexpected }
