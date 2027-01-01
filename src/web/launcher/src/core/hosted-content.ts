import type { HostedServer } from "./hosted-server.ts"
import { gameTypes, gameTypeTitle, hostedMaps, stockMap, tidyName } from "./hosted-server.ts"
import { isStockMap, mapKey, mapName } from "./maps.ts"
import { cleanLine, firstCharacters } from "./text.ts"

// The custom maps and mods of a hosted server, and what its page says about them.

export interface HostedFile {
  readonly kind: "map" | "mod"
  /** The archive's file name, or the mod's folder. */
  readonly name: string
  /** What was copied, relative to main or to the mod's folder. */
  readonly copied: ReadonlyArray<string>
  readonly maps: ReadonlyArray<string>
  readonly archives: ReadonlyArray<string>
  readonly bytes: number
  readonly archiveBytes: number
  readonly gameTypes: ReadonlyArray<string>
  /** What the mod calls itself, empty when it doesn't say. */
  readonly title: string
  /** The names that the files give their maps and game types, by lower-case key. */
  readonly names: ReadonlyMap<string, string>
}

export type HostedContent = ReadonlyArray<HostedFile>

export const hostedFileId = (file: Pick<HostedFile, "kind" | "name">): string =>
  `${file.kind}:${file.name.toLowerCase()}`
export const modsOf = (content: HostedContent): ReadonlyArray<HostedFile> =>
  content.filter((file) => file.kind === "mod")
export const mapArchivesOf = (content: HostedContent): ReadonlyArray<HostedFile> =>
  content.filter((file) => file.kind === "map")
export const modNamed = (content: HostedContent, folder: string): HostedFile | null =>
  modsOf(content).find((file) => file.name.toLowerCase() === folder.toLowerCase()) ?? null

export const hostedFileTitle = (file: HostedFile): string =>
  file.kind === "map" ? file.name : file.title || tidyName(file.name)

export function hostedFileBadge(file: HostedFile): string {
  if (file.kind === "mod") {
    return "Mod"
  }
  if (file.maps.length === 0) {
    return "Archive"
  }
  return file.maps.length === 1 ? "Map" : "Map pack"
}

export function hostedFileDetail(file: HostedFile): string {
  const maps = file.maps.map((map) => file.names.get(map.toLowerCase()) ?? mapName(map)).join(", ")
  if (file.kind === "map") {
    return maps || "No maps inside"
  }
  const types = file.gameTypes.map((type) => modTypeTitle(file, type)).join(", ")
  return [`Folder ${file.name}`, types && `game types ${types}`, maps && `maps ${maps}`]
    .filter(Boolean)
    .join(" · ")
}

const modTypeTitle = (mod: HostedFile | null, type: string): string =>
  mod?.names.get(type.toLowerCase()) ?? gameTypeTitle(type)

/** A map's name as one of the files gives it, or else by its key. */
export const hostedMapName = (content: HostedContent, map: string): string =>
  content.map((file) => file.names.get(map.toLowerCase())).find((name) => name !== undefined) ??
  mapName(stockMap(map))

/** The mod a server starts with. Match rules bring their own. */
export const activeMod = (server: HostedServer, content: HostedContent): HostedFile | null =>
  server.rules === "public" ? modNamed(content, server.mod) : null

export const missingModMessage = (server: HostedServer, content: HostedContent): string | null =>
  server.rules === "public" && server.mod !== "" && activeMod(server, content) === null
    ? `${tidyName(server.mod)} isn’t in this server’s folder any more. Add it again in Custom files, or choose None.`
    : null

export function modDetail(server: HostedServer, content: HostedContent): string {
  const missing = missingModMessage(server, content)
  if (missing !== null) {
    return missing
  }
  if (server.rules !== "public") {
    return "Set by the competitive rules."
  }
  if (modsOf(content).length === 0) {
    return "Add a mod in Custom files to choose it here."
  }
  if (server.mod === "") {
    return "The server starts without a mod."
  }
  return "The server starts with this mod. Its game types join the list under Game type."
}

