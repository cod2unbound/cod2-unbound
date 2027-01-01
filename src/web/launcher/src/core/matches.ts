import type { JsonValue } from "./json.ts"
import { isObject, member, parseJson } from "./json.ts"

// Match summaries, which the game writes a line at a time into main/stats/matches.jsonl.

export interface MatchHitch {
  readonly atMS: number
  readonly msec: number
}

export interface MatchSummary {
  /** ISO time. */
  readonly endedAt: string
  readonly endReason: string
  readonly map: string
  readonly mode: string
  readonly durationSeconds: number
  readonly serverAddress: string
  readonly frameCount: number
  readonly frameTimeP50MS: number | null
  readonly frameTimeP99MS: number | null
  readonly frameTimeMaxMS: number | null
  readonly frameTimeHistogramLimitMS: number | null
  readonly framesUnderCap: number | null
  readonly capSampleFrames: number
  readonly capFPS: number
  readonly pingAverageMS: number | null
  readonly pingMaximumMS: number | null
  readonly pingSamples: number
  readonly packetsReceived: number
  readonly packetsLost: number
  readonly packetLossPercent: number | null
  readonly snapshotsReceived: number
  readonly hitchCount: number | null
  readonly hitchesOmitted: number | null
  readonly hitches: ReadonlyArray<MatchHitch> | null
  /** How often the game looked whether its page was in view, and how often it was not. Null when it does not say. */
  readonly windowSamples: number | null
  readonly windowHiddenSamples: number | null
}

const recordLimit = 200
const historyBytes = recordLimit * 8192
const longest = 2_147_483_647

/** The newest summaries, newest first. A line that the game did not write whole, or could not have written, is left out. */
export async function readMatches(history: Blob): Promise<ReadonlyArray<MatchSummary>> {
  const offset = Math.max(0, history.size - historyBytes)
  // The last piece is a line that is still being written, and the first may be the end of one.
  const lines = (await history.slice(offset).text()).split("\n").slice(offset > 0 ? 1 : 0, -1)
  const matches: Array<MatchSummary> = []
  for (const line of lines.toReversed()) {
    if (matches.length === recordLimit) {
      break
    }
    const match = matchFrom(line)
    if (match !== null) {
      matches.push(match)
    }
  }
  return matches
}

function matchFrom(line: string): MatchSummary | null {
  let value: JsonValue
  try {
    value = parseJson(line)
  } catch {
    return null
  }
  if (!isObject(value) || member(value, "schemaVersion") !== 1) {
    return null
  }
  let whole = true
  const text = (name: string): string => {
    const found = member(value, name)
    if (typeof found === "string") {
      return found
    }
    whole = false
    return ""
  }
  const measured = (name: string): number | null => {
    const found = member(value, name) ?? null
    if (found === null || (typeof found === "number" && Number.isFinite(found) && found >= 0)) {
      return found
    }
    whole = false
    return null
  }
  const count = (name: string): number | null => {
    const found = measured(name)
    if (found !== null && !Number.isInteger(found)) {
      whole = false
    }
    return found
  }
  const needed = (found: number | null): number => {
    if (found === null) {
      whole = false
    }
    return found ?? 0
  }
  const hitchList = member(value, "hitches") ?? null
  const hitches = Array.isArray(hitchList)
    ? hitchList.map((item: JsonValue): MatchHitch => {
        const [atMS, msec, frame] = [member(item, "atMS"), member(item, "msec"), member(item, "frame")]
        const fits =
          typeof atMS === "number" &&
          Number.isInteger(atMS) &&
          atMS >= 0 &&
          typeof msec === "number" &&
          msec > 100 &&
          msec <= longest &&
          typeof frame === "number" &&
          Number.isInteger(frame) &&
          frame >= 0 &&
          frame <= Number(member(value, "frameCount"))
        if (!fits) {
          whole = false
        }
        return { atMS: Number(atMS), msec: Number(msec) }
      })
    : null
  if (hitchList !== null && hitches === null) {
    whole = false
  }
  if (!isObject(member(value, "ruleHints"))) {
    whole = false
  }
  const match: MatchSummary = {
    endedAt: text("endedAt"),
    endReason: text("endReason"),
    map: text("map"),
    mode: text("mode"),
    serverAddress: text("serverAddress"),
    durationSeconds: needed(measured("durationSeconds")),
    frameCount: needed(count("frameCount")),
    frameTimeP50MS: measured("frameTimeP50MS"),
    frameTimeP99MS: measured("frameTimeP99MS"),
    frameTimeMaxMS: measured("frameTimeMaxMS"),
    frameTimeHistogramLimitMS: measured("frameTimeHistogramLimitMS"),
    framesUnderCap: count("framesUnderCap"),
    capSampleFrames: needed(count("capSampleFrames")),
    capFPS: needed(count("capFPS")),
    pingAverageMS: measured("pingAverageMS"),
    pingMaximumMS: measured("pingMaximumMS"),
    pingSamples: needed(count("pingSamples")),
    packetsReceived: needed(count("packetsReceived")),
    packetsLost: needed(count("packetsLost")),
    packetLossPercent: measured("packetLossPercent"),
    snapshotsReceived: needed(count("snapshotsReceived")),
    hitchCount: count("hitchCount"),
    hitchesOmitted: count("hitchesOmitted"),
    hitches,
    windowSamples: count("windowSamples"),
    windowHiddenSamples: count("windowHiddenSamples"),
  }
  return whole && isPlausible(match) ? match : null
}

