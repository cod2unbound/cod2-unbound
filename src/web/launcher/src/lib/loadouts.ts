import { displaySizeText, parseDisplaySize } from "../core/game-settings.ts"
import type { DisplaySize } from "../core/game-settings.ts"
import type { Configs } from "./configs.ts"

// The loadouts as Home shows them: a name and the size of the picture, which belongs to the loadout.

export interface LoadoutChoice {
  readonly id: string
  readonly name: string
  /** Null when the loadout takes the size of the page. */
  readonly size: DisplaySize | null
  readonly inUse: boolean
}

type LoadoutSource = Pick<Configs, "peek"> & { readonly state: Pick<Configs["state"], "loadouts"> }

export async function loadoutChoices(configs: LoadoutSource): Promise<LoadoutChoice[]> {
  return Promise.all(configs.state.loadouts.filter(({ problem }) => problem === null).map(async ({ id, displayName, isActive }) => ({
    id, name: displayName, inUse: isActive,
    size: parseDisplaySize(await configs.peek(id).then(({ document }) => document.effectiveSetting("r_mode") ?? "", () => "")),
  })))
}

/** The sizes the browser build can draw, from the list in r_dvars.c. With any other it takes the size of the page. */
const drawnSizes: ReadonlySet<string> = new Set([
  "640x480", "800x600", "1024x768", "1280x720", "1280x800", "1280x960", "1280x1024", "1366x768", "1440x900", "1600x900",
  "1680x1050", "1920x1080", "1920x1200", "2560x1080", "2560x1440", "2560x1600", "3440x1440", "3840x2160",
])
export const canDraw = (size: DisplaySize): boolean => drawnSizes.has(displaySizeText(size))

export const sizeWords = ({ width, height }: DisplaySize, between = " × "): string => `${width}${between}${height}`

/** The size of the screen in its own pixels. */
export const screenSize = (view: Pick<Window, "devicePixelRatio"> & { readonly screen: Pick<Screen, "width" | "height"> }): DisplaySize => ({
  width: Math.round(view.screen.width * view.devicePixelRatio), height: Math.round(view.screen.height * view.devicePixelRatio),
})
