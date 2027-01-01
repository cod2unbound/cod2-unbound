import type { DisplaySize } from "../core/game-settings.ts"
import { isObject, member, parseJson } from "../core/json.ts"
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
  /** The player's name in it, or nothing. */
  readonly player: string
}

interface LoadoutEnvironment {
  readonly Cod2Fs: Pick<typeof Cod2Fs, "opfsHomeDir">
}

/** The text of a file, or null when it isn't there. */
async function textOf(folder: FileSystemDirectoryHandle, name: string): Promise<string | null> {
  try {
    return await (await (await folder.getFileHandle(name)).getFile()).text()
  } catch (error) {
    if (error instanceof DOMException && error.name === "NotFoundError") {
      return null
    }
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

const madeForServer = /^csconn[0-9a-f]{32}$/

async function sourceOf(players: FileSystemDirectoryHandle, copy: string): Promise<string | undefined> {
  try {
    const metadata = await textOf(await players.getDirectoryHandle(copy), "studio.json")
    const origin = metadata === null ? undefined : member(parseJson(metadata), "origin")
    const source = isObject(origin) ? member(origin, "source") : undefined
    return typeof source === "string" ? source.toLowerCase() : undefined
  } catch {
    return undefined
  }
}

/** The last r_mode the file sets, as the game reads it. */
function pictureSize(config: string): DisplaySize | null {
  const mode = [...config.matchAll(/^[ \t]*seta?[ \t]+r_mode[ \t]+"?([^"\s;]*)/gim)].at(-1)?.[1] ?? ""
  const [, width, height] = /^(\d{3,5})x(\d{3,5})$/.exec(mode) ?? []
  return width !== undefined && height !== undefined ? { width: Number(width), height: Number(height) } : null
}

/** The last name the file sets. The game writes its own stand-in out like a name. */
function playerName(config: string): string {
  const [, quoted, plain] =
    [...config.matchAll(/^[ \t]*seta?[ \t]+name[ \t]+(?:"([^"\r\n]*)"|([^\s;"]+))/gim)].at(-1) ?? []
  const name = (quoted ?? plain ?? "").trim()
  return name === unnamed ? "" : name
}

/** What the game calls a player without a name. */
export const unnamed = "Unknown Soldier"

export async function loadoutChoices(env: LoadoutEnvironment = pageEnv): Promise<Array<LoadoutChoice>> {
  const found: Array<LoadoutChoice> = []
  try {
    let players = await env.Cod2Fs.opfsHomeDir(false)
    for (const name of ["main", "players"]) {
      players = await players.getDirectoryHandle(name)
    }
    const chosen = (await textOf(players, "active.txt"))?.trim().toLowerCase()
    // While a game plays with a copy made for one server, the loadout in use is the one it was made of.
    const active =
      chosen !== undefined && madeForServer.test(chosen) ? await sourceOf(players, chosen) : chosen
    for await (const [id, entry] of players.entries()) {
      if (entry.kind !== "directory" || !isProfileId(id) || madeForServer.test(id)) {
        continue
      }
      const folder = entry
      const config = await textOf(folder, "config_mp.cfg")
      // One that is still being copied carries this file and doesn't count yet.
      if (config === null || (await textOf(folder, ".moving")) !== null) {
        continue
      }
      found.push({
        id,
        name: displayName(await textOf(folder, "studio.json"), id),
        size: pictureSize(config),
        inUse: id.toLowerCase() === active,
        player: playerName(config),
      })
    }
  } catch (error) {
    if (!(error instanceof DOMException && error.name === "NotFoundError")) {
      throw error
    }
  }
  const order = new Intl.Collator(undefined, { numeric: true, sensitivity: "accent" })
  return found.sort((left, right) => order.compare(left.id, right.id))
}

/** The sizes the browser build can draw, from the list in r_dvars.c. With any other it takes the size of the page. */
const drawnSizes: ReadonlySet<string> = new Set([
  "640x480",
  "800x600",
  "1024x768",
  "1280x720",
  "1280x800",
  "1280x960",
  "1280x1024",
  "1366x768",
  "1440x900",
  "1600x900",
  "1680x1050",
  "1920x1080",
  "1920x1200",
  "2560x1080",
  "2560x1440",
  "2560x1600",
  "3440x1440",
  "3840x2160",
])
export const canDraw = ({ width, height }: DisplaySize): boolean => drawnSizes.has(`${width}x${height}`)

export const sizeWords = ({ width, height }: DisplaySize, between = " × "): string =>
  `${width}${between}${height}`
