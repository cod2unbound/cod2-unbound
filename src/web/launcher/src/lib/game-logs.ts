import { pageEnv } from "./env.ts"
import { crashFiles, logFolder, logName } from "./session-log.ts"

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

/** Newest first. */
export async function crashReports(env: LogEnvironment = pageEnv): Promise<readonly File[]> {
  const files: File[] = []
  const place = await logPlace(env)
  if (place) for await (const [name, entry] of place.entries())
    if (entry.kind === "file" && crashFiles.test(name)) files.push(await (entry as FileSystemFileHandle).getFile())
  return files.toSorted((left, right) => (left.name < right.name ? 1 : -1))
}

const longestCopy = 256 * 1024
/** The end of a log, from a whole line on, short enough for a window or the clipboard. */
export async function logEnd(file: Blob): Promise<string> {
  const text = await file.slice(-longestCopy).text()
  return file.size > longestCopy ? text.slice(text.indexOf("\n") + 1) : text
}
