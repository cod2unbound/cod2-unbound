import { isHtmlElement } from "@/lib/targets.ts"
import { cn } from "cn"
import {
  EllipsisIcon,
  LockIcon,
  PlusIcon,
  RefreshCwIcon,
  SearchIcon,
  TriangleAlertIcon,
  Undo2Icon,
  XIcon,
} from "lucide-react"
import { useEffect, useEffectEvent, useMemo, useState, useSyncExternalStore } from "react"

import type { Launcher } from "@/app-state"
import { Binds, BindsSwitch } from "@/components/configs-binds"
import { CheckerPage } from "@/components/configs-checker"
import { Column } from "@/components/configs-column"
import { History, HistoryFilter } from "@/components/configs-history"
import type { HistoryFilterValue } from "@/components/configs-history"
import { DropArea, ImportSheets, useAdd } from "@/components/configs-import"
import { Jump } from "@/components/configs-jump"
import { barItem, barPill, pageBar, pageBody, when } from "@/components/configs-parts"
import { NewLoadoutSheet, RenameLoadoutSheet } from "@/components/configs-sheets"
import { CheckupPage, TuneSwitch } from "@/components/configs-checkup"
import { readyPart } from "@/components/configs-ready"
import { LevelSwitch, Settings } from "@/components/configs-settings"
import { SetupPage } from "@/components/configs-setup"
import { SavedPage, SetupsBar, SetupsPage } from "@/components/configs-setups"
import { ShareSheets } from "@/components/configs-share"
import { useConfirm } from "@/components/confirm"
import { Banner, Empty, Status } from "@/components/parts"
import { Button } from "@/components/ui/button"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuItem,
  DropdownMenuSeparator,
  DropdownMenuShortcut,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import { windowsExport } from "@/core/chains"
import type { ConfigDialect } from "@/core/config-document"
import { historyDate } from "@/core/profile"
import type { ConfigHistoryEntry, ConfigMetadata, ConfigOrigin } from "@/core/profile"
import { ConfigSettingsList } from "@/core/settings-list"
import { Configs } from "@/lib/configs"
import { Checker } from "@/lib/configs-check"
import { Checkup } from "@/lib/configs-checkup"
import { loadConfigsData } from "@/lib/configs-data"
import type { ConfigsData } from "@/lib/configs-data"
import { textFetcher, sharePost } from "@/lib/configs-fetch"
import { ProfileFiles, RecordFiles } from "@/lib/configs-files"
import { Importer } from "@/lib/configs-import"
import { configsRoute, loadoutHash, loadoutsHash, setupHash, setupsHash } from "@/lib/configs-route"
import type { ConfigsTab } from "@/lib/configs-route"
import { GameKeys } from "@/lib/configs-game-keys"
import { KeyboardStore } from "@/lib/configs-keyboard-store"
import { fileName, saveToComputer } from "@/lib/configs-save"
import { Setups } from "@/lib/configs-setups"
import { Sharing } from "@/lib/configs-share"
import { ConfigsView } from "@/lib/configs-view"
import { useLight } from "@/lib/use-light"
import type { CountConfigs } from "@/lib/usage-events"
import { useStore } from "@/lib/use-store"

// Home and Remove Everything go through this part too, so the rules load only once and only when they are needed.
export { chooseLoadout } from "@/lib/loadout-choice"
export { sharedSetups, takeBackSetups } from "@/lib/shared-setups"

/* Configs: the loadouts beside the page, and for the one shown its settings, binds and history. */

const tabs: ReadonlyArray<{ readonly tab: ConfigsTab; readonly label: string }> = [
  { tab: "settings", label: "Settings" },
  { tab: "binds", label: "Binds" },
  { tab: "checkup", label: "Check-up" },
  { tab: "history", label: "History" },
]

/** What the page works with, made once and kept while the page is open. */
interface Tools {
  readonly data: ConfigsData
  readonly files: ProfileFiles
  readonly configs: Configs
  readonly checker: Checker
  readonly checkup: Checkup
  readonly importer: Importer
  readonly setups: Setups
  readonly sharing: Sharing
  readonly view: ConfigsView
  readonly keyboard: KeyboardStore
  readonly gameKeys: GameKeys
}

function makeTools(data: ConfigsData, dialect: ConfigDialect, count: CountConfigs): Tools {
  const { catalog } = data
  const files = new ProfileFiles()
  const records = new RecordFiles()
  const fetcher = textFetcher()
  const configs = new Configs(files, dialect, GameConfig.firstRun)
  const checker = new Checker(data, dialect)
  configs.count = checker.count = count
  return {
    data,
    files,
    configs,
    view: new ConfigsView(),
    keyboard: new KeyboardStore(),
    gameKeys: new GameKeys(),
    checker,
    checkup: new Checkup(data, configs),
    importer: new Importer(configs, catalog, fetcher, onMac),
    setups: new Setups(configs, catalog, records, fetcher, onMac),
    sharing: new Sharing(configs, catalog, records, sharePost(), pageVersion()),
  }
}

