import { compareText, utf8Bytes, utf8Text } from "./bytes.ts"
import { isSafeFileName } from "./file-name.ts"
import type { HostedContent, HostedFile } from "./hosted-content.ts"
import {
  activeMod,
  customMaps,
  fileSize,
  hostedFileId,
  missingModMessage,
  modNamed,
  modsOf,
  serverGameTypes,
} from "./hosted-content.ts"
import type { HostedServer } from "./hosted-server.ts"
import { gameTypes, hostedMaps } from "./hosted-server.ts"
import { isMapName } from "./hosting-config.ts"
import { IwdDirectory } from "./iwd-directory.ts"
import type { JsonValue } from "./json.ts"
import { isObject, isJsonArray, member, parseJson } from "./json.ts"
import { cleanLine, firstCharacters, withoutColors } from "./text.ts"

// Which archives and mod folders a hosted server can take, and what is in them. Nothing here copies a file.

export type HostingFileFailure =
  | "notArchive"
  | "badName"
  | "stock"
  | "noArchives"
  | "badFolder"
  | "room"
  | "tooMuch"
  | "unsafePath"
  | "nameClash"
  | "longPath"
  | "inUse"
  | "changed"

export class HostingFileError extends Error {
  override readonly name = "HostingFileError"
  readonly failure: HostingFileFailure
  readonly title: string
  readonly detail: string

  /** `left` is what the browser still allows this site, which says nothing about the free space on the disk. */
  constructor(failure: HostingFileFailure, file: string, needed = 0, left = 0) {
    const title = titles[failure](file)
    const detail = failure === "room" ? roomDetail(needed, left) : detailOf(failure, file)
    super(`${title} ${detail}`)
    this.failure = failure
    this.title = title
    this.detail = detail
  }
}

const titles: Readonly<Record<HostingFileFailure, (name: string) => string>> = {
  notArchive: (name) => `“${name}” isn’t a game archive.`,
  badName: (name) => `“${name}” has a name players’ games can’t download.`,
  stock: (name) => `“${name}” is one of the game’s own archives.`,
  noArchives: (name) => `The folder “${name}” has no .iwd files in it.`,
  badFolder: (name) => `“${name}” can’t be a mod folder’s name.`,
  room: (name) => `There isn’t room in this browser for “${name}”.`,
  tooMuch: (name) => `The folder “${name}” holds more than a mod does.`,
  unsafePath: (name) => `The game can’t use the name “${name}”.`,
  nameClash: (name) => `Two of the files are named “${name}” to the game.`,
  longPath: (name) => `A path inside “${name}” is too long for the game.`,
  inUse: (name) => `“${name}” is in use.`,
  changed: (name) => `“${name}” changed while it was being copied.`,
}

const roomDetail = (needed: number, left: number): string =>
  needed > left
    ? `It needs ${fileSize(needed)}, and this browser has ${left > 0 ? fileSize(left) : "no room"} left for this site. Nothing was copied.`
    : `It needs ${fileSize(needed)}, and the space ran out during the copy. Nothing of it was kept. Free some space on this computer, then try again.`

function detailOf(failure: Exclude<HostingFileFailure, "room">, name: string): string {
  switch (failure) {
    case "notArchive":
      return hasIwdEnding(name)
        ? "It can’t be read as an .iwd file. Nothing was copied."
        : "Open it on your computer and add the .iwd files inside it. Nothing was copied."
    case "badName":
      return "Rename it with letters, digits and underscores only, then add it again. Nothing was copied."
    case "stock":
      return "Every server already has it. Nothing was copied."
    case "noArchives":
      return "The game only loads a mod folder that holds at least one .iwd file. Nothing was copied."
    case "badFolder":
      return serverFolders.includes(name.toLowerCase())
        ? "Add the .iwd files inside it instead. Nothing was copied."
        : "Rename the folder with letters, digits and underscores only, then add it again. Nothing was copied."
    case "tooMuch":
      return "Choose the mod’s own folder, the one with its .iwd files at the top. Nothing was copied."
    case "unsafePath":
      return "Rename it, then add it again. Nothing was copied."
    case "nameClash":
      return "The game reads names that differ only in capital letters as the same name. Rename one of them, then add it again. Nothing was copied."
    case "longPath":
      return "Shorten the names of the folders and files inside it, then add it again. Nothing was copied."
    case "inUse":
      return "Stop the server, then try again. Nothing was changed."
    case "changed":
      return "Another program may still be saving it. Wait until it has finished, then add it again. Nothing was copied."
  }
}

