import { isElement } from "@/lib/targets.ts"
import { copyText } from "@/lib/copy"
import { Checkbox } from "@base-ui/react/checkbox"
import { ContextMenu } from "@base-ui/react/context-menu"
import { cn } from "cn"
import {
  ArrowDownIcon,
  ArrowUpIcon,
  CheckCircle2Icon,
  CheckIcon,
  CircleEllipsisIcon,
  CopyIcon,
  DownloadIcon,
  FilterIcon,
  LinkIcon,
  LockIcon,
  PlayIcon,
  PlusIcon,
  RefreshCwIcon,
  SearchIcon,
  ShieldIcon,
  SquareIcon,
  StarIcon,
  TriangleAlertIcon,
  UsersIcon,
  XIcon,
} from "lucide-react"
import { useId, useLayoutEffect, useRef, useState } from "react"

import { ConfirmDialog } from "@/components/confirm"
import { Banner, Empty, GameName, Group, Row, Scene, Status } from "@/components/parts"
import { ReadyDoor } from "@/components/ready-door"
import { SecretInput } from "@/components/secret-input"
import { Sheet, SheetButton } from "@/components/sheet"
import { ServerScopes } from "@/components/server-scopes"
import { Badge } from "@/components/ui/badge"
import { Button, buttonVariants } from "@/components/ui/button"
import {
  DropdownMenu,
  DropdownMenuCheckboxItem,
  DropdownMenuContent,
  DropdownMenuItem,
  DropdownMenuLabel,
  DropdownMenuRadioGroup,
  DropdownMenuRadioItem,
  DropdownMenuSeparator,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import {
  Dialog,
  DialogClose,
  DialogContent,
  DialogDescription,
  DialogFooter,
  DialogTitle,
} from "@/components/ui/dialog"
import { Input } from "@/components/ui/input"
import { Progress } from "@/components/ui/progress"
import { Switch } from "@/components/ui/switch"
import {
  capsuleInput,
  checkLook,
  dialogFooter,
  dialogPanel,
  dialogText,
  dialogTitle,
  sheetButton,
  sheetHead,
  sheetPanel,
  sheetProminent,
  sheetSymbol,
  sheetTop,
  switchLook,
} from "@/components/controls"
import { defaultPort, joinLink, passwordLength, passwordProblem } from "@/core/server-address"
import type { JoinChoices } from "@/lib/join-choice"
import {
  colourRuns,
  dayOf,
  isFull,
  mapName,
  modeName,
  plainName,
  scene,
  serverLabel,
  shortMode,
  version,
} from "@/lib/names"
import { idleStatus } from "@/lib/server-state"
import type { ServerRow as Server, ServerState } from "@/lib/server-state"
import { listLost, serverProblem } from "@/lib/servers"
import type { ServerBrowser } from "@/lib/servers"
import type { LauncherSettings } from "@/lib/settings"
import { useStore } from "@/lib/use-store"

export const glassButton =
  "glass flex h-11 shrink-0 cursor-pointer items-center gap-2 rounded-capsule px-4 text-control font-semibold whitespace-nowrap text-foreground outline-none hover:bg-button-hover focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-2 focus-visible:outline-ring/75 [&_svg]:size-3.75"

/* The server list in a tab: the lists, search, filters and the toolbar, the rows, and the selected server's details.
   Lists, pings and joins go through the CoD2 Unbound relay, so the ping shown includes it. */
export function Servers({
  browser,
  settings,
  paired,
  choices,
  hasLoadouts,
}: {
  browser: ServerBrowser
  settings: LauncherSettings
  paired: boolean
  choices: JoinChoices
  hasLoadouts: boolean
}) {
  const state = useStore(browser)
  const listRef = useRef<HTMLDivElement>(null)
  const scopeRef = useRef<HTMLAnchorElement>(null)
  const removedFavorite = useRef<string | null>(null)
  // The row whose menu a right click opened.
  const [menuFor, setMenuFor] = useState<string | null>(null)

  function toggleFavorite(address: string) {
    if (state.page === "favorites" && browser.favorites.has(address)) {
      removedFavorite.current = address
    }
    void browser.toggleFavorite(address)
  }

  // Removing a favorite can unmount the focused star or give it a new target.
  useLayoutEffect(() => {
    const removed = removedFavorite.current
    removedFavorite.current = null
    if (!removed || browser.favorites.has(removed)) {
      return
    }
    const selected = listRef.current?.querySelector<HTMLButtonElement>('[data-server-row][tabindex="0"]')
    const target = selected ?? scopeRef.current
    target?.focus()
  }, [browser, state])

  // Keep the list reachable if refresh temporarily hides the selected address.
  const tabAddress = state.rows.some((row) => row.address === state.selected)
    ? state.selected
    : state.rows[0]?.address

  function move(event: React.KeyboardEvent<HTMLButtonElement>, index: number) {
    if (event.altKey || event.ctrlKey || event.metaKey || event.shiftKey) {
      return
    }
    const last = state.rows.length - 1
    let next: number
    switch (event.key) {
      case "ArrowUp":
        next = Math.max(0, index - 1)
        break
      case "ArrowDown":
        next = Math.min(last, index + 1)
        break
      case "Home":
        next = 0
        break
      case "End":
        next = last
        break
      default:
        return
    }
    event.preventDefault()
    const row = state.rows[next]
    const button = listRef.current?.querySelectorAll<HTMLButtonElement>("[data-server-row]")[next]
    if (!row || !button) {
      return
    }
    browser.choose(row.address)
    button.focus({ preventScroll: true })
    button.scrollIntoView({ block: "nearest" })
  }

  const invite = state.invite
  // A join link checks only its own server: waiting for it, or it did not answer.
  const linkAsks = !invite
    ? null
    : state.punkbuster?.fromLink
      ? "Needs PunkBuster"
      : state.keyJoin?.fromLink
        ? "Needs your CD key"
        : state.password?.fromLink
          ? "Needs a password"
          : null
  const linkWait = !!invite && (state.refreshing || !!linkAsks)
  const linkFailed = !!invite && !linkWait && !browser.linkAnswered()
  const linkProblem = invite && serverProblem(state.linkProblem, invite.address)
  const link = linkWait || linkFailed
  // An empty Favorites or Recent says how to fill it, whether or not the list was ever refreshed.
  const unsaved =
    !link &&
    ((state.page === "favorites" && !browser.favorites.size) ||
      (state.page === "recent" && !browser.recent.length))
  const never =
    !link &&
    !unsaved &&
    state.showFirst &&
    !state.refreshing &&
    !state.rows.length &&
    state.status !== "No relay configured. You can still launch the game from Home."
  const tab = state.page
  const filtered = !!(
    state.mode ||
    state.version ||
    state.ping ||
    state.open ||
    state.active ||
    state.public ||
    state.noPunkbuster
  )
  // The board's line is "7 servers · 2 min ago". Other states keep the list's own words.
  const count = state.count === "1" ? "1 server" : `${state.count || 0} servers`
  // The relay didn't bring the list, and an older one is on the page.
  const lost =
    !link &&
    !unsaved &&
    !state.refreshing &&
    state.updated !== null &&
    browser.list.servers.size > 0 &&
    listLost(state.status)
  const statusLine = linkAsks
    ? linkAsks
    : linkWait
      ? "Checking 1 server…"
      : linkFailed
        ? "No reply"
        : unsaved
          ? tab === "favorites"
            ? "No favorites"
            : "No recent servers"
          : state.progress
            ? `${state.progress.answered} of ${state.progress.total} answered`
            : state.refreshing
              ? "Refreshing…"
              : lost && state.updated
                ? `${count} · from ${clock(state.updated)}`
                : (state.status.startsWith("Updated at ") || state.status === idleStatus) && state.updated
                  ? `${count} · ${ago(state.updated)}`
                  : state.status === idleStatus
                    ? state.count
                      ? count
                      : "Not refreshed yet"
                    : state.status
  // The button goes with the list it empties: the focus moves to the page's own tab.
  const clearRecent = () => {
    browser.clearRecent()
    if (!browser.recent.length) {
      scopeRef.current?.focus()
    }
  }
  return (
    <div className="relative flex h-full flex-col">
      <div className="z-5 flex h-14.5 shrink-0 items-start gap-3 ps-8 pe-6 max-lg:gap-2 max-lg:px-4">
        <ServerScopes current={tab} currentRef={scopeRef} />
        <label className="flex h-11 max-w-70 min-w-40 basis-70 items-center gap-2 rounded-capsule glass px-3.5 text-tertiary focus-within:outline-3 focus-within:outline-offset-2 focus-within:outline-ring/75 focus-within:outline-solid max-lg:min-w-32 max-md:min-w-22">
          <SearchIcon aria-hidden className="size-3.75" />
          <input
            type="search"
            value={state.search}
            onChange={(event) => browser.setFilter("search", event.target.value)}
            placeholder="Search servers, maps or mods"
            aria-label="Search servers, maps or mods"
            className="min-w-0 flex-1 bg-transparent text-control text-ellipsis text-foreground outline-none placeholder:text-tertiary"
          />
        </label>
        <DropdownMenu>
          <DropdownMenuTrigger
            className={cn(glassButton, "max-lg:px-3.5", filtered && "text-brand")}
            aria-label={filtered ? `Filters, ${filterCount(state)} on` : "Filters"}
          >
            <FilterIcon aria-hidden />
            <span className="max-lg:sr-only">Filters</span>
            {filtered && <Badge variant="accent">{filterCount(state)}</Badge>}
          </DropdownMenuTrigger>
          <DropdownMenuContent className="min-w-65">
            {paired && (
              <>
                <DropdownMenuRadioGroup
                  value={state.version}
                  onValueChange={(value: unknown) => {
                    if (typeof value === "string") {
                      browser.setFilter("version", value)
                    }
                  }}
                >
                  <DropdownMenuLabel>Game version</DropdownMenuLabel>
                  <DropdownMenuRadioItem value="">Any</DropdownMenuRadioItem>
                  <DropdownMenuRadioItem value="cod2x">CoD2x</DropdownMenuRadioItem>
                  <DropdownMenuRadioItem value="stock">Original 1.3</DropdownMenuRadioItem>
                </DropdownMenuRadioGroup>
                <DropdownMenuSeparator />
              </>
            )}
            <DropdownMenuRadioGroup
              value={state.ping}
              onValueChange={(value: unknown) => {
                if (typeof value === "string") {
                  browser.setFilter("ping", value)
                }
              }}
            >
              <DropdownMenuLabel>Ping</DropdownMenuLabel>
              {[
                ["", "Any ping"],
                ["50", "Under 50 ms"],
                ["100", "Under 100 ms"],
                ["150", "Under 150 ms"],
                ["250", "Under 250 ms"],
              ].map(([value, label]) => (
                <DropdownMenuRadioItem key={value} value={value}>
                  {label}
                </DropdownMenuRadioItem>
              ))}
            </DropdownMenuRadioGroup>
            <DropdownMenuSeparator />
            <DropdownMenuRadioGroup
              value={state.mode}
              onValueChange={(value: unknown) => {
                if (typeof value === "string") {
                  browser.setFilter("mode", value)
                }
              }}
            >
              <DropdownMenuLabel>Game mode</DropdownMenuLabel>
              <DropdownMenuRadioItem value="">Any mode</DropdownMenuRadioItem>
              {state.modes
                .toSorted((a, b) => modeName(a).localeCompare(modeName(b)))
                .map((mode) => (
                  <DropdownMenuRadioItem key={mode} value={mode}>
                    {modeName(mode)}
                  </DropdownMenuRadioItem>
                ))}
            </DropdownMenuRadioGroup>
            <DropdownMenuSeparator />
            <DropdownMenuCheckboxItem
              checked={state.active}
              onCheckedChange={(value) => browser.setFilter("active", value)}
            >
              Hide empty servers
            </DropdownMenuCheckboxItem>
            <DropdownMenuCheckboxItem
              checked={state.open}
              onCheckedChange={(value) => browser.setFilter("open", value)}
            >
              Hide full servers
            </DropdownMenuCheckboxItem>
            <DropdownMenuCheckboxItem
              checked={state.public}
              onCheckedChange={(value) => browser.setFilter("public", value)}
            >
              Hide servers that need a password
            </DropdownMenuCheckboxItem>
            <DropdownMenuCheckboxItem
              checked={state.noPunkbuster}
              onCheckedChange={(value) => browser.setFilter("noPunkbuster", value)}
            >
              Hide servers that need PunkBuster
            </DropdownMenuCheckboxItem>
            <DropdownMenuSeparator />
            <DropdownMenuItem disabled={!filtered} onClick={() => browser.clearFilters()}>
              Reset
            </DropdownMenuItem>
          </DropdownMenuContent>
        </DropdownMenu>
        <div className="flex-1" />
        <div className="flex h-11 items-center gap-1.5 rounded-capsule glass ps-4 pe-1">
          <span
            role="status"
            title={statusLine}
            className="max-w-56 truncate text-xs text-muted-foreground tabular-nums max-xl:max-w-36 max-lg:max-w-28"
          >
            {statusLine}
          </span>
          {state.refreshing ? (
            <Button
              key="stop"
              variant="icon"
              size="icon"
              aria-label="Stop refreshing"
              onClick={() => browser.halt()}
            >
              <SquareIcon aria-hidden className="size-2.75" fill="currentColor" />
            </Button>
          ) : (
            <Button
              key="refresh"
              variant="icon"
              size="icon"
              aria-label="Refresh the list"
              onClick={() => void browser.refresh()}
            >
              <RefreshCwIcon aria-hidden className="size-4.25" />
            </Button>
          )}
        </div>
        <button
          type="button"
          className={cn(glassButton, "ps-3 max-md:px-3")}
          aria-label="Connect to Address…"
          aria-haspopup="dialog"
          onClick={() => browser.openConnect()}
        >
          <PlusIcon aria-hidden />
          <span className="max-md:sr-only">
            Connect<span className="max-lg:sr-only"> to Address</span>…
          </span>
        </button>
      </div>

      <div className="flex min-h-0 flex-1 gap-6.5 ps-8.5 pe-6 max-lg:gap-4 max-lg:px-4">
        <main className="flex min-h-0 min-w-0 flex-1 flex-col">
          <div className="flex items-end gap-4 ps-4 pe-0 pbs-3 pbe-4.5 max-lg:flex-wrap">
            <div className="flex min-w-0 flex-1 flex-col gap-1.5 max-lg:basis-70">
              <h1 className="m-0 t-page">Servers</h1>
              <p className="m-0 t-sub">
                Original 1.3 and CoD2x servers from the public master lists, reached through the CoD2 Unbound
                relay. Nothing is contacted until you refresh.
              </p>
            </div>
            {tab === "recent" && browser.recent.length > 0 && (
              <Button className="shrink-0" onClick={clearRecent}>
                Clear Recent Servers
              </Button>
            )}
          </div>
          {state.progress && (
            <div className="ms-2.5 mbe-3 flex items-center gap-2.5 rounded-banner border bg-well px-3.5 py-3 text-control">
              <div className="flex min-w-0 flex-1 flex-col gap-1.5">
                <span>
                  Asking {state.progress.total} {state.progress.total === 1 ? "server" : "servers"}.{" "}
                  {state.progress.answered} {state.progress.answered === 1 ? "has" : "have"} answered.
                </span>
                <Progress
                  value={state.progress.answered}
                  max={state.progress.total}
                  aria-label="Servers that answered"
                />
              </div>
              <Button onClick={() => browser.halt()}>Stop</Button>
            </div>
          )}
          {lost && state.updated && (
            <Banner
              tone="bad"
              role="alert"
              icon={<TriangleAlertIcon aria-hidden />}
              className="ms-2.5 mbe-3 items-center"
            >
              <div className="flex items-center gap-2.5">
                <span className="min-w-0 flex-1">
                  The relay didn’t answer. You’re seeing the list from {clock(state.updated)}.
                </span>
                <Button onClick={() => void browser.refresh()}>Try Again</Button>
              </div>
            </Banner>
          )}
          {linkWait && invite ? (
            <Empty title="Joining from a link" className="pbs-23">
              <LinkIcon aria-hidden className="order-first size-10 text-brand" strokeWidth={1.3} />
              <p className="m-0 max-w-105 text-control text-muted-foreground">
                Waiting for <span className="font-mono text-address">{invite.address}</span> to answer through
                the relay. The game opens and joins it as soon as it does.
              </p>
              <Progress value={null} aria-label="Waiting for the server" className="w-55" />
              {invite.name && (
                <p className="m-0 max-w-105 pbs-1 t-help">
                  The link names you “{invite.name.replaceAll(/\^\d/g, "")}” for this game. Your saved name
                  doesn’t change.
                </p>
              )}
              <Button size="md" className="mbs-1" onClick={() => browser.cancelLink()}>
                Cancel
              </Button>
            </Empty>
          ) : linkFailed && invite ? (
            <Empty title="Couldn’t join" className="pbs-27.5">
              <TriangleAlertIcon
                aria-hidden
                className="order-first size-10 text-tertiary"
                strokeWidth={1.3}
              />
              <p className="m-0 max-w-105 text-control text-muted-foreground">
                {linkProblem && state.linkProblem !== "silent" ? (
                  <>
                    {linkProblem.text} {linkProblem.help}
                  </>
                ) : (
                  <>
                    <span className="font-mono text-address">{invite.address}</span> didn’t answer through the
                    relay. The server may be offline, or the link may be out of date.
                  </>
                )}
              </p>
              <div className="mbs-1.5 flex justify-center gap-2.5">
                <Button size="md" onClick={() => void browser.showAll()}>
                  Show All Servers
                </Button>
                <Button variant="prominent" size="md" onClick={() => void browser.retry()}>
                  Retry Join
                </Button>
              </div>
            </Empty>
          ) : never ? (
            <Empty title="No contact yet" className="pbs-27.5">
              <p className="m-0 max-w-105 text-control text-muted-foreground">
                Ask the public master servers who’s online. CoD2 Unbound contacts them only when you refresh,
                through its relay.
              </p>
              <Button variant="prominent" size="md" className="mbs-1.5" onClick={() => void browser.retry()}>
                Refresh Server List
              </Button>
            </Empty>
          ) : unsaved ? (
            <Empty
              title={tab === "favorites" ? "No favorites yet" : "No recent servers"}
              className="pbs-27.5"
            >
              <p className="t-sub">
                {tab === "favorites"
                  ? "Star a server to keep it here and on Home."
                  : "Servers you join are listed here."}
              </p>
              <a href="#servers" className={cn(buttonVariants({ size: "md" }), "mbs-1.5")}>
                Show All Servers
              </a>
            </Empty>
          ) : (
            <>
              <div className="flex items-center gap-4 ps-2.5 pe-5 pbe-2 text-caption font-semibold text-tertiary max-lg:gap-2 max-lg:pe-3">
                <span className="w-20 max-lg:hidden">Map</span>
                {tab === "recent" ? (
                  <>
                    <span className="flex-1">Server</span>
                    <span className="w-20 text-end max-lg:w-16">Players</span>
                    <span className="w-21 text-end max-lg:w-18">Ping</span>
                  </>
                ) : (
                  <>
                    <SortHeading browser={browser} sortKey="name" label="Server" className="flex-1" />
                    <SortHeading
                      browser={browser}
                      sortKey="players"
                      label="Players"
                      className="w-20 justify-end max-lg:w-16"
                    />
                    <SortHeading
                      browser={browser}
                      sortKey="ping"
                      label="Ping"
                      className="w-21 justify-end max-lg:w-18"
                    />
                  </>
                )}
                <span className="w-5.5" />
              </div>
              <span id="server-navigation" className="sr-only">
                Use Up and Down to select a server, Home and End to jump to the first and last, and Tab for
                actions.
              </span>
              <ContextMenu.Root>
                <ContextMenu.Trigger
                  ref={listRef}
                  onContextMenu={(event) => {
                    const row = isElement(event.target)
                      ? event.target.closest<HTMLElement>("[data-server]")
                      : null
                    const address = row?.dataset["server"]
                    // Beside the rows the page's own menu opens.
                    if (!address) {
                      return event.preventBaseUIHandler()
                    }
                    setMenuFor(address)
                    browser.choose(address)
                  }}
                  role="list"
                  aria-describedby="server-navigation"
                  aria-label="Servers"
                  className="-mx-1 flex min-h-0 flex-1 scroll-pbs-2 scroll-pbe-12 flex-col gap-1 overflow-y-auto server-fade px-1 pbe-10"
                >
                  {state.rows.map((server, index) => (
                    <ServerRow
                      key={server.address}
                      server={server}
                      selected={server.address === state.selected}
                      tabIndex={server.address === tabAddress ? 0 : -1}
                      onKeyDown={(event) => move(event, index)}
                      favorite={browser.favorites.has(server.address)}
                      onSelect={() => browser.choose(server.address)}
                      onJoin={() => browser.start(server.address)}
                      onFavorite={() => toggleFavorite(server.address)}
                    />
                  ))}
                  {state.empty && (
                    <Empty title={state.emptyTitle}>
                      {state.showFirst && (
                        <Button variant="prominent" size="md" onClick={() => void browser.retry()}>
                          {state.firstLabel}
                        </Button>
                      )}
                    </Empty>
                  )}
                  {state.more && (
                    <div className="flex flex-col items-center gap-1.5 pbs-2.5 pbe-11">
                      <Button size="md" onClick={() => browser.showMore()}>
                        Show More Servers
                      </Button>
                      <span className="t-help">{state.hidden} more haven’t answered yet.</span>
                    </div>
                  )}
                </ContextMenu.Trigger>
                {menuFor && <ServerMenu browser={browser} address={menuFor} onFavorite={toggleFavorite} />}
              </ContextMenu.Root>
            </>
          )}
        </main>

        <Details
          browser={browser}
          toggleFavorite={toggleFavorite}
          choices={choices}
          checks={hasLoadouts && !settings.pending()}
          never={never}
          link={
            link && invite
              ? {
                  address: invite.address,
                  note: linkAsks
                    ? state.password
                      ? "Waiting for the password…"
                      : "Waiting for your answer…"
                    : linkWait
                      ? "Waiting for a reply…"
                      : "No reply.",
                }
              : null
          }
        />
      </div>
      <ConnectDialog browser={browser} />
      <PunkBusterSheet browser={browser} />
      <PasswordDialog browser={browser} />
      <ConfirmDialog
        ask={
          state.switchJoin
            ? {
                title: "Join with CoD2x?",
                body: "This server requires CoD2x. Your preferred version will stay Original 1.3.",
                action: "Join",
              }
            : null
        }
        close={(accepted) => browser.answerSwitch(accepted)}
      />
      {state.badLink && (
        <div
          role="alert"
          className="absolute inset-s-1/2 inset-be-6 z-8 flex max-w-180 -translate-x-1/2 items-center gap-3 rounded-capsule glass py-2.5 ps-4.5 pe-3 text-control"
        >
          <TriangleAlertIcon aria-hidden className="size-4 shrink-0 text-negative" />
          <span>
            This link doesn’t name a server CoD2 Unbound can join. Ask for a new link, or find the server in
            the list.
          </span>
          <Button variant="icon" size="icon-sm" aria-label="Dismiss" onClick={() => browser.dismissBadLink()}>
            <XIcon aria-hidden className="size-3" />
          </Button>
        </div>
      )}
    </div>
  )
}

function ServerRow({
  server,
  selected,
  tabIndex,
  onKeyDown,
  favorite,
  onSelect,
  onJoin,
  onFavorite,
}: {
  server: Server
  selected: boolean
  tabIndex: number
  onKeyDown: React.KeyboardEventHandler<HTMLButtonElement>
  favorite: boolean
  onSelect: () => void
  onJoin: () => void
  onFavorite: () => void
}) {
  const name = server.unresolved ? server.address : server.name
  const ping = server.unresolved ? null : server.ping
  const full = !server.unresolved && isFull(server)
  const bars = ping === null ? 0 : ping < 60 ? 4 : ping < 90 ? 3 : ping < 150 ? 2 : 1
  return (
    <div
      role="listitem"
      data-server={server.address}
      className={cn(
        "flex items-center gap-4 rounded-panel border border-transparent py-2.5 ps-2.5 pe-5 hover:bg-hover hover:row-tones max-lg:gap-2 max-lg:pe-3",
        selected && "border-selection-stroke bg-selection row-tones hover:bg-selection"
      )}
    >
      <button
        type="button"
        data-server-row=""
        tabIndex={tabIndex}
        onKeyDown={onKeyDown}
        aria-pressed={selected}
        onClick={onSelect}
        onDoubleClick={server.unresolved ? undefined : onJoin}
        className="flex min-w-0 flex-1 cursor-pointer items-center gap-4 rounded-well text-start outline-none focus-visible:outline-3 focus-visible:outline-offset-4 focus-visible:outline-ring/75 focus-visible:outline-solid max-lg:gap-2"
        aria-label={serverLabel(server)}
      >
        <span
          className={cn(
            "relative h-15 w-20 shrink-0 overflow-hidden rounded-control max-lg:hidden",
            server.unresolved && "invisible"
          )}
        >
          <Scene kind={scene(server.unresolved ? "" : server.map)} />
        </span>
        <span className="flex min-w-0 flex-1 flex-col gap-1.5">
          <span className="flex items-center gap-2">
            <span className="truncate text-intro font-semibold">
              {server.unresolved ? (
                server.lastName || (
                  <span className="font-mono text-sm font-normal text-address">{server.address}</span>
                )
              ) : (
                <GameName runs={colourRuns(server.displayName || name)} />
              )}
            </span>
            {!server.unresolved && server.locked && (
              <LockIcon aria-label="Needs a password" className="size-3.25 shrink-0 text-muted-foreground" />
            )}
          </span>
          <span className="flex flex-wrap items-center gap-x-2 gap-y-1 text-xs text-muted-foreground">
            {server.unresolved ? (
              <>
                {server.lastName && <span className="font-mono text-address">{server.address}</span>}
                <span className="text-tertiary">{server.reason || "Waiting for a reply…"}</span>
              </>
            ) : (
              <>
                <span className="truncate">
                  {mapName(server.map)} · {shortMode(server.mode)}
                </span>
                {server.extended === null && (!server.pending || server.kept) ? (
                  <Badge>Version unknown</Badge>
                ) : (
                  <Badge variant={server.extended ? "accent" : "default"}>{version(server)}</Badge>
                )}
                {server.mod && (
                  <Badge className="max-w-full">
                    <span className="truncate">{server.mod}</span>
                  </Badge>
                )}
                {server.punkbuster && <Badge>PunkBuster</Badge>}
              </>
            )}
          </span>
        </span>
        <span className="w-20 shrink-0 text-end text-subhead font-panel text-heading tabular-nums max-lg:w-16">
          {server.unresolved ? (
            <span className="text-tertiary">–</span>
          ) : (
            <>
              <span className={cn(full && "text-negative")}>{server.players ?? "–"}</span>
              <span className="text-control font-normal text-tertiary"> / {server.capacity || "–"}</span>
            </>
          )}
        </span>
        <span className="flex w-21 shrink-0 items-center justify-end gap-1.5 text-xs text-muted-foreground tabular-nums max-lg:w-18">
          {ping === null ? (
            <span className="text-tertiary">–</span>
          ) : (
            <>
              <PingBars bars={bars} />
              {ping} ms
            </>
          )}
        </span>
      </button>
      {server.unresolved && !favorite ? (
        <span className="w-5.5 shrink-0" />
      ) : (
        <Button
          variant="icon"
          className={cn("size-5.5 rounded-full p-0", favorite ? "text-brand" : "text-tertiary")}
          tabIndex={tabIndex}
          onKeyDown={onKeyDown}
          aria-pressed={favorite}
          aria-description={name.replaceAll(/\^\d/g, "") || server.address}
          aria-label={favorite ? "Remove from Favorites" : "Add to Favorites"}
          onClick={onFavorite}
        >
          <StarIcon aria-hidden className="size-3.75" fill={favorite ? "currentColor" : "none"} />
        </Button>
      )}
    </div>
  )
}

function PingBars({ bars }: { bars: number }) {
  const colour = bars >= 3 ? "bg-positive" : "bg-caution"
  return (
    <span aria-hidden className="inline-flex h-3 items-end gap-0.5">
      {["h-1", "h-1.75", "h-2.5", "h-3"].map((height, index) => (
        <i
          key={height}
          className={cn("block w-0.75 rounded-line", height, index < bars ? colour : "bg-track")}
        />
      ))}
    </span>
  )
}

function Details({
  browser,
  toggleFavorite,
  choices,
  checks,
  never,
  link,
}: {
  browser: ServerBrowser
  toggleFavorite: (address: string) => void
  choices: JoinChoices
  /** Whether there is a loadout to hold against the server's rules. */
  checks: boolean
  never: boolean
  link: { address: string; note: string } | null
}) {
  const state = useStore(browser)
  const { choice } = useStore(choices)
  const details = state.details
  const [copied, setCopied] = useState("")
  return (
    <aside
      aria-label="Server details"
      className="mbs-2 mbe-6 flex w-88 shrink-0 flex-col gap-3 rounded-window border bg-link-panel p-3.5 max-lg:gap-2 short-window:mbs-0 short-window:mbe-2 short-window:gap-1.5 short-window:p-2.5"
    >
      {link ? (
        <div className="my-auto flex flex-col items-center gap-2 px-5 text-center">
          <RadioOff />
          <span className="font-mono text-sm text-address">{link.address}</span>
          <p className="m-0 text-control text-muted-foreground">{link.note}</p>
        </div>
      ) : !details || never ? (
        <div className="my-auto flex flex-col items-center gap-2.5 px-5 text-center">
          <RadioOff />
          <p className="m-0 max-w-65 text-control text-muted-foreground">
            Select a server to see its map, rules and who’s playing.
          </p>
        </div>
      ) : (
        <>
          {/* What doesn’t fit scrolls, so that Join stays in the panel. */}
          <div className="-m-1 flex min-h-0 flex-1 flex-col gap-3 overflow-y-auto p-1 max-lg:gap-2 short-window:gap-1.5">
            <div className="relative h-37.5 min-h-0 overflow-hidden rounded-well short-window:hidden">
              {!details.unresolved && !details.unavailable && <Scene kind={scene(details.mapKey || "")} />}
              <div className="absolute inset-0 bg-linear-to-b from-transparent from-55% to-black/50" />
            </div>
            <div className="flex flex-col gap-1.5 px-1.5 short-window:gap-0.5">
              {details.map && (
                <span className="eyebrow text-xs tracking-notice short-window:truncate" title={details.map}>
                  {details.map}
                </span>
              )}
              <span
                className="line-clamp-2 text-section leading-panel font-bold wrap-anywhere text-heading"
                title={colourRuns(details.hostname)
                  .map((run) => run.text)
                  .join("")}
              >
                <GameName runs={colourRuns(details.hostname)} />
              </span>
              <span className="flex items-center gap-1">
                <span className="font-mono text-control text-address">{details.address}</span>
                <Button
                  variant="icon"
                  className="size-6 rounded-full p-0"
                  aria-label={copied === details.address ? "Address copied" : "Copy address"}
                  onClick={() => {
                    void copyText(details.address).then((ok) => {
                      setCopied(ok ? details.address : "")
                      if (!ok) {
                        browser.notify("This browser didn’t let the page copy.")
                      }
                    })
                  }}
                >
                  <CopyIcon aria-hidden className="size-3.25" />
                </Button>
              </span>
            </div>
            {details.facts.length > 0 && (
              <dl className="m-0 grid grid-cols-2 gap-2 px-1.5 short-window:gap-y-1">
                {details.facts.map(([key, value]) => (
                  <div key={key} className="flex flex-col gap-0.75">
                    <dt className="text-caption text-tertiary">{key}</dt>
                    <dd className="m-0 truncate text-control font-semibold">{value}</dd>
                  </div>
                ))}
              </dl>
            )}
            {details.files && (
              <p
                role="note"
                className="m-0 flex items-start gap-2 px-1.5 text-xs leading-help text-muted-foreground short-window:hidden"
              >
                <DownloadIcon aria-hidden className="mbs-0.25 size-3.5 shrink-0 text-tertiary" />
                {details.files}
              </p>
            )}
            {state.asking === details.address ? (
              <Status tone="none" icon={<RefreshCwIcon aria-hidden />} className="px-1.5">
                Asking this server again…
              </Status>
            ) : (
              details.canJoin && (
                <>
                  {details.full && (
                    <Status tone="none" icon={<UsersIcon aria-hidden />} className="px-1.5">
                      This server is full.
                    </Status>
                  )}
                  {details.punkbuster ? (
                    <div
                      role="note"
                      className="flex items-start gap-2 rounded-panel border bg-well px-3.5 py-3"
                    >
                      <ShieldIcon aria-hidden className="mbs-0.25 size-4 shrink-0 text-muted-foreground" />
                      <div className="flex min-w-0 flex-1 flex-col gap-0.75">
                        <span className="text-control font-semibold text-heading">Needs PunkBuster</span>
                        <span className="text-xs leading-help text-muted-foreground">
                          This server lets nobody in without it, and CoD2 Unbound doesn’t include it.
                        </span>
                      </div>
                    </div>
                  ) : (
                    checks &&
                    details.claims && (
                      <ReadyDoor
                        target={{
                          address: details.address,
                          name: plainName(details.hostname),
                          dialect: details.extended ? "cod2x" : "stock",
                          claims: details.claims,
                        }}
                        choices={choices}
                        onAgain={() => void browser.refreshServer(details.address)}
                      />
                    )
                  )}
                </>
              )
            )}
            <div className="mx-1.5 h-0.25 bg-separator" />
            <div className="flex items-center justify-between px-1.5">
              <span className="eyebrow text-xs tracking-section text-tertiary">
                Roster · {details.rosterCount}
              </span>
              <span className="text-caption text-tertiary">Score · Ping</span>
            </div>
            <div className="flex min-h-16 flex-1 flex-col gap-0.5 overflow-y-auto px-1.5 short-window:min-h-8">
              {details.rosterNote && (
                <span className="text-control text-muted-foreground">{details.rosterNote}</span>
              )}
              {details.roster.map((player, index) => (
                <div
                  key={index}
                  className="flex h-6.5 shrink-0 items-center gap-2.5 text-control tabular-nums"
                >
                  <span className="min-w-0 flex-1 truncate">
                    <GameName runs={colourRuns(player.displayName || player.name)} />
                  </span>
                  <span className="w-8.5 text-end font-semibold">{player.score}</span>
                  <span className="w-8.5 text-end text-tertiary">{player.ping}</span>
                </div>
              ))}
            </div>
          </div>
          <div className="flex shrink-0 items-center gap-2 px-1.5 pbe-1.5">
            <Button
              variant={details.punkbuster ? "default" : "prominent"}
              size="md"
              className="flex-1"
              disabled={!details.canJoin}
              onClick={() => browser.join()}
            >
              {details.canJoin && <PlayIcon aria-hidden fill="currentColor" />}
              {(choice?.address === details.address && choice.label) || details.join}
            </Button>
            <Button
              size="md"
              className={cn("w-9 px-0", details.favorite ? "text-brand" : "text-tertiary")}
              aria-pressed={details.favorite}
              aria-label={details.favorite ? "Remove from Favorites" : "Add to Favorites"}
              onClick={() => toggleFavorite(details.address)}
            >
              <StarIcon aria-hidden className="size-4" fill={details.favorite ? "currentColor" : "none"} />
            </Button>
            <DropdownMenu>
              <DropdownMenuTrigger
                render={<Button size="md" className="w-9 px-0" aria-label="More for this server" />}
              >
                <CircleEllipsisIcon aria-hidden className="size-4" />
              </DropdownMenuTrigger>
              <ServerMenu browser={browser} address={details.address} onFavorite={toggleFavorite} />
            </DropdownMenu>
          </div>
        </>
      )}
    </aside>
  )
}

/* What can be done with one server, on a right click and from the button beside Join. */
function ServerMenu({
  browser,
  address,
  onFavorite,
}: {
  browser: ServerBrowser
  address: string
  onFavorite: (address: string) => void
}) {
  const state = useStore(browser)
  const server = browser.list.servers.get(address)
  const copy = (text: string, done: string) => {
    void copyText(text).then((ok) => browser.notify(ok ? done : "This browser didn’t let the page copy."))
  }
  return (
    <DropdownMenuContent className="min-w-59" aria-label={server?.name.replaceAll(/\^\d/g, "") || address}>
      <DropdownMenuItem
        disabled={!server || !browser.joinable(server)}
        onClick={() => browser.start(address)}
      >
        Join
      </DropdownMenuItem>
      <DropdownMenuSeparator />
      <DropdownMenuItem onClick={() => onFavorite(address)}>
        {browser.favorites.has(address) ? "Remove from Favorites" : "Add to Favorites"}
      </DropdownMenuItem>
      <DropdownMenuItem onClick={() => copy(address, "Address copied.")}>Copy Address</DropdownMenuItem>
      <DropdownMenuItem onClick={() => copy(joinLink(address) ?? address, "Join link copied.")}>
        Copy Join Link
      </DropdownMenuItem>
      <DropdownMenuSeparator />
      <DropdownMenuItem
        disabled={state.asking === address}
        onClick={() => void browser.refreshServer(address)}
      >
        Refresh This Server
      </DropdownMenuItem>
    </DropdownMenuContent>
  )
}

function RadioOff() {
  return (
    <svg
      width="30"
      height="30"
      viewBox="0 0 24 24"
      fill="none"
      stroke="currentColor"
      strokeWidth="1.3"
      aria-hidden
      className="text-tertiary"
    >
      <path d="M4.9 19.1C1 15.2 1 8.8 4.9 4.9" />
      <path d="M7.8 16.2c-2.3-2.3-2.3-6.1 0-8.5" />
      <circle cx="12" cy="12" r="2" />
      <path d="M16.2 7.8c2.3 2.3 2.3 6.1 0 8.5" />
      <path d="M19.1 4.9C23 8.8 23 15.1 19.1 19" />
    </svg>
  )
}

/* Connect to an address: the address is checked as it is typed; Join joins the server that answered. */
function ConnectDialog({ browser }: { browser: ServerBrowser }) {
  const state = useStore(browser)
  const connect = state.connect
  const line = browser.connectLine()
  const bad = line?.tone === "bad"
  const recent = connect.open ? browser.recentAddresses() : []
  return (
    <Dialog
      open={connect.open}
      onOpenChange={(open) => {
        if (!open) {
          browser.closeConnect()
        }
      }}
    >
      <DialogContent showCloseButton={false} className={cn(dialogPanel, sheetPanel, sheetTop)}>
        <form
          className="flex flex-col gap-4"
          onSubmit={(event) => {
            event.preventDefault()
            void browser.joinTarget()
          }}
        >
          <div className={sheetHead}>
            <span className={sheetSymbol}>
              <LinkIcon aria-hidden />
            </span>
            <div className="flex flex-col gap-1">
              <DialogTitle className={cn(dialogTitle, "text-subhead font-panel")}>
                Connect to an address
              </DialogTitle>
              <DialogDescription className={dialogText}>
                For a server that isn’t in the list, or one a friend sent you.
              </DialogDescription>
            </div>
          </div>
          <div className="flex flex-col gap-2">
            <Input
              className={cn(capsuleInput, "text-intro font-bold md:text-intro", bad && "border-negative")}
              autoFocus
              value={connect.target}
              onChange={(event) => browser.setTarget(event.target.value)}
              placeholder="Address, join code or link"
              aria-label="Server address or join code"
              aria-invalid={bad || undefined}
              autoComplete="off"
              spellCheck={false}
            />
            <span
              role="status"
              className={cn(
                "flex items-start gap-1.5 ps-2 text-control font-semibold empty:hidden",
                line?.tone === "ok"
                  ? "text-positive"
                  : line?.tone === "bad"
                    ? "text-negative"
                    : line?.tone === "warn"
                      ? "text-caution"
                      : "text-muted-foreground"
              )}
            >
              {line &&
                (line.tone === "ok" ? (
                  <CheckCircle2Icon aria-hidden className="mbs-0.25 size-3.75 shrink-0" />
                ) : line.tone !== "none" ? (
                  <TriangleAlertIcon aria-hidden className="mbs-0.25 size-3.75 shrink-0" />
                ) : (
                  <RefreshCwIcon aria-hidden className="mbs-0.25 size-3.75 shrink-0" />
                ))}
              {line?.text}
            </span>
            {line?.help && <span className="ps-7.25 t-help">{line.help}</span>}
          </div>
          <PasswordInput
            value={connect.password}
            onChange={(value) => browser.setPassword(value)}
            placeholder="Password, only if the server needs one"
            label="Server password"
          />
          <Group>
            <Row title="Add to Favorites">
              <Switch
                className={switchLook}
                checked={connect.favorite}
                onCheckedChange={(value) => browser.setFavorite(value)}
                aria-label="Add to Favorites"
              />
            </Row>
          </Group>
          {recent.length > 0 && (
            <div className="flex flex-col gap-1">
              <span className="px-1 pbe-0.5 text-xs font-semibold text-muted-foreground">
                Recent addresses
              </span>
              {recent.map((server) => (
                <button
                  key={server.address}
                  type="button"
                  aria-label={`Use ${server.address}${server.name && `, ${server.name}`}`}
                  className="flex h-7.5 cursor-pointer items-center gap-2 rounded-tile px-2 text-control outline-none hover:bg-hover focus-visible:outline-3 focus-visible:outline-ring/75 focus-visible:outline-solid"
                  onClick={() => browser.setTarget(server.address)}
                >
                  <span className="w-42.5 truncate text-start font-mono text-address">{server.address}</span>
                  <span className="min-w-0 flex-1 truncate text-start text-muted-foreground">
                    {server.name}
                  </span>
                  <span className="text-xs text-tertiary">{dayOf(server.when)}</span>
                </button>
              ))}
            </div>
          )}
          <DialogFooter className={dialogFooter}>
            <span className="me-auto text-xs text-tertiary">Without a port, {defaultPort} is used.</span>
            <DialogClose render={<Button size="md" className={sheetButton} />}>Cancel</DialogClose>
            <Button
              type="submit"
              variant="prominent"
              size="md"
              className={sheetProminent}
              disabled={connect.check !== "ready" || !!passwordProblem(connect.password)}
            >
              <PlayIcon aria-hidden fill="currentColor" className="size-3.25" />
              Join
            </Button>
          </DialogFooter>
        </form>
      </DialogContent>
    </Dialog>
  )
}

/* A server password. The launcher keeps it per server. */
function PasswordInput({
  value,
  onChange,
  placeholder,
  label,
  autoFocus,
}: {
  value: string
  onChange: (value: string) => void
  placeholder: string
  label: string
  autoFocus?: boolean
}) {
  const problem = passwordProblem(value)
  const id = useId()
  return (
    <div className="flex flex-col gap-2">
      <SecretInput
        className={cn(capsuleInput, problem && "border-negative")}
        autoFocus={autoFocus}
        value={value}
        onChange={(event) => onChange(event.target.value)}
        placeholder={placeholder}
        aria-label={label}
        aria-invalid={!!problem || undefined}
        aria-describedby={id}
        maxLength={passwordLength}
      />
      <span id={id} role="status" className="ps-2 text-control text-negative empty:hidden">
        {problem}
      </span>
    </div>
  )
}

/* Join on a server that needs PunkBuster, however the player came to it. Such a server refuses this game. */
function PunkBusterSheet({ browser }: { browser: ServerBrowser }) {
  const request = useStore(browser).punkbuster
  const back = () => browser.answerPunkbuster(false)
  return (
    <Sheet
      open={!!request}
      onClose={back}
      icon={<ShieldIcon aria-hidden />}
      title={`“${request?.name || request?.address}” needs PunkBuster`}
      text="This server lets nobody in without PunkBuster, an anti-cheat program. CoD2 Unbound doesn’t include it, so the server would send you away."
      footer={
        <>
          <Button
            variant="quiet"
            size="md"
            className="me-auto"
            onClick={() => browser.answerPunkbuster(true)}
          >
            Try Anyway
          </Button>
          <SheetButton variant="prominent" autoFocus onClick={back}>
            Back to Servers
          </SheetButton>
        </>
      }
    >
      <span className="ps-1.5 t-help">
        Try Anyway helps only if the server has switched PunkBuster off since it last answered.
      </span>
    </Sheet>
  )
}

/* The password of a locked server, asked before the game starts. */
function PasswordDialog({ browser }: { browser: ServerBrowser }) {
  const request = useStore(browser).password
  return (
    <Dialog
      open={!!request}
      onOpenChange={(open) => {
        if (!open) {
          browser.cancelPassword()
        }
      }}
    >
      <DialogContent showCloseButton={false} className={cn(dialogPanel, sheetPanel, sheetTop, "w-115")}>
        {request && <PasswordForm key={request.address} browser={browser} request={request} />}
      </DialogContent>
    </Dialog>
  )
}

function PasswordForm({
  browser,
  request,
}: {
  browser: ServerBrowser
  request: NonNullable<ServerState["password"]>
}) {
  const [password, setPassword] = useState(request.saved)
  const [remember, setRemember] = useState(true)
  const help = useId()
  const name = request.name || request.address
  return (
    <form
      className="flex flex-col gap-4"
      onSubmit={(event) => {
        event.preventDefault()
        void browser.answerPassword(password, remember)
      }}
    >
      <div className={sheetHead}>
        <span className={sheetSymbol}>
          <LockIcon aria-hidden />
        </span>
        <div className="flex min-w-0 flex-col gap-1">
          <DialogTitle className={cn(dialogTitle, "text-subhead font-panel wrap-anywhere")}>
            “{name}” needs a password
          </DialogTitle>
          <DialogDescription className={dialogText}>
            {request.fromLink
              ? "The person who runs the server hands it out. It is never in the link."
              : "The people who run the server hand it out."}
          </DialogDescription>
        </div>
      </div>
      <PasswordInput
        value={password}
        onChange={setPassword}
        placeholder="Password"
        label={`Password for ${name}`}
        autoFocus
      />
      <div className="flex flex-col gap-1.5">
        <label className="flex cursor-pointer items-center gap-2 ps-1.5 text-control">
          <Checkbox.Root
            className={checkLook}
            checked={remember}
            onCheckedChange={setRemember}
            aria-describedby={help}
          >
            <Checkbox.Indicator>
              <CheckIcon aria-hidden strokeWidth={3} />
            </Checkbox.Indicator>
          </Checkbox.Root>
          Remember for this server, in this browser only
        </label>
        <span id={help} className="ps-7.5 t-help">
          {request.saved
            ? "You saved this one before. Untick to forget it when you join."
            : "Kept encrypted. It is never in a link you copy."}
        </span>
      </div>
      <DialogFooter className={dialogFooter}>
        <DialogClose render={<Button size="md" className={sheetButton} />}>Cancel</DialogClose>
        <Button
          type="submit"
          variant="prominent"
          size="md"
          className={sheetProminent}
          disabled={!password || !!passwordProblem(password)}
        >
          <PlayIcon aria-hidden fill="currentColor" className="size-3.25" />
          Join
        </Button>
      </DialogFooter>
    </form>
  )
}

/* A column heading that sorts the list; the sorted one shows its direction. */
function SortHeading({
  browser,
  sortKey,
  label,
  className,
}: {
  browser: ServerBrowser
  sortKey: ServerState["sort"]["key"]
  label: string
  className?: string
}) {
  const state = useStore(browser)
  const on = state.sort.key === sortKey
  const ascending = sortKey === "players" ? on && state.sort.reverse : !(on && state.sort.reverse)
  const Arrow = ascending ? ArrowUpIcon : ArrowDownIcon
  const order = {
    name: ["A to Z", "Z to A"],
    players: ["most first", "fewest first"],
    ping: ["lowest first", "highest first"],
  }[sortKey]
  return (
    <button
      type="button"
      className={cn(
        "flex cursor-pointer items-center gap-1 outline-none hover:text-muted-foreground focus-visible:outline-3 focus-visible:outline-ring/75 focus-visible:outline-solid",
        on && "text-muted-foreground",
        className
      )}
      aria-label={
        on
          ? `Sorted by ${label.toLowerCase()}, ${order[state.sort.reverse ? 1 : 0]}. Click to reverse`
          : `Sort by ${sortKey === "name" ? "server name" : label.toLowerCase()}`
      }
      onClick={() => browser.setSort(sortKey)}
    >
      {label}
      {on && <Arrow aria-hidden className="size-2.5" strokeWidth={2.4} />}
    </button>
  )
}

function filterCount(state: ServerState) {
  return [
    state.mode,
    state.version,
    state.ping,
    state.open,
    state.active,
    state.public,
    state.noPunkbuster,
  ].filter(Boolean).length
}

function ago(time: number) {
  const minutes = Math.floor((Date.now() - time) / 60_000)
  if (minutes < 1) {
    return "just now"
  }
  if (minutes < 60) {
    return `${minutes} min ago`
  }
  return minutes < 1440 ? `${Math.floor(minutes / 60)} h ago` : day(time)
}
/* "14:02" today, otherwise "8 Nov, 14:02". */
function clock(time: number) {
  const date = new Date(time)
  const hour = date.toLocaleTimeString("en-GB", { hour: "2-digit", minute: "2-digit" })
  return date.toDateString() === new Date().toDateString() ? hour : `${day(time)}, ${hour}`
}
const day = (time: number) => new Date(time).toLocaleDateString("en-GB", { day: "numeric", month: "short" })

export { mapName }
