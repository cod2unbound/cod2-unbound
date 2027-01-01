import { features } from "./features.ts"
import { mapName, mapPlace } from "./names.ts"
import { pageLabels, pages } from "./pages.ts"
import type { PageName } from "./pages.ts"
import { pageKey } from "./shortcuts.ts"
import type { ServerReply } from "./server-state.ts"

// Jump to: one field that finds servers in the list the page already has (nothing is asked for it), loadouts, every pane
// and row of Settings by its visible name, and the launcher's actions.

export const settingsPanes = [
  { id: "general", label: "General" },
  { id: "display", label: "Display" },
  { id: "data", label: "Game Data" },
  { id: "privacy", label: "Privacy" },
  { id: "updates", label: "Updates" },
  { id: "advanced", label: "Advanced" },
  { id: "about", label: "About" },
] as const
export type PaneName = (typeof settingsPanes)[number]["id"]

/** Rows by the names they have in the panes. Keep the two in step. */
export const settingsRows: ReadonlyArray<readonly [string, PaneName]> = [
  ["Name other players see", "general"],
  ["Game version", "general"],
  ["Appearance", "general"],
  ["Refresh the server list when Servers opens", "general"],
  ["Open the game", "display"],
  ["Graphics", "display"],
  ["Game files", "data"],
  ["Kept when space runs low", "data"],
  ["Space this site uses", "data"],
  ["Remove the game files", "data"],
  ["Server downloads", "data"],
  ["Download storage limit", "data"],
  ["CoD2x menus and icons", "data"],
  ["Set up again", "data"],
  ["CD key", "privacy"],
  ["Send crash reports to CoD2 Unbound", "privacy"],
  ["Send usage data to CoD2 Unbound", "privacy"],
  ...(features.matchSummaries ? ([["Match summaries", "privacy"]] as const) : []),
  ["What CoD2 Unbound contacts", "privacy"],
  ["Tell me when a newer version is ready", "updates"],
  ["Extra launch options", "advanced"],
  ["Logs", "advanced"],
  ["Settings of this page", "advanced"],
  ["Remove everything from this browser", "advanced"],
]

export type JumpTarget =
  | { readonly kind: "server"; readonly address: string }
  | { readonly kind: "loadout"; readonly id: string }
  | { readonly kind: "pane"; readonly pane: PaneName }
  | { readonly kind: "page"; readonly page: PageName }
  | { readonly kind: "action"; readonly action: JumpAction }
export type JumpAction =
  | "connect"
  | "refresh"
  | "launch"
  | "shortcuts"
  | "news"
  | "help"
  | "report"
  | "update"
  | "clearRecent"
export type JumpSection = "Servers" | "Loadouts" | "Settings" | "Actions"

export interface JumpItem {
  readonly id: string
  readonly section: JumpSection
  readonly title: string
  readonly detail: string
  readonly key: string
  readonly target: JumpTarget
}

export interface JumpSource {
  readonly servers: ReadonlyArray<ServerReply>
  /** Shown while nothing is typed. */
  readonly recent: ReadonlyArray<{ readonly address: string; readonly name: string; readonly map: string }>
  readonly loadouts: ReadonlyArray<{ readonly id: string; readonly name: string; readonly inUse: boolean }>
  readonly refreshing: boolean
  readonly launchKeys: string
}

const plain = (name: string): string => name.replaceAll(/\^\d/g, "")
const sectionLimit = 6

const serverItem = (address: string, name: string, detail: string): JumpItem => ({
  id: `server-${address}`,
  section: "Servers",
  title: plain(name) || address,
  detail,
  key: "Join ↩",
  target: { kind: "server", address },
})

export function jumpItems(source: JumpSource, typed: string): Array<JumpItem> {
  const query = typed.trim().toLocaleLowerCase()
  const matches = (...fields: ReadonlyArray<string>): boolean =>
    query === "" || fields.some((field) => field.toLocaleLowerCase().includes(query))

  const servers =
    query === ""
      ? source.recent
          .slice(0, 3)
          .map(({ address, name, map }) => serverItem(address, name, map ? mapName(map) : ""))
      : source.servers
          .filter(
            (server) =>
              (!server.pending || server.kept) &&
              matches(
                plain(server.name),
                mapName(server.map),
                mapPlace(server.map),
                server.map,
                server.address
              )
          )
          .toSorted((left, right) => left.ping - right.ping)
          .slice(0, 5)
          .map((server) =>
            serverItem(
              server.address,
              server.name,
              [
                mapName(server.map),
                server.players !== null && server.capacity ? `${server.players}/${server.capacity}` : "",
                `${server.ping} ms`,
              ]
                .filter(Boolean)
                .join(" · ")
            )
          )
  const loadouts =
    query === ""
      ? []
      : source.loadouts
          .filter(({ name }) => matches(name, "loadout"))
          .map(({ id, name, inUse }): JumpItem => ({
            id: `loadout-${id}`,
            section: "Loadouts",
            title: name,
            detail: inUse ? "Loadout · used for your next game" : "Loadout",
            key: "",
            target: { kind: "loadout", id },
          }))
  const settings =
    query === ""
      ? []
      : [
          ...settingsPanes.flatMap<JumpItem>(({ id, label }) =>
            matches(label)
              ? [
                  {
                    id: `pane-${id}`,
                    section: "Settings",
                    title: label,
                    detail: "Settings",
                    key: "",
                    target: { kind: "pane", pane: id },
                  },
                ]
              : []
          ),
          ...settingsRows.flatMap<JumpItem>(([title, pane]) =>
            matches(title)
              ? [
                  {
                    id: `row-${title}`,
                    section: "Settings",
                    title,
                    detail: `Settings › ${settingsPanes.find(({ id }) => id === pane)?.label ?? ""}`,
                    key: "",
                    target: { kind: "pane", pane },
                  },
                ]
              : []
          ),
        ]
  return [servers, loadouts, settings, actions(source).filter(({ title }) => matches(title))].flatMap(
    (items) => items.slice(0, sectionLimit)
  )
}

const item = (title: string, key: string, target: JumpTarget): JumpItem => ({
  id: `action-${title}`,
  section: "Actions",
  title,
  detail: "",
  key,
  target,
})

function actions({ refreshing, launchKeys, recent }: JumpSource): Array<JumpItem> {
  const run = (title: string, key: string, action: JumpAction): JumpItem =>
    item(title, key, { kind: "action", action })
  return [
    run("Connect to Address…", "L", "connect"),
    ...(refreshing ? [] : [run("Refresh Server List", "R", "refresh")]),
    run("Launch", launchKeys, "launch"),
    ...pages.map((page) => item(pageLabels[page], pageKey(page), { kind: "page", page })),
    item("Settings", ",", { kind: "pane", pane: "general" }),
    run("What’s New", "", "news"),
    run("Check for a Newer Version", "", "update"),
    run("Keyboard Shortcuts", "?", "shortcuts"),
    run("CoD2 Unbound Help", "", "help"),
    run("Report a Problem…", "", "report"),
    ...(recent.length > 0 ? [run("Clear Recent Servers", "", "clearRecent")] : []),
  ]
}