const modLimits = { files: 2000, bytes: 8_000_000_000 }

/** Folders that every game or server folder has already. */
const serverFolders: ReadonlyArray<string> = ["main", "logs", "user"]
/** Folders that the launchers keep their own files in, on every platform a mod can come from. */
export const launcherFolders: ReadonlyArray<string> = [
  "hosting",
  "cod2x",
  "shaders",
  "shaders-previous",
  "steam",
  "tmp",
  "logs",
  "directory",
  "map-artwork-v1",
  "map-plans-v1",
  "user",
  "launcher",
]

export const hasIwdEnding = (name: string): boolean => name.toLowerCase().endsWith(".iwd")

export const isStockArchive = (name: string): boolean =>
  (typeof COD2_CODX_147 === "boolean" && COD2_CODX_147
    ? /^(iw_\d{2}|localized_[a-z]+_iw\d{2}|iw_CoD2x_0[12]|localized_CoD2x_01)\.iwd$/i
    : /^(iw_\d{2}|localized_[a-z]+_iw\d{2}|iw_CoD2x_01)\.iwd$/i
  ).test(name)

/** Whether players' games can download an archive of this name. The game's path buffer has 64 bytes, and a downloaded
 *  copy may get nine more characters before its ending. */
export const isArchiveName = (name: string, folder = "main"): boolean =>
  /^[A-Za-z0-9_-][A-Za-z0-9_.-]*\.iwd$/i.test(name) &&
  folder.length + 1 + name.length + 9 <= 63 &&
  isSafeFileName(name)

export const isModFolder = (name: string): boolean =>
  /^[A-Za-z0-9_-]{1,32}$/.test(name) &&
  isSafeFileName(name) &&
  ![...serverFolders, ...launcherFolders].includes(name.toLowerCase())

function checkArchiveName(name: string, folder?: string): void {
  if (isStockArchive(name)) {
    throw new HostingFileError("stock", name)
  }
  if (!isArchiveName(name, folder)) {
    throw new HostingFileError("badName", name)
  }
}

const inFolder = (names: ReadonlyArray<string>, folder: string, ending: string): ReadonlyArray<string> => {
  const found = new Set<string>()
  for (const entry of names) {
    const name = entry.toLowerCase()
    if (name.startsWith(folder) && name.endsWith(ending)) {
      const stem = name.slice(folder.length, -ending.length)
      if (isMapName(stem)) {
        found.add(stem)
      }
    }
  }
  return [...found].sort(compareText)
}

const mapsIn = (archive: IwdDirectory): ReadonlyArray<string> =>
  inFolder(archive.names, "maps/mp/", ".d3dbsp")
const gameTypesIn = (archive: IwdDirectory): ReadonlyArray<string> =>
  inFolder(archive.names, "maps/mp/gametypes/", ".gsc").filter(
    (type) => !type.startsWith("_") && !gameTypes.some(({ id }) => id === type)
  )

/** The words of one of the game's text files: quoted, or apart by spaces and braces. */
const wordsOf = (text: string): ReadonlyArray<string> =>
  [...text.matchAll(/"([^"]*)"?|([^\s{}"]+)/g)].map(([, quoted, plain = ""]) => quoted ?? plain)

/** A name to show, or null for one that is empty, long or only a key into the game's translations. */
function readable(text: string | undefined): string | null {
  const name = cleanLine(text ?? "")
  return name === "" || firstCharacters(name, 40) !== name || /^[A-Z0-9_]+$/.test(name) ? null : name
}

/** Adds the names that an archive gives its maps and these game types. */
async function readNames(
  archive: IwdDirectory,
  types: ReadonlyArray<string>,
  names: Map<string, string>
): Promise<void> {
  for (const type of types) {
    const title = readable(wordsOf((await archive.text(`maps/mp/gametypes/${type}.txt`, 1023)) ?? "")[0])
    if (title !== null) {
      names.set(type, title)
    }
  }
  for (const entry of archive.names.filter((name) => /^mp\/.*\.arena$/is.test(name))) {
    const words = wordsOf((await archive.text(entry)) ?? "")
    let map: string | null = null
    for (let index = 0; index + 1 < words.length; index++) {
      const word = words[index].toLowerCase()
      if (word === "map") {
        map = words[index + 1].toLowerCase()
      }
      const title = map !== null && word === "longname" ? readable(words[index + 1]) : null
      // “Beltot, France”: players know the place, so the country stays out.
      if (map !== null && title !== null) {
        names.set(map, title.split(",").find(Boolean)?.trim() ?? title)
      }
    }
  }
}