export async function openConfigs() {
  const data = await loadConfigsData()
  let tools: Tools | null = null
  let made = 0
  return function ConfigsPage({ launcher }: { launcher: Launcher }) {
    const dialect = useStore(launcher.settings, () => dialectOf(launcher))
    const changed = useStore(launcher.page, () => launcher.page.state.recordsChanged)
    if (!tools || made !== changed) {
      tools = makeTools(data, dialect, (name, fields) => launcher.usage.record(name, fields))
    }
    made = changed
    const summariesOn = useStore(launcher.settings, () => launcher.settings.preferences.matchSummaries)
    return (
      <Pages
        key={changed}
        tools={tools}
        dialect={dialect}
        summariesOn={summariesOn}
        onSummaries={() => launcher.openSettings("privacy")}
      />
    )
  }
}

/** The part beside a server that says whether the loadout in use fits it. */
export const openReady = async () => readyPart(await loadConfigsData())

const pageVersion = (): string => document.body.dataset.version ?? ""

function dialectOf({ paired, extended, settings }: Launcher): ConfigDialect {
  return (paired ? settings.preferences.preferExtended : extended) ? "cod2x" : "stock"
}

function useHash(): string {
  return useSyncExternalStore(
    (listener) => {
      addEventListener("hashchange", listener)
      return () => removeEventListener("hashchange", listener)
    },
    () => location.hash
  )
}

/** "From pasted text · Edited 6 Oct at 18:42" */
function about({ origin }: ConfigMetadata, last: ConfigHistoryEntry | undefined): string {
  return [originWords(origin), last ? `Edited ${when(historyDate(last))}` : null].filter(Boolean).join(" · ")
}

function originWords({ source, credit }: ConfigOrigin): string | null {
  if (!source) {
    return null
  }
  if (credit) {
    return `From ${credit}’s setup`
  }
  if (source === "paste" || source === "drop") {
    return source === "paste" ? "From pasted text" : "From dropped text"
  }
  return `From ${URL.canParse(source) && source.startsWith("https:") ? new URL(source).hostname : source}`
}

const onMac = /Mac/.test(navigator.userAgent)
const typing = (target: EventTarget | null): boolean =>
  isHtmlElement(target) &&
  (target.isContentEditable || target.matches("input:not([type=range]), textarea, select"))

