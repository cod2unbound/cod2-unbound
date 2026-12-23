/* Wiring: one settings record, one server list and one setup for the page, created once from the page's globals. */
import { isConfigsHash } from "@/lib/configs-door"
import { attention, type Attention } from "@/lib/attention.ts"
import { checkRevision, trimDownloads } from "@/lib/game-data.ts"
import type { WatchedRecording } from "@/lib/env"
import { GameTab } from "@/lib/game-tab.ts"
import type { PaneName } from "@/lib/jump.ts"
import { JoinChoices, settleJoin } from "@/lib/join-choice.ts"
import { lastMatch, matchSummaries, type LastMatch } from "@/lib/last-match.ts"
import { loadoutChoices, type LoadoutChoice } from "@/lib/loadouts.ts"
import { NewsFeed } from "@/lib/news.ts"
import type { PageName } from "@/lib/pages.ts"
import { PlayerKey } from "@/lib/player-key.ts"
import { Hosting } from "@/lib/hosting"
import { isLibraryHash } from "@/lib/library-door"
import { ServerBrowser } from "@/lib/servers"
import { LauncherSettings } from "@/lib/settings.ts"
import { browserCheck, firstVisit, phone, Setup } from "@/lib/setup.ts"

type Listener = () => void
/** The one sheet that is open over the page, if any. Settings is a dialog of its own and can lie under one. */
export type SheetName = "jump" | "shortcuts" | "news" | "report" | "key"

/* Page-level state that is not owned by one controller: which page, the notice line, the update check. */
class PageState {
  listeners = new Set<Listener>()
  state = {
    page: "home" as PageName,
    settingsOpen: false,
    settingsPane: "general" as PaneName,
    sheet: null as SheetName | null,
    notice: "",
    newer: false,
    revision: "unchecked" as "unchecked" | "checking" | "current" | "newer" | "failed",
    revisionTime: "",
    revisionOnOpen: false,
    versionMenu: false,
    /** The recording that is about to start. */
    watching: null as WatchedRecording | null,
    // Everything was removed since the page opened, so the game isn’t set up any more.
    emptied: false,
    // Goes up when what Configs keeps was changed outside its page.
    recordsChanged: 0,
    // What Home says about the next game and the last one.
    attention: null as Attention | null,
    loadouts: [] as LoadoutChoice[],
    match: null as LastMatch | null,
  }
  subscribe(listener: Listener) {
    this.listeners.add(listener)
    return () => this.listeners.delete(listener)
  }
  set(patch: Partial<PageState["state"]>) {
    this.state = { ...this.state, ...patch }
    for (const listener of this.listeners) listener()
  }
}