/** An archive with maps, as it would stand in the server's main folder. */
export async function inspectArchive(name: string, file: Blob): Promise<HostedFile> {
  if (!hasIwdEnding(name)) {
    throw new HostingFileError("notArchive", name)
  }
  checkArchiveName(name)
  const archive = await IwdDirectory.open(file)
  if (archive === null) {
    throw new HostingFileError("notArchive", name)
  }
  const names = new Map<string, string>()
  await readNames(archive, [], names)
  return {
    kind: "map",
    name,
    copied: [name],
    maps: mapsIn(archive),
    archives: [name],
    bytes: file.size,
    archiveBytes: file.size,
    gameTypes: [],
    title: "",
    names,
  }
}

export interface FolderFile {
  /** The path inside the chosen folder, with '/'. */
  readonly path: string
  readonly file: Blob
}

/** A mod folder. Hidden files in it stay behind. */
export async function inspectMod(
  name: string,
  files: Iterable<FolderFile> | AsyncIterable<FolderFile>
): Promise<HostedFile> {
  if (!isModFolder(name)) {
    throw new HostingFileError("badFolder", name)
  }
  const seen = new Set<string>()
  const copied: Array<string> = []
  const archives: Array<{ name: string; directory: IwdDirectory }> = []
  let [bytes, archiveBytes, title] = [0, 0, ""]
  for await (const { path, file } of files) {
    const parts = path.split("/")
    const leaf = parts.at(-1) ?? ""
    if (parts.some((part) => part.startsWith("."))) {
      continue
    }
    if (!parts.every(isSafeFileName)) {
      throw new HostingFileError("unsafePath", leaf)
    }
    if (seen.has(path.toLowerCase())) {
      throw new HostingFileError("nameClash", leaf)
    }
    seen.add(path.toLowerCase())
    if (utf8Bytes(`@user/${name}/${path}`).length > 255) {
      throw new HostingFileError("longPath", name)
    }
    copied.push(path)
    bytes += file.size
    if (copied.length > modLimits.files || bytes > modLimits.bytes) {
      throw new HostingFileError("tooMuch", name)
    }
    if (path === "description.txt") {
      title = await modTitle(file)
    }
    if (parts.length > 1 || !hasIwdEnding(leaf)) {
      continue
    }
    checkArchiveName(leaf, name)
    const directory = await IwdDirectory.open(file)
    if (directory === null) {
      throw new HostingFileError("notArchive", leaf)
    }
    archives.push({ name: leaf, directory })
    archiveBytes += file.size
  }
  if (archives.length === 0) {
    throw new HostingFileError("noArchives", name)
  }
  // The game reads its archives in this order, and the last name it finds is the one it shows.
  archives.sort((left, right) => compareText(left.name, right.name))
  const all = (list: (archive: IwdDirectory) => ReadonlyArray<string>): ReadonlyArray<string> =>
    [...new Set(archives.flatMap(({ directory }) => list(directory)))].toSorted(compareText)
  const types = all(gameTypesIn)
  const names = new Map<string, string>()
  for (const { directory } of archives) {
    await readNames(directory, types, names)
  }
  return {
    kind: "mod",
    name,
    copied: copied.toSorted(compareText),
    maps: all(mapsIn),
    archives: archives.map((archive) => archive.name),
    bytes,
    archiveBytes,
    gameTypes: types,
    title,
    names,
  }
}

/** The mod's own name: the first line of its description, as much of it as the game reads. */
async function modTitle(file: Blob): Promise<string> {
  const text = utf8Text(new Uint8Array(await file.slice(0, 48).arrayBuffer()))
  return cleanLine(withoutColors(text.split(/[\n\v\f\r\u0085\u2028\u2029]/).find(Boolean) ?? ""))
}

/** The question before a file takes the place of one with the same name. */
export const replaceQuestion = (file: HostedFile, there: HostedFile) => ({
  title: `Replace “${file.name}” on this server?`,
  message:
    `This server already has ${file.kind === "mod" ? "a mod folder" : "a file"} with that name. ` +
    `The one you chose is ${fileSize(file.bytes)}; the one there is ${fileSize(there.bytes)}.`,
})

export interface HostedChange {
  readonly server: HostedServer
  readonly content: HostedContent
}

/** The server with a file that was copied, in the place of one with the same name. A first mod becomes the server's. */
export function withFile(server: HostedServer, content: HostedContent, file: HostedFile): HostedChange {
  const next = [...content.filter((item) => hostedFileId(item) !== hostedFileId(file)), file]
  const chooses = file.kind === "mod" && (server.mod === "" || missingModMessage(server, next) !== null)
  return { server: chooses ? { ...server, mod: file.name } : server, content: next }
}

