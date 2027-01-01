import { isObject, parseJson } from "../core/json.ts"
import { lookup } from "../core/lookup.ts"
import { configsTabs } from "./configs-route.ts"
import { isConfigsHash, configsHash } from "./configs-door.ts"
import { graphicsName } from "./report.ts"
import type { PaneName } from "./jump.ts"
import type { PageName } from "./pages.ts"
import type { LaunchPreferences } from "./server-state.ts"
import { listLost } from "./servers.ts"
import type { LauncherSettings, PageSettings } from "./settings.ts"
import type { Setup, Step } from "./setup.ts"
import type { UsageData } from "./usage-data.ts"
import type { JoinSource, ScreenName, UsageFields } from "./usage-events.ts"

// Tells usage data what happens on the page, by watching the page's own state. Nothing below reads a name, an address or
// anything typed; usage-events.ts would refuse it.

type Started = UsageFields<"game started">
type Store<State> = { readonly state: State; subscribe(listener: () => void): () => void }

export const gameNames = (extended: boolean): Started["game"] => (extended ? "CoD2x" : "Original 1.3")
export const openedNames = (display: LaunchPreferences["display"]): Started["display_mode"] =>
  display === "window" ? "in the tab" : "full screen"

const stepNames: Readonly<Record<Step, UsageFields<"setup step reached">["step"]>> = {
  welcome: "Welcome",
  data: "Game data",
  key: "CD key",
  yours: "Make it yours",
  crash: "Crash reports",
  usage: "Usage data",
  ready: "Ready",
}
const paneNames: Readonly<Record<PaneName, ScreenName>> = {
  general: "Settings › General",
  display: "Settings › Display",
  data: "Settings › Game Data",
  privacy: "Settings › Privacy",
  updates: "Settings › Updates",
  advanced: "Settings › Advanced",
  about: "Settings › About",
}
const pageNames: Readonly<Record<PageName, ScreenName>> = {
  home: "Home",
  servers: "Servers",
  library: "Library",
  configs: "Configs",
}
const configsNames = {
  setups: "Configs › Player Setups",
  setup: "Configs › Player Setup",
  saved: "Configs › Saved",
  checker: "Configs › Check a Config",
  settings: "Configs › Loadout settings",
  binds: "Configs › Binds",
  checkup: "Configs › Check-up",
  history: "Configs › History",
} as const satisfies Readonly<Record<string, ScreenName>>

/** The page of Configs from the part of the address behind "#configs", which can also name a loadout. That is left out. */
export function configsScreen(hash: string): ScreenName | null {
  if (!isConfigsHash(hash)) {
    return null
  }
  const [place = "", , tab] = hash.slice(configsHash.length + 1).split("/")
  if (place !== "loadout") {
    return lookup(configsNames, place) ?? null
  }
  return lookup(configsNames, configsTabs.find((known) => known === tab) ?? "settings") ?? null
}

interface Choices {
  readonly preferences: LaunchPreferences
  readonly page: PageSettings
}

/** The events for the settings that one change changed. */
export function settingChanges(
  before: Choices,
  after: Choices
): ReadonlyArray<UsageFields<"setting changed">> {
  const changes: Array<UsageFields<"setting changed">> = []
  const compare = <Value>(old: Value, now: Value, change: UsageFields<"setting changed">): void => {
    if (old !== now) {
      changes.push(change)
    }
  }
  compare(before.preferences.preferExtended, after.preferences.preferExtended, {
    setting: "Game version",
    value: gameNames(after.preferences.preferExtended),
  })
  compare(before.preferences.display, after.preferences.display, {
    setting: "Open the game",
    value: openedNames(after.preferences.display),
  })
  compare(before.preferences.renderer, after.preferences.renderer, {
    setting: "Graphics",
    value: graphicsName(after.preferences.renderer),
  })
  compare(before.preferences.renderScale, after.preferences.renderScale, {
    setting: "Render scale",
    value: after.preferences.renderScale,
  })
  compare(before.preferences.matchSummaries, after.preferences.matchSummaries, {
    setting: "Match summaries",
    value: after.preferences.matchSummaries,
  })
  compare(before.preferences.extraOptions, after.preferences.extraOptions, {
    setting: "Extra launch options",
  })
  compare(before.page.appearance, after.page.appearance, {
    setting: "Appearance",
    value: after.page.appearance,
  })
  compare(before.page.autoRefresh, after.page.autoRefresh, {
    setting: "Refresh the server list when Servers opens",
    value: after.page.autoRefresh,
  })
  compare(before.page.newerNotice, after.page.newerNotice, {
    setting: "Tell me when a newer version is ready",
    value: after.page.newerNotice,
  })
  compare(before.page.crashReports, after.page.crashReports, {
    setting: "Send crash reports to CoD2 Unbound",
    value: after.page.crashReports === "yes",
  })
  return changes
}

const lists = { servers: "all", favorites: "favorites", recent: "recent" } as const

