import { mapName, modeName } from "./maps.ts"
import { firstCharacters } from "./text.ts"

// Text out of a recording, made fit to stand beside the launcher's own words. The file can come from a stranger:
// names in it are only ever shown, never written to a log, sent or used in a path.

export interface ColorRun {
  readonly text: string
  /** The digit after the caret, 7 for none. */
  readonly code: number
}

const nameLimit = 128

/** A name without anything that could move or hide other text: no control, formatting or direction characters, no
 *  line breaks, and at most two marks on a letter. The game's color codes stay. */
export function cleanName(text: string, limit = nameLimit * 3): string {
  let result = ""
  let [marks, count] = [0, 0]
  for (const character of text) {
    if (/[\p{C}\p{Zl}\p{Zp}]/u.test(character)) {
      continue
    }
    marks = /\p{M}/u.test(character) ? marks + 1 : 0
    if (marks > 2) {
      continue
    }
    result += character
    if (++count >= limit) {
      break
    }
  }
  return result.trim()
}

function colorRuns(text: string): ReadonlyArray<ColorRun> {
  const runs: Array<ColorRun> = []
  let code = 7
  for (const [index, part] of text.split(/\^([0-9])(?!\p{M})/u).entries()) {
    if (index % 2 === 1) {
      code = Number(part)
    } else if (part !== "") {
      runs.push({ text: part, code })
    }
  }
  return runs
}

const characters = (text: string): number => [...new Intl.Segmenter().segment(text)].length

/** A name in runs of one color, cut to a length that fits a page. Empty when nothing of it can be shown. */
export function nameRuns(text: string): ReadonlyArray<ColorRun> {
  const all = colorRuns(cleanName(text))
  const cut = all.reduce((sum, run) => sum + characters(run.text), 0) > nameLimit
  // A name that is cut says so.
  let left = cut ? nameLimit - 1 : nameLimit
  const runs: Array<ColorRun> = []
  for (const run of all) {
    if (left <= 0) {
      break
    }
    const part = firstCharacters(run.text, left)
    left -= characters(part)
    runs.push({ text: cut && left === 0 ? `${part}…` : part, code: run.code })
  }
  return runs.some((run) => run.text.trim() !== "") ? runs : []
}

export const plainName = (text: string): string =>
  nameRuns(text)
    .map((run) => run.text)
    .join("")

/** Keeps a name's own direction inside it, so that one written from right to left can't turn the words beside it round. */
export const isolated = (text: string): string => `\u2068${text}\u2069`

const twoDigits = (value: number): string => String(value).padStart(2, "0")

/** 12:20, or 1:02:30 from an hour on. */
export function recordingTime(milliseconds: number): string {
  const seconds = Math.floor(Math.max(0, milliseconds) / 1000)
  const minutes = Math.floor(seconds / 60)
  return seconds < 3600
    ? `${minutes}:${twoDigits(seconds % 60)}`
    : `${Math.floor(minutes / 60)}:${twoDigits(minutes % 60)}:${twoDigits(seconds % 60)}`
}

/** The same time as a screen reader says it. */
export function spokenTime(milliseconds: number): string {
  const seconds = Math.floor(Math.max(0, milliseconds) / 1000)
  const parts: ReadonlyArray<readonly [number, string]> = [
    [Math.floor(seconds / 3600), "hour"],
    [Math.floor(seconds / 60) % 60, "minute"],
    [seconds % 60, "second"],
  ]
  const words = parts
    .filter(([value]) => value > 0)
    .map(([value, unit]) => `${value} ${unit}${value === 1 ? "" : "s"}`)
  return words.join(" ") || "0 seconds"
}

/** “Toujane · Search & Destroy”, from the names the server gave them. */
export function recordingPlace(map: string, mode: string): string {
  const name = modeName(cleanName(mode, 32))
  return name === "—" ? mapName(map) : `${mapName(map)} · ${name}`
}
