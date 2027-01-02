/* Wiring: one settings record, one server list and one setup for the page, created once from the page's globals. */
import { offerTranslations } from "@/lib/translations"
import { isConfigsHash } from "@/lib/configs-door"
import { attention, gameFilesHere } from "@/lib/attention.ts"
import type { Attention } from "@/lib/attention.ts"
import { checkRevision, trimDownloads } from "@/lib/game-data.ts"
import type { WatchedRecording } from "@/lib/env"
import { GameTab } from "@/lib/game-tab.ts"
import type { PaneName } from "@/lib/jump.ts"
import { JoinChoices, settleJoin } from "@/lib/join-choice.ts"
import { lastMatch, matchSummaries } from "@/lib/last-match.ts"
import type { LastMatch } from "@/lib/last-match.ts"
import { loadoutChoices } from "@/lib/loadouts.ts"
import type { LoadoutChoice } from "@/lib/loadouts.ts"
import { NewsFeed } from "@/lib/news.ts"
import type { PageName } from "@/lib/pages.ts"
import { PlayerKey } from "@/lib/player-key.ts"
import { hostEngines, Hosting } from "@/lib/hosting"
import { isLibraryHash } from "@/lib/library-door"
import { ServerBrowser } from "@/lib/servers"
import { CrashSender } from "@/lib/crash-reports.ts"
import { browserName, displaySize, systemName } from "@/lib/report.ts"
import { loadPart } from "@/lib/load-part.ts"
import { crashService, usageService } from "@/lib/services.ts"
import { features } from "@/lib/features.ts"
import { SteamSetup } from "@/lib/setup-steam.ts"
import { steamPlace } from "@/lib/steam-offer.ts"
import { LauncherSettings } from "@/lib/settings.ts"
import { browserCheck, firstVisit, phone, touchEnabled, Setup } from "@/lib/setup.ts"
import type { Question } from "@/lib/setup.ts"
import { UsageData } from "@/lib/usage-data.ts"
import { usageFacts } from "@/lib/usage-events.ts"
import type { JoinSource } from "@/lib/usage-events.ts"
import { recordEnd, recordStart, watchUsage } from "@/lib/usage-watch.ts"

type Listener = () => void
/** The one sheet that is open over the page, if any. Settings is a dialog of its own and can lie under one. */
export type SheetName =
  | "jump"
  | "shortcuts"
  | "news"
  | "report"
  | "key"
  | "saveReport"
  | "log"
  | "allowReports"
  | "acknowledgements"
  | Question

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
    // No game files here: setup was left before they were chosen, or the browser cleared them.
    noFiles: false,
    // Goes up when what Configs keeps was changed outside its page.
    recordsChanged: 0,
    // What Home says about the next game and the last one.
    attention: null as Attention | null,
    loadouts: [] as Array<LoadoutChoice>,
    match: null as LastMatch | null,
  }
  subscribe(listener: Listener) {
    this.listeners.add(listener)
    return () => this.listeners.delete(listener)
  }
  set(patch: Partial<PageState["state"]>) {
    this.state = { ...this.state, ...patch }
    for (const listener of this.listeners) {
      listener()
    }
  }
}