export function watchUsage({
  usage,
  settings,
  page,
  setup,
  servers,
  hosting,
}: {
  readonly usage: UsageData
  readonly settings: LauncherSettings
  readonly page: Store<{
    readonly page: PageName
    readonly settingsOpen: boolean
    readonly settingsPane: PaneName
    readonly revision: string
    readonly revisionOnOpen: boolean
  }>
  readonly setup: Setup
  readonly servers: Store<{
    readonly refreshing: boolean
    readonly status: string
    readonly page: keyof typeof lists | null
    readonly invite: unknown
    readonly linkProblem: string
  }>
  readonly hosting: Store<{
    readonly open: boolean
    readonly phases: Readonly<Record<string, { readonly at: string }>>
  }>
}): void {
  settings.saved = (before, after) => {
    for (const change of settingChanges(before, after)) {
      usage.record("setting changed", change)
    }
  }

  let screens: ReadonlyArray<ScreenName> = []
  const look = (): void => {
    if (setup.state.open) {
      return
    }
    const { page: place, settingsOpen, settingsPane } = page.state
    const inside =
      place === "servers" && hosting.state.open
        ? "Servers › Hosting"
        : place === "configs"
          ? configsScreen(location.hash)
          : null
    const now = [
      place === "servers" && inside ? inside : pageNames[place],
      ...(place === "configs" && inside ? [inside] : []),
      ...(settingsOpen ? [paneNames[settingsPane]] : []),
    ]
    for (const screen of now) {
      if (!screens.includes(screen)) {
        usage.record("screen opened", { screen })
      }
    }
    screens = now
  }

  let step: Step | null = null
  let refused: Setup["state"]["missing"] = null
  setup.skipped = (passed) => {
    const name = stepNames[passed]
    if (name === "CD key" || name === "Make it yours" || name === "Crash reports") {
      usage.record("setup step skipped", { step: name })
    }
  }
  setup.subscribe(() => {
    const { open, steps, step: place, missing } = setup.state
    usage.hold(open)
    const now = open ? (steps[place] ?? null) : null
    if (now !== null && now !== step) {
      usage.record("setup step reached", { step: stepNames[now] })
    }
    if (open && missing !== null && missing !== refused) {
      usage.record("error shown", { kind: "game data could not be used" })
    }
    refused = missing
    step = now
    look()
  })
  let { revision } = page.state
  page.subscribe(() => {
    if (page.state.revision === "failed" && revision !== "failed" && !page.state.revisionOnOpen) {
      usage.record("error shown", { kind: "update check failed" })
    }
    revision = page.state.revision
    look()
  })
  const broken = (): number => Object.values(hosting.state.phases).filter(({ at }) => at === "failed").length
  let failed = broken()
  hosting.subscribe(() => {
    if (broken() > failed) {
      usage.record("error shown", { kind: "a hosted server could not run" })
    }
    failed = broken()
    look()
  })

  let { refreshing, linkProblem } = servers.state
  servers.subscribe(() => {
    const { state } = servers
    if (state.refreshing && !refreshing && state.page !== null && !state.invite) {
      usage.record("server list refreshed", { list: lists[state.page] })
    }
    if (!state.refreshing && refreshing && listLost(state.status)) {
      usage.record("error shown", { kind: "the server list could not be refreshed" })
    }
    if (state.linkProblem !== "" && linkProblem === "") {
      usage.record("error shown", { kind: "the server could not be joined" })
    }
    ;({ refreshing, linkProblem } = state)
  })
}

/** The game that this page starts now, and the server it asks to join, if any. */
export function recordStart(
  usage: UsageData,
  {
    extended,
    preferences,
    join,
  }: {
    readonly extended: boolean
    readonly preferences: LaunchPreferences
    readonly join: { readonly how: JoinSource; readonly extended: boolean | null } | null
  }
): void {
  if (join) {
    usage.record("server joined", {
      how: join.how,
      ...(join.extended !== null && { game: gameNames(join.extended) }),
    })
  }
  usage.record("game started", {
    game: gameNames(extended),
    renderer: graphicsName(preferences.renderer),
    display_mode: openedNames(preferences.display),
  })
}

/** How the last game of this tab ended, from the note that the game page left. */
export function recordEnd(
  usage: UsageData,
  scope: string,
  storage: Pick<Storage, "getItem" | "removeItem">
): void {
  try {
    const key = `${scope}ended`
    const end = parseJson(storage.getItem(key) ?? "null")
    storage.removeItem(key)
    if (
      !isObject(end) ||
      typeof end.at !== "number" ||
      (end.how !== "closed normally" && end.how !== "crashed")
    ) {
      return
    }
    usage.gameEnded(end.how, end.at)
    if (end.how === "crashed") {
      usage.record("error shown", { kind: "the game closed unexpectedly" })
    }
  } catch {
    /* Only the count is lost. */
  }
}