function Pages({
  tools,
  dialect,
  summariesOn,
  onSummaries,
}: {
  tools: Tools
  dialect: ConfigDialect
  summariesOn: boolean
  onSummaries: () => void
}) {
  const { data, files, configs, checker, checkup, importer, setups, sharing, view, keyboard, gameKeys } =
    tools
  const state = useStore(configs)
  const light = useLight()
  const { saved, snapshot } = useStore(setups)
  useStore(sharing)
  const { actions, field } = useAdd(configs, importer)
  const route = configsRoute(useHash())
  const wanted = route.place === "loadout" ? route.id : null
  const [sheet, setSheet] = useState<"new" | "rename" | null>(null)
  const [jumping, setJumping] = useState(false)
  const list = useMemo(() => new ConfigSettingsList(data.catalog, dialect), [data, dialect])
  const [filter, setFilter] = useState<HistoryFilterValue>("all")
  const confirm = useConfirm()
  const { current, loadouts, running, history, failure, notice } = state
  const tab =
    route.place === "loadout"
      ? (tabs.find((known) => known.tab === route.tab)?.tab ?? tabs[0].tab)
      : tabs[0].tab

  const open = useEffectEvent(
    () => void configs.open(wanted ?? configs.state.current?.profile.id ?? null, data.catalog)
  )
  useEffect(() => {
    open()
    void setups.remember()
    // Without its records the page offers no Stop Sharing. Opening the Share sheet says why.
    sharing.remember().catch(() => undefined)
    const look = () => {
      if (document.visibilityState === "visible") {
        void configs.refresh()
      }
    }
    document.addEventListener("visibilitychange", look)
    return () => document.removeEventListener("visibilitychange", look)
  }, [configs, setups, sharing])
  useEffect(() => void configs.setDialect(dialect), [configs, dialect])
  useEffect(() => {
    if (configs.state.status === "ready" && wanted !== null) {
      void configs.show(wanted)
    }
  }, [configs, wanted])

  // The game gives the files back when it closes. What it saved is read then, and becomes a snapshot.
  useEffect(() => {
    if (!running) {
      return
    }
    const waiting = new AbortController()
    void files.whenFree(waiting.signal).then((free) => {
      if (free) {
        open()
      }
    })
    return () => waiting.abort()
  }, [files, running])

  useEffect(() => {
    if (!notice) {
      return
    }
    const timer = setTimeout(() => configs.dismiss(), 8000)
    return () => clearTimeout(timer)
  }, [configs, notice])

  const shortcut = useEffectEvent((event: KeyboardEvent) => {
    if (
      !(event.metaKey || event.ctrlKey) ||
      event.shiftKey ||
      event.altKey ||
      document.querySelector("[role=dialog], [role=alertdialog]")
    ) {
      return
    }
    const key = event.key.toLowerCase()
    if (key === "z" && !typing(event.target) && configs.canUndo) {
      event.preventDefault()
      void configs.undo()
    } else if (key === "k" && current && route.place === "loadout") {
      event.preventDefault()
      setJumping(true)
    }
  })
  useEffect(() => {
    const press = (event: KeyboardEvent) => shortcut(event)
    // Ahead of the launcher's own Jump to…: over a loadout the same key looks through its settings.
    addEventListener("keydown", press, true)
    return () => removeEventListener("keydown", press, true)
  }, [])

  const create = async (name: string, from: string | null) => {
    setSheet(null)
    const id = await configs.create(name, from)
    if (id !== null) {
      location.hash = loadoutHash(id, tab)
    }
  }
  const duplicate = async (id: string) => {
    const copy = await configs.duplicate(id)
    if (copy !== null) {
      location.hash = loadoutHash(copy, tab)
    }
  }
  const remove = async ({ id, displayName }: { id: string; displayName: string }) => {
    const sure = await confirm({
      title: `Delete the loadout “${displayName}”?`,
      body: "Its settings, binds and history go with it. Your other loadouts aren’t affected. You can undo this until you leave the page.",
      action: "Delete Loadout",
      danger: true,
    })
    if (!sure) {
      return
    }
    await configs.remove(id)
    if (!configs.state.failure) {
      location.replace(loadoutsHash)
    }
  }

  const save = async (id: string) => {
    try {
      const read = await configs.peek(id)
      saveToComputer(fileName(read.metadata.displayName, ".cfg"), windowsExport(read))
    } catch (error) {
      configs.fail("Couldn’t save this loadout to your computer", error)
    }
  }
  const stopSharing = async ({ id, displayName }: { id: string; displayName: string }) => {
    const sure = await confirm({
      title: `Stop sharing “${displayName}”?`,
      body: "It is taken off Player Setups for everyone. Copies other players already imported stay with them.",
      action: "Stop Sharing",
    })
    if (sure) {
      await sharing.stop(id, displayName)
    }
  }
  const compareWith = (id: string) => {
    const compare = setups.comparison(id)
    const inUse = loadouts.find(({ isActive, problem }) => isActive && problem === null)
    if (!compare || !inUse) {
      return
    }
    view.set({ level: "expert", filter: null, text: false, found: null, compare })
    location.hash = loadoutHash(inUse.id, "settings")
  }

  const profile = current?.profile ?? null
  const standing = profile ? sharing.status(profile.id, snapshot) : null
  const menu = profile && (
    <DropdownMenu>
      <DropdownMenuTrigger
        render={<Button variant="icon" size="icon" aria-label="More actions for this loadout" />}
      >
        <EllipsisIcon aria-hidden />
      </DropdownMenuTrigger>
      <DropdownMenuContent align="end" className="min-w-67">
        <DropdownMenuItem disabled={running || profile.isActive} onClick={() => void configs.use(profile.id)}>
          Use for Next Game
        </DropdownMenuItem>
        <DropdownMenuSeparator />
        <DropdownMenuItem disabled={running} onClick={() => setSheet("new")}>
          New Loadout…
        </DropdownMenuItem>
        <DropdownMenuItem disabled={running} onClick={() => void duplicate(profile.id)}>
          Duplicate “{profile.displayName}”
        </DropdownMenuItem>
        <DropdownMenuItem disabled={running} onClick={() => setSheet("rename")}>
          Rename “{profile.displayName}”…
        </DropdownMenuItem>
        <DropdownMenuItem onClick={() => void save(profile.id)}>Save to Computer…</DropdownMenuItem>
        {standing?.phase === "notShared" ? (
          <DropdownMenuItem disabled={running} onClick={() => void sharing.open(profile.id)}>
            Share with Other Players…
          </DropdownMenuItem>
        ) : (
          <DropdownMenuItem
            disabled={standing?.phase === "stopping"}
            onClick={() => void stopSharing(profile)}
          >
            Stop Sharing…
          </DropdownMenuItem>
        )}
        {standing?.phase === "listed" && (
          <DropdownMenuItem render={<a href={setupHash(standing.entry.id)} className="text-inherit" />}>
            Open in Player Setups
          </DropdownMenuItem>
        )}
        {standing?.phase === "waiting" && (
          <DropdownMenuItem
            render={
              <a
                href={standing.requestUrl}
                target="_blank"
                rel="noopener noreferrer"
                className="text-inherit"
              />
            }
          >
            View Request
          </DropdownMenuItem>
        )}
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
        saved={saved.length}
        shareOf={(id) => sharing.status(id, snapshot)}
        importer={importer}
        actions={actions}
        onNew={() => setSheet("new")}
        onFront={() => setups.search("")}
      />
      <main className="@container/page flex min-w-0 flex-1 flex-col">
        {route.place !== "loadout" && failure && (
          <div className="px-8 pbs-1 pbe-0 max-xl:px-5">
            <Failure title={failure.title} message={failure.message} onClose={() => configs.dismiss()} />
          </div>
        )}
        {route.place === "checker" && (
          <CheckerPage checker={checker} configs={configs} data={data} importer={importer} />
        )}
        {route.place !== "loadout" && route.place !== "checker" && (
          <SetupsBar
            setups={setups}
            status={route.place !== "setup"}
            onSearch={() => {
              if (route.place !== "setups") {
                location.hash = setupsHash()
              }
            }}
          />
        )}
        {route.place === "setups" && (
          <SetupsPage
            setups={setups}
            configs={configs}
            importer={importer}
            sharing={sharing}
            actions={actions}
            light={light}
            filter={route.filter}
          />
        )}
        {route.place === "saved" && <SavedPage setups={setups} />}
        {route.place === "setup" && (
          <SetupPage
            id={route.id}
            setups={setups}
            configs={configs}
            importer={importer}
            sharing={sharing}
            actions={actions}
            light={light}
            onCompare={
              loadouts.some(({ isActive, problem }) => isActive && problem === null)
                ? () => compareWith(route.id)
                : null
            }
          />
        )}
        {route.place === "loadout" && current && profile && (
          <>
            <div className={pageBar}>
              <nav aria-label="Loadout sections" className={barPill}>
                {tabs.map(({ tab: known, label }) => (
                  <a
                    key={known}
                    className={barItem}
                    href={loadoutHash(profile.id, known)}
                    aria-current={known === tab ? "page" : undefined}
                  >
                    {label}
                  </a>
                ))}
              </nav>
              <div className="flex-1" />
              <div className={barPill}>
                {tab === "binds" && (
                  <Button
                    variant="icon"
                    size="icon"
                    aria-label="Undo the last change"
                    disabled={running || !configs.canUndo}
                    onClick={() => void configs.undo()}
                  >
                    <Undo2Icon aria-hidden />
                  </Button>
                )}
                {tab === "settings" && (
                  <button
                    type="button"
                    aria-keyshortcuts="Meta+K Control+K"
                    className={cn(barItem, "px-3 text-foreground")}
                    onClick={() => setJumping(true)}
                  >
                    <SearchIcon aria-hidden className="size-3.75 text-muted-foreground" />
                    <span className="@max-2xl/page:sr-only">Jump to Any Setting</span>
                    <kbd className="font-sans text-xs font-normal text-hint @max-2xl/page:hidden">
                      {onMac ? "⌘K" : "Ctrl K"}
                    </kbd>
                  </button>
                )}
                {tab === "history" && (
                  <Button
                    variant="icon"
                    size="icon"
                    aria-label="Save a snapshot now"
                    disabled={running}
                    onClick={() => void configs.saveSnapshot()}
                  >
                    <PlusIcon aria-hidden />
                  </Button>
                )}
                {tab === "checkup" && (
                  <Button
                    variant="icon"
                    size="icon"
                    aria-label="Run the check-up again"
                    onClick={() => {
                      void checkup.readMatches()
                      void configs.refresh()
                    }}
                  >
                    <RefreshCwIcon aria-hidden />
                  </Button>
                )}
                {menu}
              </div>
            </div>
            <div className={pageBody}>
              <header className="flex shrink-0 flex-wrap items-end justify-between gap-x-5 gap-y-3 ps-1 pbe-5">
                <div className="flex max-w-full min-w-0 flex-auto flex-col gap-1">
                  <h1 className="t-page m-0 truncate">{profile.displayName}</h1>
                  <p className="t-sub m-0 truncate tabular-nums">{about(current.metadata, history[0])}</p>
                </div>
                <div className="flex min-w-0 flex-wrap items-center gap-3">
                  {profile.isActive ? (
                    <Status circle={false}>In use for your next game</Status>
                  ) : (
                    <Button size="md" disabled={running} onClick={() => void configs.use(profile.id)}>
                      Use for Next Game
                    </Button>
                  )}
                  {tab === "settings" && <LevelSwitch view={view} />}
                  {tab === "binds" && <BindsSwitch view={view} />}
                  {tab === "checkup" && <TuneSwitch checkup={checkup} />}
                  {tab === "history" && <HistoryFilter value={filter} onPick={setFilter} />}
                </div>
              </header>
              {running && (
                <Banner role="status" icon={<LockIcon aria-hidden />} className="mbe-5 shrink-0">
                  Configs are read-only while Call of Duty 2 is running in another tab. Changes you make in
                  the game appear here when it closes.
                </Banner>
              )}
              {failure && (
                <Failure title={failure.title} message={failure.message} onClose={() => configs.dismiss()} />
              )}
              {tab === "settings" && (
                <Settings
                  configs={configs}
                  view={view}
                  data={data}
                  list={list}
                  current={current}
                  running={running}
                />
              )}
              {tab === "binds" && (
                <Binds
                  key={profile.id}
                  configs={configs}
                  view={view}
                  data={data}
                  list={list}
                  gameKeys={gameKeys}
                  keyboard={keyboard}
                  current={current}
                  running={running}
                />
              )}
              {tab === "checkup" && (
                <CheckupPage
                  key={profile.id}
                  checkup={checkup}
                  view={view}
                  data={data}
                  current={current}
                  running={running}
                  match={route.match}
                  summariesOn={summariesOn}
                  onTurnOn={onSummaries}
                />
              )}
              {tab === "history" && (
                <History
                  key={profile.id}
                  configs={configs}
                  current={current}
                  catalog={data.catalog}
                  gameKeys={gameKeys}
                  filter={filter}
                />
              )}
            </div>
          </>
        )}
        {route.place === "loadout" && !current && state.status !== "loading" && (
          <div className={pageBody}>
            <h1 className="sr-only">My loadouts</h1>
            {failure ? (
              <Failure title={failure.title} message={failure.message} onClose={() => configs.dismiss()} />
            ) : (
              <Empty title="No loadouts yet" className="flex-1 justify-center">
                <p className="t-sub m-0 max-w-90">
                  A loadout keeps your settings and binds under one name. Make one here, or start the game
                  once and its own player profile appears in this list.
                </p>
                <Button size="md" variant="prominent" disabled={running} onClick={() => setSheet("new")}>
                  New Loadout…
                </Button>
              </Empty>
            )}
          </div>
        )}
      </main>
      {jumping && current && profile && (
        <Jump
          list={list}
          catalog={data.catalog}
          current={current}
          onClose={() => setJumping(false)}
          onPick={({ setting }) => {
            setJumping(false)
            view.set({
              level: "expert",
              group: setting.group,
              filter: null,
              text: false,
              found: setting.name,
            })
            if (tab !== "settings") {
              location.hash = loadoutHash(profile.id, "settings")
            }
          }}
        />
      )}
      {sheet === "new" && (
        <NewLoadoutSheet
          loadouts={loadouts}
          onCreate={(name, from) => void create(name, from)}
          onClose={() => setSheet(null)}
        />
      )}
      {sheet === "rename" && profile && (
        <RenameLoadoutSheet
          loadout={profile}
          loadouts={loadouts}
          onRename={(name) => {
            setSheet(null)
            void configs.rename(profile.id, name)
          }}
          onClose={() => setSheet(null)}
        />
      )}
      {field}
      <DropArea importer={importer} disabled={running || sheet !== null || route.place === "checker"} />
      <ImportSheets
        importer={importer}
        configs={configs}
        catalog={data.catalog}
        actions={actions}
        onDone={(id) => {
          location.hash = loadoutHash(id)
        }}
      />
      <ShareSheets sharing={sharing} version={pageVersion()} />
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
        <p className="m-0 min-w-0 flex-1 wrap-anywhere">
          <b className="font-semibold">{title}.</b> {message}
        </p>
        <Button
          variant="icon"
          size="icon-sm"
          className="-my-1"
          aria-label="Close this message"
          onClick={onClose}
        >
          <XIcon aria-hidden />
        </Button>
      </div>
    </Banner>
  )
}
