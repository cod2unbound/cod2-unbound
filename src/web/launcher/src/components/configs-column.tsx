import { cn } from "cn"
import { CheckIcon, PlusIcon, ShieldCheckIcon } from "lucide-react"
import type * as React from "react"

import { choiceRow } from "@/components/configs-parts"
import { checkerHash, loadoutHash } from "@/lib/configs-route"
import type { ConfigsTab } from "@/lib/configs-route"
import type { ConfigProfileListing } from "@/core/profile-store"

/* The list beside every Configs page: what there is to discover, and the player's own loadouts. */

const row = cn(choiceRow, "min-h-12 shrink-0 gap-2.5 rounded-well px-2.5 py-1.5 text-sm font-semibold no-underline aria-[current=page]:border-selection-stroke aria-[current=page]:bg-selection disabled:pointer-events-none disabled:opacity-45")

function Tile({ children, dashed = false }: { children: React.ReactNode; dashed?: boolean }) {
  return (
    <span
      aria-hidden
      className={cn(
        "flex size-7.5 shrink-0 items-center justify-center rounded-tile border font-stencil text-base leading-none font-extrabold text-brand [&_svg]:size-4",
        dashed ? "border-dashed border-selection-stroke" : "border-input bg-crate"
      )}
    >
      {children}
    </span>
  )
}

export function Column({ loadouts, shown, place, tab, running, onNew }: {
  loadouts: readonly ConfigProfileListing[]
  shown: string | null
  place: "loadout" | "checker"
  tab: ConfigsTab
  running: boolean
  onNew: () => void
}) {
  return (
    <nav aria-label="Configs" className="ms-5 flex w-63 shrink-0 flex-col gap-1 overflow-y-auto border-e border-separator px-3 pbs-3.5 pbe-5 max-xl:ms-0 max-xl:w-53">
      <h1 className="mx-2.5 mbs-0 mbe-4 text-dialog leading-display font-bold text-heading">Configs</h1>
      <span className="t-label px-2.5 pbe-1.5">Discover</span>
      <a className={row} href={checkerHash} aria-current={place === "checker" ? "page" : undefined}>
        <Tile><ShieldCheckIcon /></Tile>
        Check a Config
      </a>
      <span className="t-label px-2.5 pbs-5.5 pbe-1.5">My loadouts</span>
      {loadouts.map(({ id, displayName, isActive, problem }) => {
        const says = problem !== null ? "Can’t be read" : isActive ? "In use" : "Ready to use"
        return (
          <a
            key={id}
            className={row}
            href={loadoutHash(id, tab)}
            aria-current={place === "loadout" && shown === id ? "page" : undefined}
            aria-label={`${displayName}, ${isActive && problem === null ? "in use for your next game" : says.toLowerCase()}`}
          >
            <Tile>{[...displayName][0] ?? "?"}</Tile>
            <span className="flex min-w-0 flex-1 flex-col gap-0.75">
              <span className="truncate">{displayName}</span>
              <span className={cn("text-caption leading-none font-normal", problem === null ? "text-muted-foreground" : "text-negative")}>{says}</span>
            </span>
            {isActive && <CheckIcon aria-hidden className="size-4 shrink-0 text-positive" />}
          </a>
        )
      })}
      <button type="button" className={cn(row, "text-brand")} disabled={running} onClick={onNew}>
        <Tile dashed><PlusIcon /></Tile>
        New Loadout
      </button>
      <div className="flex-1" />
      <p className="m-0 px-2.5 pbs-4 text-caption leading-help text-pretty text-tertiary short-window:hidden max-xl:hidden">
        Each loadout is its own Call of Duty 2 player profile, so the game sees exactly what you set here.
      </p>
    </nav>
  )
}
