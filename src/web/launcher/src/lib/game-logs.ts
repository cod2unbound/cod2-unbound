import { pageEnv } from "./env.ts"
import { crashFiles, lastMinuteFiles, logFolder, logName } from "./session-log.ts"

// Reads what the last games left behind: the log of the last one, and the reports of those that stopped by themselves.

interface LogEnvironment {
  readonly Cod2Fs: Pick<typeof Cod2Fs, "opfsHomeDir">
}

async function logPlace(env: LogEnvironment): Promise<FileSystemDirectoryHandle | null> {
  try {
    return await (await env.Cod2Fs.opfsHomeDir(false)).getDirectoryHandle(logFolder)
  } catch {
    return null
  }
}

/** The last game's log, or null when none was kept. */
export async function lastLog(env: LogEnvironment = pageEnv): Promise<File | null> {
  try {
    const file = await (await (await logPlace(env))?.getFileHandle(logName))?.getFile()
    return file && file.size > 0 ? file : null
  } catch {
    return null
  }
}

async function kept(env: LogEnvironment, names: RegExp): Promise<ReadonlyArray<File>> {
  const files: Array<File> = []
  const place = await logPlace(env)
  if (place) {
    for await (const [name, entry] of place.entries()) {
      if (entry.kind === "file" && names.test(name)) {
        files.push(await entry.getFile())
      }
    }
  }
  return files.toSorted((left, right) => (left.name < right.name ? 1 : -1))
}

/** Newest first. */
export const crashReports = async (env: LogEnvironment = pageEnv): Promise<ReadonlyArray<File>> =>
  kept(env, crashFiles)
/** What the game kept of the minutes before an error or a crash, newest first. */
export const lastMinutes = async (env: LogEnvironment = pageEnv): Promise<ReadonlyArray<File>> =>
  kept(env, lastMinuteFiles)

const longestCopy = 256 * 1024
/** The end of a log, from a whole line on, short enough for a window or the clipboard. */
export async function logEnd(file: Blob): Promise<string> {
  const text = await file.slice(-longestCopy).text()
  return file.size > longestCopy ? text.slice(text.indexOf("\n") + 1) : text
}
