import { isMedia } from "../core/media.ts"
import { libraryHash } from "./library-door.ts"

// Where in the Library the page is, as the part of the address after "#library", so Back works and a reload stays.

export const libraryTabs = ["matches", "demos", "screenshots"] as const
export type LibraryTab = (typeof libraryTabs)[number]

export interface LibraryRoute {
  readonly tab: LibraryTab
  /** The file whose own page is open. */
  readonly recording: string | null
}

export function libraryRoute(hash: string): LibraryRoute {
  const [place, name] = hash.slice(libraryHash.length + 1).split("/")
  const tab = libraryTabs.find((known) => known === place) ?? "demos"
  return { tab, recording: tab === "demos" && name !== undefined ? recordingName(name) : null }
}

function recordingName(part: string): string | null {
  try {
    const name = decodeURIComponent(part)
    return isMedia(name, "demo") ? name : null
  } catch {
    // An address that was cut or typed by hand.
    return null
  }
}

export const tabHash = (tab: LibraryTab): string => `${libraryHash}/${tab}`
export const recordingHash = (name: string): string => `${libraryHash}/demos/${encodeURIComponent(name)}`