export function createLauncher() {
  const body = document.body.dataset
  const paired = body.layout === "paired"
  const edition = body.edition || ""
  const extended = paired || edition === "CoD2x"
  const settings = new LauncherSettings()
  const page = new PageState()
  const facts = () => ({
    release: body.version ?? "",
    browser: browserName(navigator),
    system: systemName(navigator),
  })
  const usage = new UsageData({
    service: usageService(body.usageKey, body.usageAddress),
    settings,
    facts: () => {
      const { release: app, browser, system } = facts()
      // Zero counts as unknown.
      const { width, height } = displaySize(window) ?? { width: 0, height: 0 }
      return usageFacts({
        app,
        browser,
        system,
        display_width: width,
        display_height: height,
        language: navigator.language.split("-")[0],
      })
    },
  })
  const crashes = new CrashSender({
    service: crashService(body.crashReports),
    settings,
    facts,
    privateWords: async () => (await loadPart(() => import("@/lib/report-files.ts"))).privateWords(settings),
  })
  /** Keeps an answer, which counts at once. */
  const answer = (question: Question, yes: boolean, where: "setup" | "sheet" | "settings"): boolean => {
    if (question === "usage") {
      return usage.answer(yes, where)
    }
    try {
      settings.save(settings.preferences, undefined, { ...settings.page, crashReports: yes ? "yes" : "no" })
      return true
    } catch {
      return false
    }
  }
  const steamSite = `${location.origin}/steam/`
  const steam = features.steamDownload
    ? new SteamSetup({
        place: () => steamPlace({ fetch: fetch.bind(window), site: steamSite }),
        download: async () => {
          const { downloadFromSteam } = await loadPart(() => import("@/lib/steam-download.ts"))
          return (language, events, signal) =>
            downloadFromSteam(
              language,
              events,
              {
                fetch: fetch.bind(window),
                site: steamSite,
                store: Cod2Fs.download,
                locks: navigator.locks,
              },
              signal
            )
        },
      })
    : null
  const setup = new Setup({
    paired,
    settings,
    steam,
    questions: {
      asked: () => [
        ...(crashes.service ? ["crash" as const] : []),
        ...(usage.service && settings.page.usageData === "" ? ["usage" as const] : []),
      ],
      answer: (question, yes) => answer(question, yes, "setup"),
    },
    configs: async () =>
      (await loadPart(() => import("@/components/setup-import"))).openSetupImport(
        (paired ? settings.preferences.preferExtended : extended) ? "cod2x" : "stock"
      ),
  })
  const choices = new JoinChoices()
  /** The one question this player still owes an answer, asked over Home once the page is still. */
  const owed = (): Question | null =>
    crashes.service && settings.page.crashReports === ""
      ? "crash"
      : usage.service && settings.page.usageData === ""
        ? "usage"
        : null
  const servers = new ServerBrowser({
    paired,
    extended,
    preferences: () => settings.preferences,
    autoRefresh: () => settings.page.autoRefresh,
    setupOpen: () => setup.state.open,
    // Another tab may have stored the key since this page looked.
    hasKey: () => !!playerKey.state.lastFour || playerKey.load().then(() => !!playerKey.state.lastFour),
    launch: (address, options, folder, relay, password, recording) => {
      const how = address === null ? null : jump?.address === address ? jump.how : servers.joinSource(address)
      jump = null
      choices.launch(address, options, folder, relay, password, recording, {
        started: () => {
          if (COD2_CODX_147 && (paired ? folder === "cod2x" : extended)) {
            void offerTranslations().catch(() => undefined)
          }
          return recordStart(usage, {
            extended: paired ? folder === "cod2x" : extended,
            preferences: options,
            join: how && { how, extended: servers.list.servers.get(address ?? "")?.extended ?? null },
          })
        },
        failed: (reason) => {
          servers.notify(reason)
          void look()
        },
      })
    },
  })
  /** The server that Home or Jump to joins. It goes the way a link does. */
  let jump: { readonly address: string; readonly how: JoinSource } | null = null
  const news = new NewsFeed()
  const gameTab = new GameTab()
  const playerKey = new PlayerKey()
  const hosting = new Hosting({
    gameTab,
    notify: (notice) => page.set({ notice }),
    games: paired ? hostEngines : [extended ? "cod2x" : "original"],
    play: (handed, game) => {
      GameLaunch.launch(
        null,
        settings.preferences,
        paired ? game.edition : "",
        null,
        undefined,
        undefined,
        handed
      )
      const reach = hosting.running()?.reach === "listed" ? "the internet" : "people with the address"
      usage.record("hosting started", { reach, game: game.name })
      if (COD2_CODX_147 && game.extended) {
        void offerTranslations().catch(() => undefined)
      }
      recordStart(usage, { extended: game.extended, preferences: settings.preferences, join: null })
    },
  })
  if (settings.problem) {
    page.set({ notice: settings.problem })
  }
  watchUsage({ usage, settings, page, setup, servers, hosting })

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
    const next =
      servers.page || hosting.state.open
        ? "servers"
        : isLibraryHash(location.hash)
          ? "library"
          : isConfigsHash(location.hash)
            ? "configs"
            : "home"
    page.set({ page: next })
    // Home draws from what the other pages may have changed.
    if (next === "home" && before !== "home") {
      void look()
    }
  }

  const trim = async () => {
    const notice = await trimDownloads(() => settings.storedLimit())
    if (notice) {
      page.set({ notice })
    }
  }

  const showLoadouts = async () => page.set({ loadouts: await loadoutChoices().catch(() => []) })
  const lookAtMatches = () =>
    matchSummaries().then(
      (matches) => page.set({ match: lastMatch(matches) }),
      () => page.set({ match: null })
    )
  /* What another tab, the game or the browser itself may have changed since the page last looked. */
  const look = async () => {
    void gameTab.look()
    // The game may have played with another loadout on one server. Before anything reads which one is in use, that ends.
    if (!choices.starting && !page.state.watching) {
      await settleJoin().catch(() => undefined)
    }
    void lookAtMatches()
    void gameFilesHere(paired ? ["stock/", "cod2x/"] : [""]).then((here) => page.set({ noFiles: !here }))
    attention().then(
      (found) => page.set({ attention: found }),
      () => page.set({ attention: null })
    )
    await showLoadouts()
  }
  let playing = false
  gameTab.subscribe(() => {
    const over = playing && !gameTab.state.running
    playing = gameTab.state.running
    if (over) {
      void look()
    }
  })
  const loadoutUsed = async (id: string) => {
    const failure = await loadPart(() => import("@/components/configs")).then(
      ({ chooseLoadout }) => chooseLoadout(id),
      () => "Couldn’t choose this loadout. Load the page again, then try once more."
    )
    await showLoadouts()
    if (failure) {
      page.set({ notice: failure })
    }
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
    if (checking !== current) {
      return
    }
    checking = null
    const time = new Date().toLocaleTimeString("en-GB", { hour: "2-digit", minute: "2-digit" })
    page.set({
      revision: result,
      revisionTime: time,
      revisionOnOpen: !manual,
      newer: result === "newer" || (!manual && page.state.newer),
    })
  }

  setup.subscribe(() => {
    if (setup.state.open || setup.state.result === undefined) {
      return
    }
    servers.setupClosed(setup.state.result === "finish")
    // Setup can be left before its last step and still have brought the game files back.
    if (setup.state.result === "finish" || (page.state.emptied && setup.state.ready)) {
      page.set({ emptied: false, recordsChanged: page.state.recordsChanged + 1 })
    }
    void playerKey.load()
    void look()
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
    openSettings(pane: PaneName = "general") {
      page.set({ settingsOpen: true, settingsPane: pane, sheet: null })
    },
    /** Joins through a link, as every join from outside the list does: that one server is asked first. */
    async join(address: string, loadout?: string) {
      if (loadout !== undefined && !(await loadoutUsed(loadout))) {
        return
      }
      jump = { address, how: servers.favorites.has(address) ? "from a favourite" : "from the list" }
      location.hash = "join=" + address
    },
    lookAtMatches,
    usage,
    crashes,
    facts,
    answer,
    /** A question was answered or put off. The next one follows only an answer. */
    asked() {
      page.set({
        sheet:
          page.state.sheet === "crash" && settings.page.crashReports !== "" && owed() === "usage"
            ? "usage"
            : null,
      })
    },
    /** Everything was removed: the page shows a browser that has nothing. */
    startOver() {
      page.set({ emptied: true, recordsChanged: page.state.recordsChanged + 1 })
      settings.reload()
      servers.reloadSaved(null)
      servers.forgetList()
      hosting.startOver()
      void playerKey.load()
      void look()
    },
    unsupported: browserCheck(),
    phone: phone() && !touchEnabled(),
    touch: touchEnabled(),
    checkUpdate,
    /** The page behind the starting card: only what Home draws, with nothing asked of the network. */
    showBehindStart() {
      void lookAtMatches()
      void showLoadouts()
    },
    start() {
      // Before Setup can open: what a page sends waits until setup is over.
      usage.start()
      recordEnd(usage, GameLaunch.scope, sessionStorage)
      void crashes.send()
      addEventListener("storage", (event) => {
        if (event.key === settings.key || event.key === null) {
          settings.reload()
        }
        servers.reloadSaved(event.key)
        hosting.reload(event.key)
      })
      addEventListener("hashchange", follow)
      document.addEventListener("visibilitychange", () => {
        if (document.visibilityState !== "visible") {
          return
        }
        void look()
        // A server that ended with its tab has told nobody.
        if (hosting.state.open) {
          void hosting.followRuns()
        }
      })
      addEventListener("pagehide", () => servers.pagehide())
      addEventListener("pageshow", (event) => {
        if (event.persisted) {
          settings.reload()
          servers.reloadSaved(null)
          hosting.reload(null)
          follow()
          void trim()
        }
      })
      // Setup opens first, so that a join link opened on a first visit waits for it and its last step offers to join.
      // A failed start offers Set Up Again, which comes back here as #setup, or as #key when only the key is missing.
      if (location.hash === "#setup") {
        history.replaceState(null, "", "#home")
        setup.open()
      } else if (location.hash === "#key") {
        history.replaceState(null, "", "#home")
        page.set({ sheet: "key" })
      } else if (firstVisit()) {
        setup.open()
      } else {
        setTimeout(() => {
          // One thing at a time: Home says first that the game crashed.
          let crashed = false
          try {
            crashed = sessionStorage.getItem(`${GameLaunch.scope}stopped`) !== null
          } catch {
            /* No storage, no notice. */
          }
          const question = owed()
          if (
            question &&
            !location.hash.startsWith("#library/watch=") &&
            !crashed &&
            !setup.state.open &&
            !page.state.settingsOpen &&
            page.state.sheet === null &&
            !crashes.state.status
          ) {
            page.set({ sheet: question })
          }
        }, 1500)
      }
      follow()
      void trim()
      if (settings.page.newerNotice) {
        void checkUpdate()
      }
      void news.load()
      void playerKey.load()
      void look()
    },
  }
}

export type Launcher = ReturnType<typeof createLauncher>
