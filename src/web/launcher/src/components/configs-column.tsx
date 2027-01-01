import { cn } from "cn"
import {
  BookmarkIcon,
  CheckIcon,
  ChevronDownIcon,
  DownloadIcon,
  PlusIcon,
  ShieldCheckIcon,
  UsersIcon,
} from "lucide-react"
import type { ReactNode } from "react"

import { AddMenu } from "@/components/configs-import"
import type { AddActions } from "@/components/configs-import"
import { choiceRow } from "@/components/configs-parts"
import type { ConfigProfileListing } from "@/core/profile-store"
import type { ConfigShareStatus } from "@/core/share-session"
import type { Importer } from "@/lib/configs-import"
import { checkerHash, loadoutHash, savedHash, setupsHash } from "@/lib/configs-route"
import type { ConfigsPlace, ConfigsTab } from "@/lib/configs-route"

/* The list beside every Configs page: what there is to discover, and the player's own loadouts. */

const row = cn(
  choiceRow,
  "min-h-12 shrink-0 gap-2.5 rounded-well px-2.5 py-1.5 text-sm font-semibold no-underline aria-[current=page]:border-selection-stroke aria-[current=page]:bg-selection disabled:pointer-events-none disabled:opacity-45"
)

function Tile({ children, dashed = false }: { children: ReactNode; dashed?: boolean }) {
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

const shareWords: Readonly<
  Record<ConfigShareStatus["phase"], { readonly text: string; readonly tone: string } | null>
> = {
  notShared: null,
  waiting: { text: "Shared · waiting for review", tone: "text-muted-foreground" },
  listed: { text: "Shared · in Player Setups", tone: "text-positive" },
  stopping: { text: "Stopping sharing…", tone: "text-muted-foreground" },
}

export function Column({
  loadouts,
  shown,
  place,
  tab,
  running,
  saved,
  shareOf,
  importer,
  actions,
  onNew,
  onFront,
}: {
  loadouts: ReadonlyArray<ConfigProfileListing>
  shown: string | null
  place: ConfigsPlace
  tab: ConfigsTab
  running: boolean
  /** How many setups the player saved. */
  saved: number
  shareOf: (id: string) => ConfigShareStatus
  importer: Importer
  actions: AddActions
  onNew: () => void
  onFront: () => void
}) {
  return (
    <nav
      aria-label="Configs"
      className="ms-5 flex w-63 shrink-0 flex-col gap-1 overflow-y-auto border-e border-separator px-3 pbs-3.5 pbe-5 max-xl:ms-0 max-xl:w-53"
    >
      {/* Not a heading: the title of the page beside it is the page's only h1. */}
      <p className="mx-2.5 mbs-0 mbe-4 text-dialog leading-display font-bold text-heading">Configs</p>
      <span className="t-label px-2.5 pbe-1.5">Discover</span>
      <a
        className={row}
        href={setupsHash()}
        aria-current={place === "setups" || place === "setup" ? "page" : undefined}
        onClick={onFront}
      >
        <Tile>
          <UsersIcon />
        </Tile>
        Player Setups
      </a>
      <a
        className={row}
        href={savedHash}
        aria-current={place === "saved" ? "page" : undefined}
        aria-label={saved > 0 ? `Saved, ${saved === 1 ? "1 setup" : `${saved} setups`}` : undefined}
      >
        <Tile>
          <BookmarkIcon />
        </Tile>
        <span className="flex-1">Saved</span>
        {saved > 0 && <span className="text-xs font-normal text-muted-foreground tabular-nums">{saved}</span>}
      </a>
      <a className={row} href={checkerHash} aria-current={place === "checker" ? "page" : undefined}>
        <Tile>
          <ShieldCheckIcon />
        </Tile>
        Check a Config
      </a>
      <span className="t-label px-2.5 pbs-5.5 pbe-1.5">My loadouts</span>
      {loadouts.map(({ id, displayName, isActive, problem }) => {
        const shared = problem === null ? shareWords[shareOf(id).phase] : null
        const says =
          problem !== null ? "Can’t be read" : (shared?.text ?? (isActive ? "In use" : "Ready to use"))
        const spoken = [
          isActive && problem === null ? "in use for your next game" : null,
          shared || !isActive || problem !== null ? says.toLowerCase().replace(" ·", ",") : null,
        ]
        return (
          <a
            key={id}
            className={row}
            href={loadoutHash(id, tab)}
            aria-current={place === "loadout" && shown === id ? "page" : undefined}
            aria-label={[displayName, ...spoken].filter(Boolean).join(", ")}
          >
            <Tile>{Array.from(displayName)[0] ?? "?"}</Tile>
            <span className="flex min-w-0 flex-1 flex-col gap-0.75">
              <span className="truncate">{displayName}</span>
              <span
                className={cn(
                  "text-caption leading-none font-normal",
                  problem === null ? (shared?.tone ?? "text-muted-foreground") : "text-negative"
                )}
              >
                {says}
              </span>
            </span>
            {isActive && <CheckIcon aria-hidden className="size-4 shrink-0 text-positive" />}
          </a>
        )
      })}
      <button type="button" className={cn(row, "text-brand")} disabled={running} onClick={onNew}>
        <Tile dashed>
          <PlusIcon />
        </Tile>
        New Loadout
      </button>
      <AddMenu
        importer={importer}
        actions={actions}
        trigger={
          <button
            type="button"
            className={cn(row, "text-brand")}
            disabled={running}
            aria-label="Add a Config. Shows the places you can add a config from"
          >
            <Tile dashed>
              <DownloadIcon />
            </Tile>
            Add a Config
            <ChevronDownIcon aria-hidden className="size-3" />
          </button>
        }
      />
      <div className="flex-1" />
      <p className="m-0 px-2.5 pbs-4 text-caption leading-help text-pretty text-tertiary short-window:hidden max-xl:hidden">
        Each loadout is its own Call of Duty 2 player profile, so the game sees exactly what you set here.
      </p>
    </nav>
  )
}