/** The server without a file, and without the maps and the game type that only this file brought. */
export function withoutFile(server: HostedServer, content: HostedContent, file: HostedFile): HostedChange {
  const next = content.filter((item) => hostedFileId(item) !== hostedFileId(file))
  const left =
    file.kind === "mod" && server.mod.toLowerCase() === file.name.toLowerCase()
      ? { ...server, mod: "" }
      : server
  const playable = new Set([...hostedMaps, ...customMaps(left, next).map(({ map }) => map.toLowerCase())])
  const maps = left.maps.filter((map) => playable.has(map.toLowerCase()))
  return {
    server: { ...withKnownType(left, next), maps: maps.length === 0 ? ["mp_toujane"] : maps },
    content: next,
  }
}

const withKnownType = (server: HostedServer, content: HostedContent): HostedServer =>
  serverGameTypes(server, content).some(({ id }) => id === server.gameType)
    ? server
    : { ...server, gameType: "tdm" }

/** The server with another mod, or none for an empty name. */
export function withMod(server: HostedServer, content: HostedContent, mod: string): HostedServer {
  if (server.rules !== "public" || (mod !== "" && modNamed(content, mod) === null)) {
    return server
  }
  return withKnownType({ ...server, mod }, content)
}

/** The mod that an open form keeps when the server's files changed behind it. */
export function modInForm(chosen: string, before: HostedContent, after: HostedContent): string {
  if (chosen !== "" && modNamed(after, chosen) !== null) {
    return chosen
  }
  if (chosen !== "" && modNamed(before, chosen) !== null) {
    return ""
  }
  return modsOf(after).find((mod) => modNamed(before, mod.name) === null)?.name ?? chosen
}

/** Whether a server can start: with its mod in place, or without one. */
export const isReadyToStart = (server: HostedServer, content: HostedContent): boolean =>
  server.mod === "" || server.rules !== "public" || activeMod(server, content) !== null

// The saved record of the files that the launcher copied, custom-files.json.

export const writeHostedContent = (content: HostedContent): Uint8Array =>
  utf8Bytes(
    JSON.stringify({
      version: 1,
      files: content.map((file) => ({ ...file, names: Object.fromEntries(file.names) })),
    })
  )

/** The files of a saved record. One that could not have been written here is left out; a damaged record has none. */
export function readHostedContent(data: Uint8Array): HostedContent {
  let record: JsonValue
  try {
    record = parseJson(data)
  } catch {
    return []
  }
  const files = member(record, "version") === 1 ? member(record, "files") : null
  const seen = new Set<string>()
  return (isJsonArray(files) ? files : []).map(savedFile).filter((file): file is HostedFile => {
    if (file === null || seen.has(hostedFileId(file))) {
      return false
    }
    seen.add(hostedFileId(file))
    return true
  })
}

function savedFile(value: JsonValue): HostedFile | null {
  const texts = (name: string): ReadonlyArray<string> | null => {
    const list = member(value, name)
    return Array.isArray(list) && list.every((item: JsonValue) => typeof item === "string") ? list : null
  }
  const size = (name: string): number => {
    const found = member(value, name)
    return typeof found === "number" && Number.isSafeInteger(found) ? Math.max(0, found) : 0
  }
  const [kind, name, copied, archives] = [
    member(value, "kind"),
    member(value, "name"),
    texts("copied"),
    texts("archives"),
  ]
  if (typeof name !== "string" || copied === null || archives === null) {
    return null
  }
  if (new Set(copied.map((path) => path.toLowerCase())).size !== copied.length) {
    return null
  }
  if (kind === "map") {
    if (!isArchiveName(name) || isStockArchive(name) || copied.length !== 1 || copied[0] !== name) {
      return null
    }
  } else if (
    kind !== "mod" ||
    !isModFolder(name) ||
    copied.length > modLimits.files ||
    !copied.every((path) => path.split("/").every(isSafeFileName))
  ) {
    return null
  }
  const [title, names] = [member(value, "title"), member(value, "names")]
  return {
    kind,
    name,
    copied,
    archives,
    maps: texts("maps") ?? [],
    gameTypes: texts("gameTypes") ?? [],
    bytes: size("bytes"),
    archiveBytes: size("archiveBytes"),
    title: typeof title === "string" ? title : "",
    names: new Map(
      isObject(names)
        ? Object.entries(names).filter((entry): entry is [string, string] => typeof entry[1] === "string")
        : []
    ),
  }
}