/** What the server loads: every map archive, and the mod it starts with. */
function playableFiles(server: HostedServer, content: HostedContent): HostedContent {
  const mod = activeMod(server, content)
  return mod === null ? mapArchivesOf(content) : [...mapArchivesOf(content), mod]
}

export interface CustomMap {
  readonly map: string
  readonly file: string
}

export function customMaps(server: HostedServer, content: HostedContent): ReadonlyArray<CustomMap> {
  const seen = new Set(hostedMaps)
  const found: Array<CustomMap> = []
  for (const file of playableFiles(server, content)) {
    for (const map of file.maps) {
      if (seen.has(map.toLowerCase())) {
        continue
      }
      seen.add(map.toLowerCase())
      found.push({ map, file: file.name })
    }
  }
  return found
}

export const serverGameTypes = (
  server: HostedServer,
  content: HostedContent
): ReadonlyArray<{ id: string; title: string }> => {
  const mod = activeMod(server, content)
  return [...gameTypes.map((type) => type.id), ...(mod?.gameTypes ?? [])].map((id) => ({
    id,
    title: modTypeTitle(mod, id),
  }))
}

const units = ["bytes", "KB", "MB", "GB", "TB", "PB"]

export function fileSize(bytes: number): string {
  if (bytes <= 0) {
    return "Zero KB"
  }
  if (bytes < 1000) {
    return bytes === 1 ? "1 byte" : `${bytes} bytes`
  }
  let unit = 0
  while (unit + 1 < units.length && bytes >= 1000 ** (unit + 1)) {
    unit++
  }
  for (;;) {
    const digits = Math.min(unit - 1, 2)
    // Whole steps, so that a half is one in decimals too.
    const step = 1000 ** unit / 10 ** digits
    const steps = Math.floor((bytes + step / 2) / step)
    if (steps < 1000 * 10 ** digits || unit + 1 === units.length) {
      return `${steps / 10 ** digits} ${units[unit]}`
    }
    unit++
  }
}

export const fileCount = (count: number): string => (count === 1 ? "1 file" : `${count} files`)

const archiveCount = (content: HostedContent): number =>
  content.reduce((sum, file) => sum + file.archives.length, 0)
const byteCount = (content: HostedContent): number => content.reduce((sum, file) => sum + file.bytes, 0)

export const contentSummary = (content: HostedContent): string =>
  content.length === 0 ? "None" : `${fileCount(archiveCount(content))} · ${fileSize(byteCount(content))}`

export function contentFooter(content: HostedContent): string {
  const copied = "Added files are copied into this server’s own folder. Your game folder is never changed."
  return content.length === 0
    ? copied
    : `${fileCount(archiveCount(content))}, ${fileSize(byteCount(content))}. ${copied}`
}

function downloadsOf(server: HostedServer, content: HostedContent): { files: number; bytes: number } {
  const playable = playableFiles(server, content)
  return { files: archiveCount(playable), bytes: playable.reduce((sum, file) => sum + file.archiveBytes, 0) }
}

/** The most a game server sends one player, in bytes a second: a limit of the game's own network protocol. */
const serverRate = 25_000

const count = (value: number, unit: string): string => `${value} ${unit}${value === 1 ? "" : "s"}`

/** How long one player waits, at best, for these bytes from the server itself, in steps that suit the length:
 *  whole minutes under ten, five under an hour, ten from there. */
export function downloadWait(bytes: number, rate = serverRate): { words: string; underAMinute: boolean } {
  const minute = rate * 60
  if (bytes < minute) {
    return { words: "less than a minute", underAMinute: true }
  }
  const step = bytes < 10 * minute ? 1 : bytes < 60 * minute ? 5 : 10
  const minutes = Math.floor((bytes + (step * minute) / 2) / (step * minute)) * step

  const rest = minutes % 60 === 0 ? "" : ` ${count(minutes % 60, "minute")}`
  return {
    words: minutes < 60 ? count(minutes, "minute") : count(Math.floor(minutes / 60), "hour") + rest,
    underAMinute: false,
  }
}

function waitForEach(bytes: number, rate?: number): string {
  if (bytes <= 0) {
    return ""
  }
  const { words, underAMinute } = downloadWait(bytes, rate)
  return underAMinute ? `, ${words} each` : `, at least ${words} each`
}

