import { cn } from "cn"
import { useCallback } from "react"
import type { ReactNode } from "react"

import { GameName, Scene } from "@/components/parts"
import type { Side } from "@/core/recording-places"
import { nameRuns } from "@/core/recording-text"
import { scene } from "@/lib/names"

/* The pieces the Library's lists and a recording's page share. */

export const listRow =
  "relative flex items-center gap-4 rounded-panel border border-transparent py-2.5 ps-2.5 pe-5 hover:row-tones hover:bg-hover"
export const listHead = "t-label flex shrink-0 items-center gap-4 pbe-2 ps-2.5 pe-5"

/** The drawn stand-in for a map's picture. A file whose map isn't known gets one by its name. */
export function MapScene({ map, className }: { map: string; className?: string }) {
  return (
    <span aria-hidden className={cn("block shrink-0 overflow-hidden", className)}>
      <Scene kind={scene(map)} />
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

const sideMarks: Readonly<Record<Side, { readonly filled: string; readonly hollow: string }>> = {
  allies: { filled: "rounded-full bg-allies", hollow: "rounded-full border-allies" },
  axis: {
    filled: "scale-86 rotate-45 rounded-xs bg-axis",
    hollow: "scale-86 rotate-45 rounded-xs border-axis",
  },
  none: { filled: "rounded-full bg-chip-icon", hollow: "rounded-full border-chip-icon" },
}

/** A side by shape as well as color. Hollow is somebody whose place isn't known just now. */
export function SideMark({
  side,
  isHollow = false,
  className,
}: {
  side: Side
  isHollow?: boolean
  className?: string
}) {
  const { filled, hollow } = sideMarks[side]
  return (
    <span
      aria-hidden
      className={cn("size-2.5 shrink-0", isHollow ? cn("border-2", hollow) : filled, className)}
    />
  )
}

/** A name in the page's own color. */
export const FileName = ({ children }: { children: ReactNode }) => <bdi className="font-mono">{children}</bdi>

/** Each mounted image owns one URL. Swapping the file or removing the image releases it. */
export function usePicture(file: File) {
  return useCallback(
    (image: HTMLImageElement | null) => {
      if (!image) {
        return undefined
      }
      const address = URL.createObjectURL(file)
      image.src = address
      return () => URL.revokeObjectURL(address)
    },
    [file]
  )
}
