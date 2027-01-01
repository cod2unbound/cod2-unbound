import { mapName, modeName } from "../core/maps.ts"
import { matchConnection, matchDay, matchDuration, ranSlowly, readMatches } from "../core/matches.ts"
import type { MatchConnection, MatchSummary } from "../core/matches.ts"
import { pageEnv } from "./env.ts"
import { withoutGame } from "./game-tab.ts"

// The summaries that the game writes after each match, in the game's own folder in this browser.

interface MatchEnvironment {
  readonly navigator: { readonly locks?: LockManager }
  readonly Cod2Fs: Pick<typeof Cod2Fs, "opfsHomeDir">
}

const folders = ["main", "stats"]
const fileName = "matches.jsonl"
const missing = (error: unknown): boolean => error instanceof DOMException && error.name === "NotFoundError"

async function statsFolder(env: MatchEnvironment): Promise<FileSystemDirectoryHandle | null> {
  try {
    let folder = await env.Cod2Fs.opfsHomeDir(false)
    for (const name of folders) {
      folder = await folder.getDirectoryHandle(name)
    }
    return folder
  } catch (error) {
    if (missing(error)) {
      return null
    }
    throw error
  }
}

export async function matchSummaries(env: MatchEnvironment = pageEnv): Promise<ReadonlyArray<MatchSummary>> {
  try {
    const folder = await statsFolder(env)
    const file = folder && (await folder.getFileHandle(fileName))
    return file ? await readMatches(await file.getFile()) : []
  } catch (error) {
    if (missing(error)) {
      return []
    }
    throw error
  }
}

/** Deletes every summary. A running game still writes into the file, so it has to end first. */
export async function deleteSummaries(env: MatchEnvironment = pageEnv): Promise<void> {
  const { locks } = env.navigator
  if (!locks) {
    throw Error("This browser can’t delete the summaries. Update it, then try again.")
  }
  const done = await withoutGame(locks, async () => {
    const folder = await statsFolder(env)
    await folder?.removeEntry(fileName).catch((error: unknown) => {
      if (!missing(error)) {
        throw error
      }
    })
    return true
  })
  if (done === null) {
    throw Error("Close the game in the other tab, then try again.")
  }
}

export interface LastMatch {
  readonly endedAt: string
  readonly map: string
  readonly title: string
  readonly when: string
  readonly ping: string
  readonly connection: MatchConnection
  /** The whole match ran slowly on this computer. */
  readonly slow: boolean
}

export function lastMatch(matches: ReadonlyArray<MatchSummary>, now = new Date()): LastMatch | null {
  const [match] = matches
  if (!match) {
    return null
  }
  return {
    endedAt: match.endedAt,
    map: match.map,
    title: [mapName(match.map), modeName(match.mode)].join(" · "),
    when: [matchDay(match.endedAt, now), matchDuration(match.durationSeconds)]
      .filter((part) => part !== "")
      .join(" · "),
    ping: match.pingAverageMS === null ? "Not measured" : `${Math.round(match.pingAverageMS)} ms`,
    connection: matchConnection(match),
    slow: ranSlowly(match),
  }
}