const none = (...values: ReadonlyArray<number | null>): boolean => values.every((value) => value === null)

/** Numbers that fit each other: a summary with impossible ones says nothing. */
function isPlausible(match: MatchSummary): boolean {
  const rising = (...values: ReadonlyArray<number | null>): boolean =>
    values.every(
      (value, index) =>
        value !== null && value <= longest && (index === 0 || (values[index - 1] ?? Infinity) <= value)
    )
  const {
    frameCount,
    capSampleFrames,
    framesUnderCap,
    frameTimeHistogramLimitMS,
    pingSamples,
    packetsReceived,
    packetsLost,
    packetLossPercent,
  } = match
  if (match.capFPS > 1000 || capSampleFrames > frameCount || pingSamples > match.snapshotsReceived) {
    return false
  }
  if (
    frameTimeHistogramLimitMS !== null &&
    (frameTimeHistogramLimitMS === 0 || frameTimeHistogramLimitMS > longest)
  ) {
    return false
  }
  if (match.hitches !== null) {
    const { hitchCount, hitchesOmitted, hitches } = match
    if (hitches.length > 8) {
      return false
    }
    if (hitchCount !== null && (hitchCount < hitches.length || hitchCount > frameCount)) {
      return false
    }
    if (hitchCount !== null && hitchesOmitted !== null && hitchesOmitted !== hitchCount - hitches.length) {
      return false
    }
  }
  const frames = [match.frameTimeP50MS, match.frameTimeP99MS, match.frameTimeMaxMS]
  if (!(frameCount === 0 ? none(...frames) : rising(...frames))) {
    return false
  }
  if (
    capSampleFrames === 0
      ? framesUnderCap !== null
      : framesUnderCap === null || framesUnderCap > capSampleFrames
  ) {
    return false
  }
  const pings = [match.pingAverageMS, match.pingMaximumMS]
  if (!(pingSamples === 0 ? none(...pings) : rising(...pings))) {
    return false
  }
  if (packetsReceived === 0) {
    return packetsLost === 0 && packetLossPercent === null
  }
  return (
    packetLossPercent !== null &&
    Math.abs(packetLossPercent - (100 * packetsLost) / (packetsReceived + packetsLost)) <= 0.001
  )
}

export function matchDuration(seconds: number): string {
  // Whole numbers of any size: a damaged record can hold a time without an end.
  const value = BigInt(Number.isFinite(seconds) && seconds > 0 ? Math.min(Math.round(seconds), 2 ** 63) : 0)
  if (value < 60n) {
    return `${value} s`
  }
  const minutes = value / 60n
  return minutes < 60n ? `${minutes} min` : `${minutes / 60n} h ${minutes % 60n} min`
}

