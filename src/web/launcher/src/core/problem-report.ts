import { compareText, latin1, sameBytes, utf8Bytes, utf8Text } from "./bytes.ts"
import { safePassword, serverConfigName } from "./hosting-config.ts"
import { IwdDirectory } from "./iwd-directory.ts"
import { carriesKey, passwordsIn } from "./log-filter.ts"
import { configNames, configPasswords, ReportBlanker } from "./problem-report-blanker.ts"
import type { ReportContents } from "./problem-report-words.ts"
import { aboutReport, reportRows, reportStamp, reportWords } from "./problem-report-words.ts"
import { zipFile } from "./zip.ts"

// Save Problem Report…: blanks what the page gathered and packs it. Only blanked text goes into the file. The CD key
// is not on the list of what is read; the page says no more than whether one is stored.

export interface ReportFile {
  readonly name: string
  readonly modified: Date
  /** Null for a file that couldn't be read. It is listed. */
  readonly data: Uint8Array | null
}

export interface ReportServer {
  readonly name: string
  readonly joinPassword: string
  readonly adminPassword: string
  readonly config: ReportFile | null
  readonly logs: ReadonlyArray<ReportFile>
}

export interface ReportInput {
  /** “CoD2 Unbound 0.6.0” */
  readonly release: string
  /** “Safari 27 on macOS” */
  readonly system: string
  /** The version and graphics lines that Copy Version Info copies. */
  readonly details: string
  readonly keyStored: boolean
  /** The game archives the launcher needs, null for one that is missing. */
  readonly archives: ReadonlyArray<{ readonly name: string; readonly bytes: number | null }>
  /** The extra launch options, which can set a password. */
  readonly launchOptions: string
  /** Newest first. */
  readonly logs: ReadonlyArray<ReportFile>
  /** What the game kept of the minutes before an error or a crash. */
  readonly lastMinutes: ReadonlyArray<ReportFile>
  readonly crashes: ReadonlyArray<ReportFile>
  readonly servers: ReadonlyArray<ReportServer>
  readonly loadouts: ReadonlyArray<{ readonly name: string; readonly config: ReportFile }>
  /** The launcher's own JSON files: its settings and the list of servers. */
  readonly settings: ReadonlyArray<ReportFile>
}

export interface ProblemReport {
  readonly data: Uint8Array
  readonly contents: ReportContents
}

export interface ReportOptions {
  readonly now?: Date
  /** Called with the place of each step in reportSteps as it begins. */
  readonly progress?: (step: number) => void
  readonly signal?: AbortSignal
}

const logLimit = 4 * 1024 * 1024
const settingsLimit = 4 * 1024 * 1024
const sessionLimit = 10

/** The engine writes its configs in single bytes; the launcher writes a server's in UTF-8. */
function configText(data: Uint8Array): string {
  try {
    return new TextDecoder("utf-8", { fatal: true, ignoreBOM: true }).decode(data)
  } catch {
    return latin1(data)
  }
}

/** A log's last bytes, from a whole line on. */
function endOf(data: Uint8Array): { text: string; cut: boolean } {
  if (data.length <= logLimit) {
    return { text: utf8Text(data), cut: false }
  }
  const end = data.subarray(data.length - logLimit)
  return { text: utf8Text(end.subarray(end.indexOf(10) + 1)), cut: true }
}

const small = (file: ReportFile | null): Uint8Array | null =>
  file?.data && file.data.length <= settingsLimit ? file.data : null

/** Everything that must be found in the files is read first: every password and every name in the game. */
function blankerFor(input: ReportInput): ReportBlanker {
  const configs = [
    ...input.loadouts
      .map((loadout) => small(loadout.config))
      .filter((data) => data !== null)
      .map(configText),
    input.launchOptions,
  ]
  const serverConfigs = input.servers
    .map((server) => small(server.config))
    .filter((data) => data !== null)
    .map(configText)
  const logs = [
    ...input.logs,
    ...input.lastMinutes,
    ...input.crashes,
    ...input.servers.flatMap((server) => server.logs),
  ].flatMap((file) => (file.data ? [endOf(file.data).text] : []))
  // The config holds a password without its spaces and quotes, so both forms are looked for.
  const saved = input.servers
    .flatMap((server) => [server.joinPassword, server.adminPassword])
    .flatMap((password) => [password, safePassword(password)])
  return new ReportBlanker(
    [...saved, ...[...configs, ...serverConfigs].flatMap(configPasswords), ...logs.flatMap(passwordsIn)],
    configs.flatMap(configNames)
  )
}

function factsText({ details, keyStored, archives }: ReportInput): string {
  const there = archives.filter((archive) => archive.bytes !== null).length
  return [
    details.trimEnd(),
    `CD key stored: ${keyStored ? "yes" : "no"}`,
    "",
    `Game archives: ${there} of ${archives.length}`,
    ...archives.map(({ name, bytes }) => `${name}: ${bytes === null ? "missing" : `${bytes} bytes`}`),
    "",
  ].join("\n")
}

