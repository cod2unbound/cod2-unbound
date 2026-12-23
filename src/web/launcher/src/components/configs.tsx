import { EllipsisIcon, LockIcon, PlusIcon, TriangleAlertIcon, XIcon } from "lucide-react"
import { useEffect, useEffectEvent, useState, useSyncExternalStore } from "react"

import type { Launcher } from "@/app-state"
import { Column } from "@/components/configs-column"
import { History, HistoryFilter } from "@/components/configs-history"
import type { HistoryFilterValue } from "@/components/configs-history"
import { barItem, barPill, pageBar, pageBody, when } from "@/components/configs-parts"
import { NewLoadoutSheet, RenameLoadoutSheet } from "@/components/configs-sheets"
import { useConfirm } from "@/components/confirm"
import { Banner, Empty, Status } from "@/components/parts"
import { Button } from "@/components/ui/button"
import {
  DropdownMenu, DropdownMenuContent, DropdownMenuItem, DropdownMenuSeparator, DropdownMenuShortcut, DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import type { ConfigDialect } from "@/core/config-document"
import { historyDate } from "@/core/profile"
import type { ConfigHistoryEntry, ConfigMetadata } from "@/core/profile"
import { Configs } from "@/lib/configs"
import { loadConfigsData } from "@/lib/configs-data"
import type { ConfigsData } from "@/lib/configs-data"
import { configsHash } from "@/lib/configs-door"
import { ProfileFiles } from "@/lib/configs-files"
import { configsRoute, loadoutHash } from "@/lib/configs-route"
import type { ConfigsTab } from "@/lib/configs-route"
import { useStore } from "@/lib/use-store"

// Home chooses a loadout through this part too, so the rules load only once and only when they are needed.
export { chooseLoadout } from "@/lib/loadout-choice"

/* Configs: the loadouts beside the page, and for the one shown its settings, binds and history. */

const tabs: readonly { readonly tab: ConfigsTab; readonly label: string }[] = [
  { tab: "history", label: "History" },
]

export async function openConfigs() {
  const data = await loadConfigsData()
  const files = new ProfileFiles()
  let configs: Configs | null = null
  return function ConfigsPage({ launcher }: { launcher: Launcher }) {
    const dialect = useStore(launcher.settings, () => dialectOf(launcher))
    configs ??= new Configs(files, dialect)
    return <Loadouts configs={configs} files={files} data={data} dialect={dialect} />
  }
}

function dialectOf({ paired, extended, settings }: Launcher): ConfigDialect {
  return (paired ? settings.preferences.preferExtended : extended) ? "cod2x" : "stock"
}

function useHash(): string {
  return useSyncExternalStore(
    listener => {
      addEventListener("hashchange", listener)
      return () => removeEventListener("hashchange", listener)
    },
    () => location.hash
  )
}

/** "From a friend’s setup · Edited 6 Oct at 18:42" */
function about({ origin }: ConfigMetadata, last: ConfigHistoryEntry | undefined): string {
  return [origin.source ? `From ${origin.source}` : null, last ? `Edited ${when(historyDate(last))}` : null].filter(Boolean).join(" · ")
}

const typing = (target: EventTarget | null): boolean =>
  target instanceof HTMLElement && (target.isContentEditable || target.matches("input:not([type=range]), textarea, select"))

function Loadouts({ configs, files, data, dialect }: { configs: Configs; files: ProfileFiles; data: ConfigsData; dialect: ConfigDialect }) {
  const state = useStore(configs)
  const route = configsRoute(useHash())
  const wanted = route.place === "loadout" ? route.id : null
  const [sheet, setSheet] = useState<"new" | "rename" | null>(null)
  const [filter, setFilter] = useState<HistoryFilterValue>("all")
  const confirm = useConfirm()
  const { current, loadouts, running, history, failure, notice } = state
  const tab = route.place === "loadout" ? tabs.find(known => known.tab === route.tab)?.tab ?? tabs[0].tab : tabs[0].tab

  const open = useEffectEvent(() => void configs.open(wanted ?? configs.state.current?.profile.id ?? null, data.catalog))
  useEffect(() => {
    open()
    const look = () => { if (document.visibilityState === "visible") void configs.refresh() }
    document.addEventListener("visibilitychange", look)
    return () => document.removeEventListener("visibilitychange", look)
  }, [configs])
  useEffect(() => void configs.setDialect(dialect), [configs, dialect])
  useEffect(() => {
    if (configs.state.status === "ready" && wanted !== null) void configs.show(wanted)
  }, [configs, wanted])

  // The game gives the files back when it closes. What it saved is read then, and becomes a snapshot.
  useEffect(() => {
    if (!running) return
    const waiting = new AbortController()
    void files.whenFree(waiting.signal).then(free => { if (free) open() })
    return () => waiting.abort()
  }, [files, running])

  useEffect(() => {
    if (!notice) return
    const timer = setTimeout(() => configs.dismiss(), 8000)
    return () => clearTimeout(timer)
  }, [configs, notice])

  useEffect(() => {
    const undo = (event: KeyboardEvent) => {
      if (event.key.toLowerCase() !== "z" || !(event.metaKey || event.ctrlKey) || event.shiftKey || event.altKey) return
      if (typing(event.target) || document.querySelector("[role=dialog], [role=alertdialog]") || !configs.canUndo) return
      event.preventDefault()
      void configs.undo()
    }
    addEventListener("keydown", undo)
    return () => removeEventListener("keydown", undo)
  }, [configs])

  const create = async (name: string, from: string | null) => {
    setSheet(null)
    const id = await configs.create(name, from)
    if (id !== null) location.hash = loadoutHash(id, tab)
  }
  const duplicate = async (id: string) => {
    const copy = await configs.duplicate(id)
    if (copy !== null) location.hash = loadoutHash(copy, tab)
  }
  const remove = async ({ id, displayName }: { id: string; displayName: string }) => {
    const sure = await confirm({
      title: `Delete the loadout “${displayName}”?`,
      body: "Its settings, binds and history go with it. Your other loadouts aren’t affected. You can undo this until you leave the page.",
      action: "Delete Loadout",
      danger: true,
    })
    if (!sure) return
    await configs.remove(id)
    if (!configs.state.failure) location.replace(configsHash)
  }

  const profile = current?.profile ?? null
  const menu = profile && (
    <DropdownMenu>
      <DropdownMenuTrigger render={<Button variant="icon" size="icon" aria-label="More actions for this loadout" />}>
        <EllipsisIcon aria-hidden />
      </DropdownMenuTrigger>
      <DropdownMenuContent align="end" className="min-w-67">
        <DropdownMenuItem disabled={running || profile.isActive} onClick={() => void configs.use(profile.id)}>Use for Next Game</DropdownMenuItem>
        <DropdownMenuSeparator />
        <DropdownMenuItem disabled={running} onClick={() => setSheet("new")}>New Loadout…</DropdownMenuItem>
        <DropdownMenuItem disabled={running} onClick={() => void duplicate(profile.id)}>Duplicate “{profile.displayName}”</DropdownMenuItem>
        <DropdownMenuItem disabled={running} onClick={() => setSheet("rename")}>Rename “{profile.displayName}”…</DropdownMenuItem>
        <DropdownMenuSeparator />
        <DropdownMenuItem disabled={running || profile.isActive} onClick={() => void remove(profile)}>
          Delete “{profile.displayName}”…
          {profile.isActive && <DropdownMenuShortcut>In use</DropdownMenuShortcut>}
        </DropdownMenuItem>
      </DropdownMenuContent>
    </DropdownMenu>
  )

  return (
    <div className="relative z-1 flex min-h-0 flex-1">
      <Column
        loadouts={loadouts}
        shown={profile?.id ?? null}
        place={route.place}
        tab={tab}
        running={running}
        onNew={() => setSheet("new")}
      />
      <main className="flex min-w-0 flex-1 flex-col">
        {current && profile && (
          <>
            <div className={pageBar}>
              <nav aria-label="Loadout sections" className={barPill}>
                {tabs.map(({ tab: known, label }) => (
                  <a key={known} className={barItem} href={loadoutHash(profile.id, known)} aria-current={known === tab ? "page" : undefined}>{label}</a>
                ))}
              </nav>
              <div className="flex-1" />
              <div className={barPill}>
                {tab === "history" && (
                  <Button variant="icon" size="icon" aria-label="Save a snapshot now" disabled={running} onClick={() => void configs.saveSnapshot()}>
                    <PlusIcon aria-hidden />
                  </Button>
                )}
                {menu}
              </div>
            </div>
            <div className={pageBody}>
              <header className="flex shrink-0 items-end justify-between gap-5 ps-1 pbe-5">
                <div className="flex min-w-0 flex-col gap-1">
                  <h1 className="t-page m-0 truncate">{profile.displayName}</h1>
                  <p className="t-sub m-0 truncate tabular-nums">{about(current.metadata, history[0])}</p>
                </div>
                <div className="flex shrink-0 items-center gap-3">
                  {profile.isActive ? (
                    <Status circle={false}>In use for your next game</Status>
                  ) : (
                    <Button size="md" disabled={running} onClick={() => void configs.use(profile.id)}>Use for Next Game</Button>
                  )}
                  {tab === "history" && <HistoryFilter value={filter} onPick={setFilter} />}
                </div>
              </header>
              {running && (
                <Banner role="status" icon={<LockIcon aria-hidden />} className="mbe-5 shrink-0">
                  Configs are read-only while Call of Duty 2 is running in another tab. Changes you make in the game appear here when it closes.
                </Banner>
              )}
              {failure && <Failure title={failure.title} message={failure.message} onClose={() => configs.dismiss()} />}
              {tab === "history" && <History key={profile.id} configs={configs} current={current} catalog={data.catalog} filter={filter} />}
            </div>
          </>
        )}
        {!current && state.status !== "loading" && (
          <div className={pageBody}>
            {failure ? <Failure title={failure.title} message={failure.message} onClose={() => configs.dismiss()} /> : (
              <Empty title="No loadouts yet" className="flex-1 justify-center">
                <p className="t-sub m-0 max-w-90">
                  A loadout keeps your settings and binds under one name. Make one here, or start the game once and its own player profile appears in this list.
                </p>
                <Button size="md" variant="prominent" disabled={running} onClick={() => setSheet("new")}>New Loadout…</Button>
              </Empty>
            )}
          </div>
        )}
      </main>
      {sheet === "new" && <NewLoadoutSheet loadouts={loadouts} onCreate={(name, from) => void create(name, from)} onClose={() => setSheet(null)} />}
      {sheet === "rename" && profile && (
        <RenameLoadoutSheet
          loadout={profile}
          loadouts={loadouts}
          onRename={name => {
            setSheet(null)
            void configs.rename(profile.id, name)
          }}
          onClose={() => setSheet(null)}
        />
      )}
      {notice && (
        <output className="glass fixed inset-be-6 inset-s-1/2 z-30 flex min-h-11 max-w-180 -translate-x-1/2 items-center gap-3 rounded-capsule py-1 ps-4.5 pe-1.5 text-control">
          <span className="min-w-0 truncate">{notice.text}</span>
          {notice.undo ? <Button onClick={() => void configs.undo()}>Undo</Button> : <span className="w-3" />}
        </output>
      )}
    </div>
  )
}

function Failure({ title, message, onClose }: { title: string; message: string; onClose: () => void }) {
  return (
    <Banner role="alert" tone="bad" icon={<TriangleAlertIcon aria-hidden />} className="mbe-5 shrink-0">
      <div className="flex items-start gap-3">
        <p className="m-0 min-w-0 flex-1 wrap-anywhere"><b className="font-semibold">{title}.</b> {message}</p>
        <Button variant="icon" size="icon-sm" className="-my-1" aria-label="Close this message" onClick={onClose}><XIcon aria-hidden /></Button>
      </div>
    </Banner>
  )
}