const day = (date: Date): number =>
  Math.floor(Date.UTC(date.getFullYear(), date.getMonth(), date.getDate()) / 86_400_000)

/** TODAY, YESTERDAY or 21 NOV, in the player's own time zone. */
export function matchDay(endedAt: string, now = new Date()): string {
  const ended = new Date(endedAt)
  if (Number.isNaN(ended.getTime())) {
    return ""
  }
  const age = day(now) - day(ended)
  if (age === 0) {
    return "TODAY"
  }
  if (age === 1) {
    return "YESTERDAY"
  }
  return new Intl.DateTimeFormat("en-GB", { day: "2-digit", month: "short" })
    .format(ended)
    .slice(0, 6)
    .toUpperCase()
}

export type MatchConnection = "Steady" | "Some dips" | "Not measured"

export function matchConnection({ packetsReceived, packetLossPercent }: MatchSummary): MatchConnection {
  if (packetsReceived === 0 || packetLossPercent === null) {
    return "Not measured"
  }
  return packetLossPercent < 1 ? "Steady" : "Some dips"
}

const freezeLength = (milliseconds: number): string => `${(milliseconds / 1000).toFixed(2)} s`
const timeOf = ({ atMS }: MatchHitch): string =>
  `${Math.floor(atMS / 60_000)}:${String(Math.floor(atMS / 1000) % 60).padStart(2, "0")}`

const slowFrameMS = 25
const enoughMS = 120_000

/** Whether a whole match was slow on this computer. The half-way frame decides, and enough of them have to be that slow
 * to fill two minutes: neither the first seconds after loading nor a few freezes count, and neither does a tab out of
 * view. There the game stands still, which is one endless frame, or goes on at another pace, which it notes down. A
 * match as fast as the player's own limit allows isn't slow. */
export function ranSlowly(match: MatchSummary): boolean {
  const { capFPS, frameCount, frameTimeP50MS, windowSamples, windowHiddenSamples } = match
  if (frameTimeP50MS === null || frameCount * frameTimeP50MS < enoughMS) {
    return false
  }
  if (!windowSamples || windowHiddenSamples === null || windowHiddenSamples * 20 > windowSamples) {
    return false
  }
  const wanted = capFPS > 0 ? 1000 / capFPS : 0
  return frameTimeP50MS >= slowFrameMS && frameTimeP50MS > wanted * 1.5
}

/** What a match says about pictures that stood still. Null when none did for a tenth of a second. */
export function freezeSummary(match: MatchSummary): string | null {
  const { frameTimeMaxMS: longestFreeze, hitchCount, hitches } = match
  if (longestFreeze === null || longestFreeze <= 100) {
    return null
  }
  if (!hitchCount) {
    return `A frame froze for ${freezeLength(longestFreeze)}. This older summary didn’t record when it happened.`
  }
  const hitch = hitches?.find((item) => item.msec === longestFreeze)
  return `${hitchCount} ${hitchCount === 1 ? "freeze" : "freezes"} over 0.1 s, the longest ${freezeLength(longestFreeze)}${hitch ? ` at ${timeOf(hitch)}` : ""}.`
}

export function freezeTimes({ hitches, hitchesOmitted }: MatchSummary): string | null {
  if (!hitches?.length) {
    return null
  }
  const more = hitchesOmitted
    ? ` ${hitchesOmitted} more not listed here. Check the game log for details.`
    : ""
  return `Time into the match: ${hitches.map((hitch) => `${timeOf(hitch)} (${freezeLength(hitch.msec)})`).join(", ")}.${more}`
}

export type MatchHistoryState = "ready" | "offWithHistory" | "off" | "empty"

export const matchHistoryState = (
  enabled: boolean,
  matches: ReadonlyArray<MatchSummary>
): MatchHistoryState =>
  matches.length > 0 ? (enabled ? "ready" : "offWithHistory") : enabled ? "empty" : "off"

export const deleteMatchesTitle = (count: number): string =>
  count === 0
    ? "Delete match summaries?"
    : count === 1
      ? "Delete your match summary?"
      : `Delete all ${count} match summaries?`
