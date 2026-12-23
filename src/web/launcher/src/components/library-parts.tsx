import { cn } from "cn"
import { useEffect, useState } from "react"
import type * as React from "react"

import { GameName, Scene } from "@/components/parts"
import { mapScenery } from "@/core/maps"
import { nameRuns } from "@/core/recording-text"

/* The pieces the Library's lists and a recording's page share. */

export const listRow = "relative flex items-center gap-4 rounded-panel border border-transparent py-2.5 ps-2.5 pe-5 hover:bg-hover"
export const listHead = "t-label flex shrink-0 items-center gap-4 pbe-2 ps-2.5 pe-5"

const scenes = { desert: "desert", europe: "village", winter: "winter" } as const

/** The drawn stand-in for a map's picture. A file whose map isn't known gets one by its name. */
export function MapScene({ map, className }: { map: string; className?: string }) {
  return (
    <span aria-hidden className={cn("block shrink-0 overflow-hidden", className)}>
      <Scene kind={scenes[mapScenery(map)]} />
    </span>
  )
}

/** A name out of a recording in the game's colors. It can come from a stranger: it is only ever text, and it can't
 *  turn the words beside it round. */
export function RecordedName({ name, className }: { name: string; className?: string }) {
  return (
    <bdi className={className}>
      <GameName runs={nameRuns(name).map(({ text, code }) => ({ text, colour: code }))} />
    </bdi>
  )
}

/** A name in the page's own color. */
export const FileName = ({ children }: { children: React.ReactNode }) => <bdi className="font-mono">{children}</bdi>

/** An address for a picture while a component shows it. */
export function usePicture(file: File): string | null {
  const [url, setUrl] = useState<string | null>(null)
  useEffect(() => {
    const address = URL.createObjectURL(file)
    setUrl(address)
    return () => {
      setUrl(null)
      URL.revokeObjectURL(address)
    }
  }, [file])
  return url
}