export function createLauncher() {
  const body = document.body.dataset
  const paired = body.layout === "paired"
  const edition = body.edition || ""
  const extended = paired || edition === "CoD2x"
  const settings = new LauncherSettings()
  const page = new PageState()
  const setup = new Setup({ paired, settings })
  const choices = new JoinChoices()
  const servers = new ServerBrowser({
    paired,
    extended,
    preferences: () => settings.preferences,
    autoRefresh: () => settings.page.autoRefresh,
    setupOpen: () => setup.state.open,
    launch: (address, options, folder, relay, password, recording) =>
      choices.launch(address, options, folder, relay, password, recording, reason => {
        servers.notify(reason)
        look()
      }),
  })
  const news = new NewsFeed()
  const gameTab = new GameTab()
  const playerKey = new PlayerKey()
  const hosting = new Hosting({ notify: notice => page.set({ notice }) })
  if (settings.problem) page.set({ notice: settings.problem })

  // Theme: the saved choice, or the system's while "Match System" is chosen.
  const system = matchMedia("(prefers-color-scheme: light)")
  const applyTheme = () => {
    document.documentElement.dataset.theme = settings.theme(settings.page.appearance, system.matches)
  }
  system.addEventListener("change", applyTheme)
  settings.subscribe(applyTheme)
  applyTheme()

  const follow = () => {
    servers.navigate()
    const before = page.state.page
    hosting.navigate()
    const next = servers.page || hosting.state.open ? "servers"
      : isLibraryHash(location.hash) ? "library"
      : isConfigsHash(location.hash) ? "configs" : "home"
    page.set({ page: next })
    // Home draws from what the other pages may have changed.
    if (next === "home" && before !== "home") look()
  }

  const trim = async () => {
    const notice = await trimDownloads(() => settings.storedLimit())
    if (notice) page.set({ notice })
  }

  const showLoadouts = async () => page.set({ loadouts: await loadoutChoices().catch(() => []) })
  const lookAtMatches = () => matchSummaries().then(matches => page.set({ match: lastMatch(matches) }), () => page.set({ match: null }))
  /* What another tab, the game or the browser itself may have changed since the page last looked. */
  const look = async () => {
    gameTab.look()
    // The game may have played with another loadout on one server. Before anything reads which one is in use, that ends.
    if (!choices.starting) await settleJoin().catch(() => undefined)
    lookAtMatches()
    attention().then(found => page.set({ attention: found }), () => page.set({ attention: null }))
    await showLoadouts()
  }
  let playing = false
  gameTab.subscribe(() => {
    const over = playing && !gameTab.state.running
    playing = gameTab.state.running
    if (over) look()
  })
  const loadoutUsed = async (id: string) => {
    const failure = await import("@/components/configs").then(({ chooseLoadout }) => chooseLoadout(id), () => "Couldn’t choose this loadout. Load the page again, then try once more.")
    await showLoadouts()
    if (failure) page.set({ notice: failure })
    return failure === null
  }

  let checking: AbortController | null = null
  const checkUpdate = async (manual = false) => {
    checking?.abort()
    const current = (checking = new AbortController())
    const timer = setTimeout(() => current.abort(), 8000)
    page.set({ revision: "checking" })
    const result = await checkRevision(body.revision, current.signal)
    clearTimeout(timer)
    if (checking !== current) return
    checking = null
    const time = new Date().toLocaleTimeString([], { hour: "2-digit", minute: "2-digit" })
    page.set({
      revision: result,
      revisionTime: time,
      revisionOnOpen: !manual,
      newer: result === "newer" || (!manual && page.state.newer),
    })
  }

  setup.subscribe(() => {
    if (setup.state.open || setup.state.result === undefined) return
    servers.setupClosed(setup.state.result === "finish")
    if (setup.state.result === "finish") page.set({ emptied: false })
    playerKey.load()
    look()
  })

  return {
    paired,
    edition,
    extended,
    settings,
    page,
    setup,
    servers,
    hosting,
    news,
    gameTab,
    playerKey,
    choices,
    useLoadout: loadoutUsed,
    /** Goes to a page now, without waiting for the browser to say that the address changed. */
    goTo(place: string) {
      location.hash = place
      follow()
    },
    openSettings(pane: PaneName = "general") { page.set({ settingsOpen: true, settingsPane: pane, sheet: null }) },
    /** Joins through a link, as every join from outside the list does: that one server is asked first. */
    async join(address: string, loadout?: string) {
      if (loadout === undefined || await loadoutUsed(loadout)) location.hash = "join=" + address
    },
    lookAtMatches,
    /** Everything was removed: the page shows a browser that has nothing. */
    startOver() {
      page.set({ emptied: true, recordsChanged: page.state.recordsChanged + 1 })
      settings.reload()
      servers.reloadSaved(null)
      hosting.reload(null)
      playerKey.load()
      look()
    },
    unsupported: browserCheck(),
    phone: phone(),
    checkUpdate,
    /** The page behind the starting card: only what Home draws, with nothing asked of the network. */
    showBehindStart() {
      lookAtMatches()
      showLoadouts()
    },
    start() {
      addEventListener("storage", event => {
        if (event.key === settings.key || event.key === null) settings.reload()
        servers.reloadSaved(event.key)
        hosting.reload(event.key)
      })
      addEventListener("hashchange", follow)
      document.addEventListener("visibilitychange", () => { if (document.visibilityState === "visible") look() })
      addEventListener("pagehide", () => servers.pagehide())
      addEventListener("pageshow", event => {
        if (event.persisted) {
          settings.reload()
          servers.reloadSaved(null)
          hosting.reload(null)
          follow()
          trim()
        }
      })
      // Setup opens first, so that a join link opened on a first visit waits for it and its last step offers to join.
      // A failed start offers Set Up Again, which comes back here as #setup.
      if (location.hash === "#setup") {
        history.replaceState(null, "", "#home")
        setup.open()
      } else if (firstVisit()) setup.open()
      follow()
      trim()
      if (settings.page.newerNotice) checkUpdate()
      news.load()
      playerKey.load()
      look()
    },
  }
}

export type Launcher = ReturnType<typeof createLauncher>
