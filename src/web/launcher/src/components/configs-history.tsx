import { cn } from "cn"
import {
  ActivityIcon,
  CheckIcon,
  DownloadIcon,
  EllipsisIcon,
  Gamepad2Icon,
  PackageIcon,
  Undo2Icon,
  UserIcon,
} from "lucide-react"
import type { LucideIcon } from "lucide-react"
import { useEffect, useMemo, useRef, useState } from "react"

import { PopUp, choiceRow, when } from "@/components/configs-parts"
import { Empty, Status } from "@/components/parts"
import { Badge } from "@/components/ui/badge"
import { Button } from "@/components/ui/button"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuItem,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import type { ConfigCatalog } from "@/core/config-catalog"
import { changeSentence, configChanges } from "@/core/config-diff"
import type { ConfigChange } from "@/core/config-diff"
import { historyDate, sameVersion } from "@/core/profile"
import type { ConfigHistoryEntry, ConfigHistorySource, ConfigProfileRead } from "@/core/profile"
import type { Configs } from "@/lib/configs"
import type { GameKeys } from "@/lib/configs-game-keys"
import { useStore } from "@/lib/use-store"

/* A loadout's snapshots, newest first, with how it is now at the top. Choosing one only shows what differs; restoring
   saves how things are now as a snapshot first. */

const kept = 50

const sources: Record<ConfigHistorySource, { readonly title: string; readonly icon: LucideIcon }> = {
  you: { title: "You", icon: UserIcon },
  import: { title: "Import", icon: DownloadIcon },
  checkup: { title: "Check-up", icon: ActivityIcon },
  gameSession: { title: "Game session", icon: Gamepad2Icon },
  restore: { title: "Restore", icon: Undo2Icon },
  migration: { title: "CoD2 Unbound", icon: PackageIcon },
}

const filters = [
  { value: "all", label: "All" },
  { value: "you", label: "You" },
  { value: "import", label: "Imports" },
  { value: "checkup", label: "Check-up" },
  { value: "gameSession", label: "Game" },
] as const
type Filter = (typeof filters)[number]["value"]

const fits = (filter: Filter, source: ConfigHistorySource): boolean =>
  filter === "all" || filter === source || (filter === "you" && source === "restore")

const created = "Created loadout"

function titleOf({ source, summary }: ConfigHistoryEntry, name: string): string {
  if (summary === created) {
    return `Created ${name}`
  }
  if (source === "gameSession") {
    return "Changed while you played"
  }
  if (source === "migration") {
    return "Brought over your launcher settings"
  }
  return source === "restore" && summary === "Restored snapshot" ? "Restored a snapshot" : summary
}

export function HistoryFilter({ value, onPick }: { value: Filter; onPick: (value: Filter) => void }) {
  return (
    <div className="flex items-center gap-3">
      <span className="t-sub" aria-hidden>
        Show changes from
      </span>
      <PopUp label="Show changes from" value={value} options={filters} onPick={onPick} />
    </div>
  )
}
export type { Filter as HistoryFilterValue }