export interface DownloadAddress {
  /** The address the server's config carries. Null for none, or for one that has a problem. */
  readonly address: string | null
  readonly problem: string | null
}

/** The web address where players get a server's files, faster than from the server. */
export function checkDownloadAddress(text: string): DownloadAddress {
  const example = "https://maps.example.net/cod2"
  const refused = (problem: string): DownloadAddress => ({
    address: null,
    problem: `${problem}, for example ${example}`,
  })
  const address = text.trim().replace(/\/+$/, "")
  if (text.trim() === "") {
    return { address: null, problem: null }
  }
  if (!/^https?:\/\//i.test(text.trim())) {
    return refused("Start the address with http:// or https://")
  }
  if (address.length > 200 || !/^[!-~]*$/.test(address) || /["';\\]/.test(address)) {
    return refused("A web address has no spaces, quotes or semicolons")
  }
  const [, host = ""] = /^https?:\/\/([^/?#]*)/i.exec(address) ?? []
  if (host === "" || host.includes("@") || /[?#]/.test(address) || !URL.canParse(address)) {
    return refused("Put the site’s name after the http:// or https://")
  }
  return { address, problem: null }
}

/** The text under the web address while it has no problem. */
export function downloadAddressDetail(
  server: HostedServer,
  content: HostedContent,
  rate = serverRate
): string {
  const { bytes } = downloadsOf(server, content)
  if (!server.allowDownload || bytes <= 0) {
    return "Optional, and much faster than the server. Put the same files there, in the same folders."
  }
  if (checkDownloadAddress(server.downloadAddress).address !== null) {
    return "Players download from here, as fast as this address sends. Keep the same files there, in the same folders."
  }
  const { words, underAMinute } = downloadWait(bytes, rate)
  if (rate > serverRate) {
    return `Without one, they come from here while the server runs: ${underAMinute ? "" : "about "}${words} for each player on an ordinary home connection.`
  }
  return (
    `Without one, each player waits ${underAMinute ? "" : "at least "}${words}: a game server sends no more than ${rate / 1000} KB a second. ` +
    "Put the same files on a web server, in the same folders."
  )
}

const downloadsOff = "Players need these files already to join."

export function downloadsLine(server: HostedServer, content: HostedContent, rate?: number): string {
  if (!server.allowDownload) {
    return downloadsOff
  }
  const { files, bytes } = downloadsOf(server, content)
  const sentence = `Players who don’t have them download ${fileCount(files)}, ${fileSize(bytes)}`
  return server.rules === "zpam"
    ? `${sentence}, from this server${waitForEach(bytes, rate)}. zPAM’s own files still come from cod2x.me.`
    : `${sentence}.`
}

export function runningLine(server: HostedServer, content: HostedContent, rate?: number): string | null {
  if (content.length === 0) {
    return null
  }
  const mod = activeMod(server, content)
  const { files, bytes } = downloadsOf(server, content)
  const runs = `Runs ${mod === null ? "" : `the mod ${hostedFileTitle(mod)} `}with ${files} custom ${files === 1 ? "file" : "files"}, ${fileSize(bytes)}.`
  if (!server.allowDownload) {
    return `${runs} ${downloadsOff}`
  }
  const fromAddress =
    server.rules === "public" && checkDownloadAddress(server.downloadAddress).address !== null
  return `${runs} Players who don’t have them download them from ${fromAddress ? "your web address" : `this server${waitForEach(bytes, rate)}`}.`
}

/** What a server in the list runs beyond the game's own files. */
export function customServerLine(mod: string, map: string, allowsDownload = false): string | null {
  const modTitle = firstCharacters(cleanLine(mod), 32)
  const key = mapKey(map)
  const parts = [
    modTitle && `the mod ${modTitle}`,
    key !== null && !isStockMap(key) && `the custom map ${mapName(map)}`,
  ].filter(Boolean)
  if (parts.length === 0) {
    return null
  }
  return `Runs ${parts.join(" and ")}.${allowsDownload ? " The game downloads what you don’t have when you join." : ""}`
}