/** Builds the file and reads it back. Rejects with the signal's reason when the player cancels. */
export async function problemReport(
  input: ReportInput,
  { now = new Date(), progress, signal }: ReportOptions = {}
): Promise<ProblemReport> {
  // A breath lets the page draw the step and hear Cancel.
  const breathe = async (): Promise<void> => {
    await new Promise<void>((resolve) => {
      setTimeout(resolve)
    })
    signal?.throwIfAborted()
  }
  const step = (place: number): Promise<void> => {
    progress?.(place)
    return breathe()
  }
  await step(0)
  const blanker = blankerFor(input)
  const entries: Array<{ name: string; data: Uint8Array; modified: Date }> = []
  const shortened: Array<string> = []
  const unread: Array<string> = []
  const withheld: Array<string> = []
  const used = new Set([reportWords.aboutName])

  // Two servers may share a name, and two names may blank to one.
  const unique = (path: string): string => {
    const [, start = path, ending = ""] = /^(.*)(\.[^./]*)$/s.exec(path) ?? []
    let result = path
    for (let number = 2; used.has(result.toLowerCase()); number++) {
      result = `${start} ${number}${ending}`
    }
    used.add(result.toLowerCase())
    return result
  }
  const add = (path: string, text: string, modified: Date): string | null => {
    const name = unique(path)
    if (carriesKey(text)) {
      withheld.push(name)
      return null
    }
    entries.push({ name, data: utf8Bytes(text), modified })
    return name
  }
  const addFile = (path: string, file: ReportFile, blank: (data: Uint8Array) => string): void => {
    const data = small(file)
    let text: string | null = null
    try {
      text = data && blank(data)
    } catch (error) {
      if (!(error instanceof SyntaxError)) {
        throw error
      }
    }
    if (text === null) {
      unread.push(unique(path))
    } else {
      add(path, text, file.modified)
    }
  }
  const addLog = (folder: string, file: ReportFile): void => {
    if (file.data === null) {
      unread.push(unique(folder + file.name))
      return
    }
    const { text, cut } = endOf(file.data)
    const name = add(folder + file.name, blanker.log(text), file.modified)
    if (name !== null && cut) {
      shortened.push(name)
    }
  }

  await step(1)
  const taken = new Set<string>()
  const servers = input.servers.map((server) => {
    const start = blanker.folderName(server.name, "Server")
    let folder = start
    for (let number = 2; taken.has(folder.toLowerCase()); number++) {
      folder = `${start} ${number}`
    }
    taken.add(folder.toLowerCase())
    return { ...server, folder }
  })
  add("facts.txt", blanker.text(factsText(input)), now)
  for (const file of input.settings) {
    addFile(`settings/${file.name}`, file, (data) => blanker.json(data))
  }
  for (const { name, config } of input.loadouts) {
    addFile(`settings/loadouts/${blanker.folderName(name, "Loadout")}/config_mp.cfg`, config, (data) =>
      blanker.config(configText(data))
    )
  }
  for (const { folder, config } of servers) {
    if (config !== null) {
      addFile(`settings/hosting/${folder}/${serverConfigName}`, config, (data) =>
        blanker.serverConfig(configText(data))
      )
    }
  }

  await step(2)
  const newest = (files: ReadonlyArray<ReportFile>): ReadonlyArray<ReportFile> =>
    files.toSorted((left, right) => compareText(right.name, left.name)).slice(0, sessionLimit)
  const logs = [
    ...newest(input.logs).map((file) => ({ folder: "logs/game/", file })),
    ...servers.flatMap((server) =>
      newest(server.logs).map((file) => ({ folder: `logs/servers/${server.folder}/`, file }))
    ),
    ...input.lastMinutes.map((file) => ({ folder: "logs/last-minute/", file })),
    ...input.crashes.map((file) => ({ folder: "logs/crash/", file })),
  ]
  for (const { folder, file } of logs) {
    await breathe()
    addLog(folder, file)
  }

  await step(3)
  const contents: ReportContents = {
    blanked: blanker.counts,
    files: entries.map((entry) => entry.name),
    shortened,
    unread,
    withheld,
  }
  const about = aboutReport(reportStamp(now), reportRows(input.release, input.system), contents)
  entries.push({ name: reportWords.aboutName, data: utf8Bytes(about), modified: now })
  const data = await zipFile(entries)

  await step(4)
  const directory = await IwdDirectory.open(new Blob([data as Uint8Array<ArrayBuffer>]))
  for (const entry of entries) {
    const text = await directory?.text(entry.name, Number.MAX_SAFE_INTEGER)
    if (typeof text !== "string" || !sameBytes(utf8Bytes(text), entry.data)) {
      throw new Error(reportWords.failedTitle)
    }
  }
  signal?.throwIfAborted()
  return { data, contents }
}