export function History({
  configs,
  current,
  catalog,
  gameKeys,
  filter,
}: {
  configs: Configs
  current: ConfigProfileRead
  catalog: ConfigCatalog
  gameKeys: GameKeys
  filter: Filter
}) {
  const { history, running } = useStore(configs)
  const [chosen, setChosen] = useState<string | null>(null)
  const [restored, setRestored] = useState<string | null>(null)
  const entry = history.find(({ id }) => id === chosen) ?? null
  const { keys } = useStore(gameKeys)
  const { dialect } = current.document
  useEffect(() => void gameKeys.look(dialect), [gameKeys, dialect])
  const rows = useMemo(
    () =>
      history
        .filter(({ source }) => fits(filter, source))
        .map((item) => ({
          item,
          detail:
            item.summary === created
              ? "Started from the game’s defaults."
              : changeSentence(configChanges(item.before, item.after, dialect, catalog, keys)),
        })),
    [history, filter, dialect, catalog, keys]
  )
  const since = useMemo(
    () => entry && configChanges(entry.after, current.version, dialect, catalog, keys),
    [entry, current.version, dialect, catalog, keys]
  )
  const pick = (id: string | null) => {
    setChosen(id)
    setRestored(null)
  }
  // On a narrow page the comparison is under the list, perhaps below the window's edge. With the keyboard the list
  // stays where it is, so that the row that has the focus never leaves the window.
  const beside = useRef<HTMLElement>(null)
  useEffect(() => {
    if (chosen !== null && !document.activeElement?.matches(":focus-visible")) {
      beside.current?.scrollIntoView({ block: "nearest" })
    }
  }, [chosen])

  return (
    <div className="flex min-h-0 flex-1 items-stretch gap-4 @max-xl/page:flex-col @max-xl/page:overflow-y-auto">
      <section aria-label="Snapshots" className="flex min-w-0 flex-1 flex-col gap-3 @max-xl/page:flex-none">
        <ol className="relative m-0 flex min-h-0 flex-1 list-none flex-col gap-1 overflow-y-auto p-0 @max-xl/page:max-h-60 @max-xl/page:flex-none">
          <Snapshot
            icon={CheckIcon}
            now
            title={`How ${current.metadata.displayName} is set up now`}
            detail={
              current.profile.isActive
                ? "Everything the next game will use."
                : "Everything the game uses when you choose this loadout."
            }
            source="Now"
            time={history[0] ? when(historyDate(history[0])) : null}
            chosen={entry === null}
            onPick={() => pick(null)}
          />
          {rows.map(({ item, detail }) => (
            <Snapshot
              key={item.id}
              icon={sources[item.source].icon}
              title={titleOf(item, current.metadata.displayName)}
              detail={detail}
              source={sources[item.source].title}
              time={when(historyDate(item))}
              chosen={item.id === entry?.id}
              onPick={() => pick(item.id)}
            />
          ))}
          {rows.length === 0 && (
            <li className="t-sub py-3 ps-12.5">
              {filter === "all"
                ? "No snapshots yet. Every change you save here adds one."
                : "No snapshots of this kind yet."}
            </li>
          )}
        </ol>
        <p className="t-help m-0 px-1 tabular-nums">
          CoD2 Unbound keeps the last {kept} snapshots of each loadout. This one has {history.length} of{" "}
          {kept}. Older ones are removed on their own.
        </p>
      </section>

      <aside
        ref={beside}
        aria-label="Compare with now"
        aria-live="polite"
        className="flex w-93 shrink-0 flex-col gap-4 overflow-y-auto rounded-panel border border-border bg-card p-5 max-xl:w-75 @max-xl/page:w-auto"
      >
        {entry && since ? (
          <>
            <div className="flex flex-col gap-1">
              <span className="t-label">Compare with now</span>
              <h2 className="t-panel m-0 wrap-anywhere">{titleOf(entry, current.metadata.displayName)}</h2>
              <span className="t-help tabular-nums">{when(historyDate(entry))}</span>
            </div>
            <Differences changes={since} />
            <div className="flex-1" />
            {restored === entry.id && (
              <div role="status" className="rounded-well border border-input bg-muted px-4 py-3">
                <Status className="items-start leading-help font-medium whitespace-normal">
                  Restored. Your previous state is saved as a snapshot.
                </Status>
              </div>
            )}
            <p className="t-help m-0">
              Restoring saves how things are now as a new snapshot first, so you can always come back.
            </p>
            <div className="flex items-center justify-between gap-2">
              <DropdownMenu>
                <DropdownMenuTrigger
                  render={<Button variant="icon" size="icon" aria-label="More actions for this snapshot" />}
                >
                  <EllipsisIcon aria-hidden />
                </DropdownMenuTrigger>
                <DropdownMenuContent>
                  <DropdownMenuItem
                    disabled={running || sameVersion(entry.before, current.version)}
                    onClick={() => void configs.restore(entry, "before")}
                  >
                    Restore the State Before This Change
                  </DropdownMenuItem>
                </DropdownMenuContent>
              </DropdownMenu>
              <Button
                size="md"
                variant="prominent"
                disabled={running || sameVersion(entry.after, current.version)}
                onClick={() =>
                  void configs.restore(entry).then(() => {
                    if (!configs.state.failure) {
                      setRestored(entry.id)
                    }
                  })
                }
              >
                Restore This Snapshot
              </Button>
            </div>
          </>
        ) : (
          <Empty title="This is now" className="flex-1 justify-center px-2 py-5">
            <p className="t-sub m-0">
              Pick an earlier snapshot to see what has changed since then, or to go back to it.
            </p>
          </Empty>
        )}
      </aside>
    </div>
  )
}

