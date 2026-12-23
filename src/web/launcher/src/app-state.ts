/* Wiring: one settings record, one server list and one setup for the page, created once from the page's globals. */
import { checkRevision, trimDownloads } from "@/lib/game-data.ts"
import { Hosting } from "@/lib/hosting"
import { ServerBrowser } from "@/lib/servers"
import { LauncherSettings, type Appearance } from "@/lib/settings.ts"
import { browserCheck, firstVisit, phone, Setup } from "@/lib/setup.ts"

type Listener = () => void

/* Page-level state that is not owned by one controller: which page, the notice line, the update check. */
class PageState {
  listeners = new Set<Listener>()
  state = {
    page: "home" as "home" | "servers",
    settingsOpen: false,
    settingsPane: "general",
    notice: "",
    newer: false,
    revision: "unchecked" as "unchecked" | "checking" | "current" | "newer" | "failed",
    revisionTime: "",
    revisionOnOpen: false,
    versionMenu: false,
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
  const servers = new ServerBrowser({
    paired,
    extended,
    preferences: () => settings.preferences,
    autoRefresh: () => settings.page.autoRefresh,
    setupOpen: () => setup.state.open,
    launch: (address, options, folder, relay, password) =>
      GameLaunch.launch(address, options, folder, relay, password),
  })
  const hosting = new Hosting({
    notify: notice => page.set({ notice }),
    // A server without the original game's page would start another edition than it says.
    ...((paired || !extended) && {
      play: (handed: string) => GameLaunch.launch(null, settings.preferences, paired ? "stock" : "", null, undefined, handed),
    }),
  })
  if (settings.problem) page.set({ notice: settings.problem })

  // Theme: the saved choice, or the system's while "Match System" is chosen.
  const system = matchMedia("(prefers-color-scheme: light)")
  let preview: Appearance | null = null
  const applyTheme = () => {
    document.documentElement.dataset.theme = settings.theme(preview ?? settings.page.appearance, system.matches)
  }
  system.addEventListener("change", applyTheme)
  settings.subscribe(applyTheme)
  applyTheme()

  const follow = () => {
    servers.navigate()
    hosting.navigate()
    page.set({ page: servers.page || hosting.state.open ? "servers" : "home" })
  }

  const trim = async () => {
    const notice = await trimDownloads(() => settings.storedLimit())
    if (notice) page.set({ notice })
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
    if (!setup.state.open && setup.state.result !== undefined) servers.setupClosed(setup.state.result === "finish")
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
    unsupported: browserCheck(),
    phone: phone(),
    previewTheme(choice: Appearance | null) {
      preview = choice
      applyTheme()
    },
    checkUpdate,
    start() {
      addEventListener("storage", event => {
        if (event.key === settings.key || event.key === null) settings.reload()
        servers.reloadSaved(event.key)
        hosting.reload(event.key)
      })
      addEventListener("hashchange", follow)
      // A server that ended with its tab has told nobody.
      document.addEventListener("visibilitychange", () => { if (!document.hidden && hosting.state.open) void hosting.followRuns() })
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
    },
  }
}

export type Launcher = ReturnType<typeof createLauncher>
