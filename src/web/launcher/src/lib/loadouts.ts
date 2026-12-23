import type { DisplaySize } from "../core/game-settings.ts"
import { member, parseJson } from "../core/json.ts"
import { isProfileId } from "../core/profile.ts"
import { pageEnv } from "./env.ts"

// The loadouts as Home shows them: a name, the size of the picture, and which one the next game uses. Read straight
// from the folder, because the rules behind Configs are large and load only with that page.

export interface LoadoutChoice {
  readonly id: string
  readonly name: string
  /** Null when the loadout takes the size of the page. */
  readonly size: DisplaySize | null
  readonly inUse: boolean
}

interface LoadoutEnvironment {
  readonly Cod2Fs: Pick<typeof Cod2Fs, "opfsHomeDir">
}

/** The text of a file, or null when it isn't there. */
async function textOf(folder: FileSystemDirectoryHandle, name: string): Promise<string | null> {
  try {
    return await (await (await folder.getFileHandle(name)).getFile()).text()
  } catch (error) {
    if (error instanceof DOMException && error.name === "NotFoundError") return null
    throw error
  }
}

function displayName(metadata: string | null, id: string): string {
  try {
    const name = metadata === null ? undefined : member(parseJson(metadata), "displayName")
    return typeof name === "string" && name !== "" ? name : id
  } catch {
    return id
  }
}

/** The last r_mode the file sets, as the game reads it. */
function pictureSize(config: string): DisplaySize | null {
  const mode = [...config.matchAll(/^[ \t]*seta?[ \t]+r_mode[ \t]+"?([^"\s;]*)/gim)].at(-1)?.[1] ?? ""
  const [, width, height] = /^(\d{3,5})x(\d{3,5})$/.exec(mode) ?? []
  return width !== undefined && height !== undefined ? { width: Number(width), height: Number(height) } : null
}

export async function loadoutChoices(env: LoadoutEnvironment = pageEnv): Promise<LoadoutChoice[]> {
  const found: LoadoutChoice[] = []
  try {
    let players = await env.Cod2Fs.opfsHomeDir(false)
    for (const name of ["main", "players"]) players = await players.getDirectoryHandle(name)
    const active = (await textOf(players, "active.txt"))?.trim().toLowerCase()
    for await (const [id, entry] of players.entries()) {
      if (entry.kind !== "directory" || !isProfileId(id)) continue
      const folder = entry as FileSystemDirectoryHandle
      const config = await textOf(folder, "config_mp.cfg")
      // One that is still being copied carries this file and doesn't count yet.
      if (config === null || await textOf(folder, ".moving") !== null) continue
      found.push({ id, name: displayName(await textOf(folder, "studio.json"), id), size: pictureSize(config), inUse: id.toLowerCase() === active })
    }
  } catch (error) {
    if (!(error instanceof DOMException && error.name === "NotFoundError")) throw error
  }
  const order = new Intl.Collator(undefined, { numeric: true, sensitivity: "accent" })
  return found.sort((left, right) => order.compare(left.id, right.id))
}

/** The sizes the browser build can draw, from the list in r_dvars.c. With any other it takes the size of the page. */
const drawnSizes: ReadonlySet<string> = new Set([
  "640x480", "800x600", "1024x768", "1280x720", "1280x800", "1280x960", "1280x1024", "1366x768", "1440x900", "1600x900",
  "1680x1050", "1920x1080", "1920x1200", "2560x1080", "2560x1440", "2560x1600", "3440x1440", "3840x2160",
])
export const canDraw = ({ width, height }: DisplaySize): boolean => drawnSizes.has(`${width}x${height}`)

export const sizeWords = ({ width, height }: DisplaySize, between = " × "): string => `${width}${between}${height}`