function Snapshot({
  icon: Icon,
  now = false,
  title,
  detail,
  source,
  time,
  chosen,
  onPick,
}: {
  icon: LucideIcon
  now?: boolean
  title: string
  detail: string
  source: string
  time: string | null
  chosen: boolean
  onPick: () => void
}) {
  return (
    <li className="relative not-last:before:absolute not-last:before:inset-s-6 not-last:before:inset-bs-7 not-last:before:h-full not-last:before:w-0.5 not-last:before:bg-separator">
      <button
        type="button"
        aria-pressed={chosen}
        aria-label={[title, source, time].filter(Boolean).join(", ")}
        onClick={onPick}
        className={cn(choiceRow, "relative items-start gap-4 rounded-panel py-2.5 ps-2.5 pe-5")}
      >
        <span
          aria-hidden
          className={cn(
            "flex size-7.5 shrink-0 items-center justify-center rounded-full border bg-card [&_svg]:size-3.5",
            now ? "border-selection-stroke text-brand" : "border-input text-chip-icon"
          )}
        >
          <Icon />
        </span>
        <span className="flex min-w-0 flex-1 flex-col gap-1">
          <span className="text-sm leading-interface font-semibold wrap-anywhere text-heading">{title}</span>
          <span className="t-help wrap-anywhere">{detail}</span>
          <span className="mbs-0.5 flex items-center gap-2">
            <Badge>{source}</Badge>
            {time && <span className="t-help tabular-nums">{time}</span>}
          </span>
        </span>
      </button>
    </li>
  )
}

function Differences({ changes }: { changes: ReadonlyArray<ConfigChange> }) {
  return (
    <table className="w-full table-fixed border-collapse text-start text-control tabular-nums">
      <caption className="sr-only">What differs from now</caption>
      <thead className="t-label">
        <tr>
          <th scope="col" className="w-2/5 pbe-2 text-start font-semibold">
            Setting
          </th>
          <th scope="col" className="pbe-2 text-start font-semibold">
            Then
          </th>
          <th scope="col" className="w-6">
            <span className="sr-only">Changed to</span>
          </th>
          <th scope="col" className="pbe-2 text-start font-semibold">
            Now
          </th>
        </tr>
      </thead>
      <tbody>
        {changes.length === 0 && (
          <tr className="row-divider">
            <td className="py-2">No differences</td>
            <td>—</td>
            <td />
            <td>—</td>
          </tr>
        )}
        {changes.map(({ id, label, before, after }) => (
          <tr key={id} className="row-divider align-top">
            <td className="py-2 pe-2">{label}</td>
            <td className="py-2 pe-2 wrap-anywhere text-muted-foreground">{before || "—"}</td>
            <td aria-hidden className="py-2 text-tertiary">
              →
            </td>
            <td className="py-2 font-semibold wrap-anywhere text-heading">{after}</td>
          </tr>
        ))}
      </tbody>
    </table>
  )
}
