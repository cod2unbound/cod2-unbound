import { cn } from "cn"
import { ArrowUpIcon, CopyIcon, FilterIcon, LockIcon, PlayIcon, PlusIcon, RefreshCwIcon, SearchIcon, StarIcon } from "lucide-react"
import { useEffect, useRef, useState } from "react"

import { Empty, GameName, Scene } from "@/components/parts"
import { Badge } from "@/components/ui/badge"
import { Button } from "@/components/ui/button"
import {
  DropdownMenu,
  DropdownMenuCheckboxItem,
  DropdownMenuContent,
  DropdownMenuLabel,
  DropdownMenuRadioGroup,
  DropdownMenuRadioItem,
  DropdownMenuSeparator,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import { Dialog, DialogClose, DialogContent, DialogDescription, DialogFooter, DialogTitle } from "@/components/ui/dialog"
import { Input } from "@/components/ui/input"
import { capsuleInput, dialogFooter, dialogPanel, dialogText, dialogTitle } from "@/components/controls"
import { colourRuns, mapName, mapPlace, modeName, scene, shortMode, version } from "@/lib/names.js"
import type { ServerBrowser } from "@/lib/servers.js"
import { useStore } from "@/lib/use-store"

/* eslint-disable @typescript-eslint/no-explicit-any */
type Server = any

const glassButton =
  "glass flex h-11 shrink-0 cursor-pointer items-center gap-2 rounded-capsule px-4 text-[13px] font-semibold whitespace-nowrap text-foreground outline-none hover:bg-button-hover focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-2 focus-visible:outline-ring/75 [&_svg]:size-[15px]"

/* The server list in a tab: the lists, search, filters and the toolbar, the rows, and the selected server's details.
   Lists, pings and joins go through the CoD2 Unbound relay, so the ping shown includes it. */
export function Servers({ browser, paired }: { browser: ServerBrowser; paired: boolean }) {
  const state = useStore(browser) as any
  const joinRef = useRef<HTMLButtonElement>(null)
  const never = state.showFirst && !state.refreshing && !state.rows.length && !browser.activeInvite && state.status !== "No relay configured. You can still launch the game from Home."
  const tab = state.page
  const filtered = !!(state.mode || state.version || state.ping || state.open || state.active || state.public)
  const scopes = [
    { id: "servers", label: "All" },
    { id: "favorites", label: "Favorites" },
    { id: "recent", label: "Recent" },
  ]
  // The board's line is "7 servers · 2 min ago". Other states keep the list's own words.
  const statusLine = state.refreshing
    ? "Refreshing…"
    : state.status.startsWith("Updated at ") && state.updated
      ? `${state.count || 0} servers · ${ago(state.updated)}`
      : state.status === "Refresh to check listed servers through the relay."
        ? state.count ? `${state.count} servers` : "Not refreshed yet"
        : state.status
  return (
    <div className="relative flex h-full flex-col">
      <div className="z-[5] flex h-[58px] shrink-0 items-start gap-3 pr-6 pl-8">
        <nav aria-label="Which servers" className="glass flex h-11 items-center gap-0.5 rounded-capsule px-1">
          {scopes.map(scope => (
            <a
              key={scope.id}
              href={"#" + scope.id}
              aria-current={tab === scope.id ? "page" : undefined}
              className="flex h-9 items-center rounded-capsule px-[18px] text-[13px] font-semibold text-muted-foreground no-underline outline-none hover:text-heading focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-1 focus-visible:outline-ring/75 aria-[current=page]:bg-button-hover aria-[current=page]:text-heading aria-[current=page]:shadow-[inset_0_1px_0_var(--glass-highlight)]"
            >
              {scope.label}
            </a>
          ))}
        </nav>
        <label className="glass flex h-11 max-w-[280px] min-w-40 flex-[0_1_280px] items-center gap-2 rounded-capsule px-3.5 text-tertiary">
          <SearchIcon aria-hidden className="size-[15px]" />
          <input
            type="search"
            value={state.search}
            onChange={event => browser.setFilter("search", event.target.value)}
            placeholder="Search servers, maps or mods"
            aria-label="Search servers, maps or mods"
            className="min-w-0 flex-1 bg-transparent text-[13px] text-foreground outline-none placeholder:text-tertiary"
          />
        </label>
        <DropdownMenu>
          <DropdownMenuTrigger className={cn(glassButton, filtered && "text-brand")}>
            <FilterIcon aria-hidden />
            Filters
          </DropdownMenuTrigger>
          <DropdownMenuContent className="min-w-[260px]">
            {paired && (
              <>
                <DropdownMenuRadioGroup value={state.version} onValueChange={value => browser.setFilter("version", value)}>
                  <DropdownMenuLabel>Version</DropdownMenuLabel>
                  <DropdownMenuRadioItem value="">All versions</DropdownMenuRadioItem>
                  <DropdownMenuRadioItem value="cod2x">CoD2x</DropdownMenuRadioItem>
                  <DropdownMenuRadioItem value="stock">Original 1.3</DropdownMenuRadioItem>
                </DropdownMenuRadioGroup>
                <DropdownMenuSeparator />
              </>
            )}
            <DropdownMenuRadioGroup value={state.ping} onValueChange={value => browser.setFilter("ping", value)}>
              <DropdownMenuLabel>Ping</DropdownMenuLabel>
              {[["", "Any ping"], ["50", "Under 50 ms"], ["100", "Under 100 ms"], ["150", "Under 150 ms"], ["250", "Under 250 ms"]].map(([value, label]) => (
                <DropdownMenuRadioItem key={value} value={value}>{label}</DropdownMenuRadioItem>
              ))}
            </DropdownMenuRadioGroup>
            <DropdownMenuSeparator />
            <DropdownMenuRadioGroup value={state.mode} onValueChange={value => browser.setFilter("mode", value)}>
              <DropdownMenuLabel>Game type</DropdownMenuLabel>
              <DropdownMenuRadioItem value="">All game types</DropdownMenuRadioItem>
              {state.modes.map((mode: string) => (
                <DropdownMenuRadioItem key={mode} value={mode}>{modeName(mode)}</DropdownMenuRadioItem>
              ))}
            </DropdownMenuRadioGroup>
            <DropdownMenuSeparator />
            <DropdownMenuCheckboxItem checked={state.open} onCheckedChange={value => browser.setFilter("open", value)}>Has room</DropdownMenuCheckboxItem>
            <DropdownMenuCheckboxItem checked={state.active} onCheckedChange={value => browser.setFilter("active", value)}>Has players</DropdownMenuCheckboxItem>
            <DropdownMenuCheckboxItem checked={state.public} onCheckedChange={value => browser.setFilter("public", value)}>No password</DropdownMenuCheckboxItem>
          </DropdownMenuContent>
        </DropdownMenu>
        <div className="flex-1" />
        <div className="glass flex h-11 items-center gap-1.5 rounded-capsule pr-1 pl-4">
          <span role="status" className="text-xs whitespace-nowrap text-muted-foreground tabular-nums">{statusLine}</span>
          <Button variant="icon" size="icon" aria-label="Refresh the list" disabled={state.refreshing} onClick={() => browser.refresh()}>
            <RefreshCwIcon aria-hidden className="size-[17px]" />
          </Button>
        </div>
        <button type="button" className={cn(glassButton, "pl-3")} aria-haspopup="dialog" onClick={() => browser.openConnect()}>
          <PlusIcon aria-hidden />
          Connect to Address…
        </button>
      </div>

      <div className="flex min-h-0 flex-1 gap-[26px] pr-6 pl-[34px]">
        <main className="flex min-h-0 min-w-0 flex-1 flex-col">
          <div className="flex flex-col gap-1.5 pt-3 pr-0 pb-[18px] pl-4">
            <h1 className="t-page m-0">Servers</h1>
            <p className="t-sub m-0">
              Original 1.3 and CoD2x servers from the public master lists, reached through the CoD2 Unbound relay. Nothing is contacted until you refresh.
            </p>
          </div>
          {never ? (
            <Empty title="No contact yet" className="pt-[110px]">
              <p className="m-0 max-w-[420px] text-[13px] text-muted-foreground">
                Ask the public master servers who’s online. CoD2 Unbound contacts them only when you refresh, through its relay.
              </p>
              <Button variant="prominent" size="md" className="mt-1.5" onClick={() => browser.retry()}>
                Refresh Server List
              </Button>
            </Empty>
          ) : (
            <>
              <div role="presentation" className="flex items-center gap-4 pr-5 pb-2 pl-2.5 text-[11px] font-semibold text-tertiary">
                <span className="w-20">Map</span>
                <span className="flex-1">Server</span>
                <span className="w-20 text-right">Players</span>
                <span className="flex w-[84px] items-center justify-end gap-1 text-muted-foreground">
                  Ping <ArrowUpIcon aria-label="lowest first" className="size-2.5" strokeWidth={2.4} />
                </span>
                <span className="w-[22px]" />
              </div>
              <div
                role="list"
                aria-label="Servers"
                className="-mx-1 flex min-h-0 flex-1 flex-col gap-1 overflow-y-auto px-1 pb-10 [mask-image:linear-gradient(180deg,#000_calc(100%-40px),transparent)]"
              >
                {state.rows.map((server: Server) => (
                  <ServerRow
                    key={server.address}
                    server={server}
                    selected={server.address === state.selected}
                    favorite={browser.favorites.has(server.address)}
                    onSelect={() => browser.choose(server.address)}
                    onJoin={() => browser.start(server.address)}
                    onFavorite={() => browser.toggleFavorite(server.address)}
                  />
                ))}
                {state.empty && (
                  <Empty title={state.emptyTitle}>
                    {state.showFirst && (
                      <Button variant="prominent" size="md" onClick={() => browser.retry()}>
                        {state.firstLabel}
                      </Button>
                    )}
                  </Empty>
                )}
                {state.more && (
                  <Button className="self-center" onClick={() => browser.showMore()}>
                    Show More Servers
                  </Button>
                )}
              </div>
            </>
          )}
        </main>

        <Details browser={browser} never={never} joinRef={joinRef} />
      </div>
      <ConnectDialog browser={browser} joinRef={joinRef} />
    </div>
  )
}

function ServerRow({
  server,
  selected,
  favorite,
  onSelect,
  onJoin,
  onFavorite,
}: {
  server: Server
  selected: boolean
  favorite: boolean
  onSelect: () => void
  onJoin: () => void
  onFavorite: () => void
}) {
  const name = server.unresolved ? server.address : server.name
  const ping = server.unresolved ? null : server.ping
  const bars = ping === null ? 0 : ping < 60 ? 4 : ping < 90 ? 3 : ping < 150 ? 2 : 1
  return (
    <div
      role="listitem"
      className={cn(
        "flex items-center gap-4 rounded-panel border border-transparent py-2.5 pr-5 pl-2.5 hover:bg-hover",
        selected && "border-selection-stroke bg-selection hover:bg-selection"
      )}
    >
      <button
        type="button"
        aria-pressed={selected}
        onClick={onSelect}
        onDoubleClick={onJoin}
        className="flex min-w-0 flex-1 cursor-pointer items-center gap-4 text-left outline-none focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-4 focus-visible:outline-ring/75"
        aria-label={server.unresolved ? `${server.address}, waiting for reply` :
          `${name.replace(/\^\d/g, "")}, ${mapPlace(server.map)}, ${server.players ?? "unknown"} of ${server.capacity || "unknown"} players, ${server.ping} milliseconds`}
      >
        <span className={cn("relative h-[60px] w-20 shrink-0 overflow-hidden rounded-[10px]", server.unresolved && "invisible")}>
          <Scene kind={scene(server.map || "")} />
        </span>
        <span className="flex min-w-0 flex-1 flex-col gap-1.5">
          <span className="flex items-center gap-2">
            <span className="truncate text-[15px] font-semibold">
              {server.unresolved ? <span className="font-mono">{server.address}</span> : <GameName runs={colourRuns(name)} />}
            </span>
            {server.locked && <LockIcon aria-label="Needs a password" className="size-[13px] shrink-0 text-muted-foreground" />}
          </span>
          <span className="flex items-center gap-2 text-xs text-muted-foreground">
            {server.unresolved ? (
              <span>Waiting for reply…</span>
            ) : (
              <>
                <span className="truncate">{mapPlace(server.map)} · {shortMode(server.mode)}</span>
                {server.extended === null && !server.pending ? (
                  <Badge>Version unknown</Badge>
                ) : (
                  <Badge variant={server.extended ? "accent" : "default"}>{version(server)}</Badge>
                )}
                {server.mod && <Badge>{server.mod}</Badge>}
              </>
            )}
          </span>
        </span>
        <span className="w-20 shrink-0 text-right text-[17px] font-[650] text-heading tabular-nums">
          {server.unresolved ? "–" : server.players ?? "–"}
          <span className="text-[13px] font-normal text-tertiary"> / {server.unresolved ? "–" : server.capacity || "–"}</span>
        </span>
        <span className="flex w-[84px] shrink-0 items-center justify-end gap-1.5 text-xs text-muted-foreground tabular-nums">
          <PingBars bars={bars} />
          {ping === null ? "–" : `${ping} ms`}
        </span>
      </button>
      <Button
        variant="icon"
        className={cn("size-[22px] rounded-full p-0", favorite ? "text-brand" : "text-tertiary")}
        aria-pressed={favorite}
        aria-label={favorite ? "Remove from favorites" : "Add to favorites"}
        onClick={onFavorite}
      >
        <StarIcon aria-hidden className="size-[15px]" fill={favorite ? "currentColor" : "none"} />
      </Button>
    </div>
  )
}

function PingBars({ bars }: { bars: number }) {
  const colour = bars >= 3 ? "bg-positive" : "bg-caution"
  return (
    <span aria-hidden className="inline-flex h-3 items-end gap-0.5">
      {[4, 7, 10, 12].map((height, index) => (
        <i key={height} className={cn("block w-[3px] rounded-[1px]", index < bars ? colour : "bg-track")} style={{ height }} />
      ))}
    </span>
  )
}

function Details({ browser, never, joinRef }: { browser: ServerBrowser; never: boolean; joinRef: React.RefObject<HTMLButtonElement | null> }) {
  const state = useStore(browser) as any
  const details = state.details
  const [copied, setCopied] = useState(false)
  useEffect(() => setCopied(false), [details?.address])
  return (
    <aside
      aria-label="Server details"
      className="mt-2 mb-6 flex w-[352px] shrink-0 flex-col gap-3 rounded-window border p-3.5"
      style={{ background: "color-mix(in srgb, var(--panel) 88%, transparent)" }}
    >
      {!details || never ? (
        <div className="my-auto flex flex-col items-center gap-2.5 px-5 text-center">
          <RadioOff />
          <p className="m-0 max-w-[260px] text-[13px] text-muted-foreground">Select a server to see its map, rules and who’s playing.</p>
        </div>
      ) : (
        <>
          <div className="relative h-[150px] shrink-0 overflow-hidden rounded-well">
            {!details.unresolved && !details.unavailable && <Scene kind={scene(details.mapKey || "")} />}
            <div className="absolute inset-0 bg-linear-to-b from-transparent from-55% to-black/50" />
          </div>
          <div className="flex flex-col gap-1.5 px-1.5">
            {details.map && <span className="eyebrow text-xs tracking-[0.28em]">{details.map.replace(/, [^·]+·/, " ·")}</span>}
            <span className="text-[19px] leading-[1.2] font-bold text-heading">
              <GameName runs={colourRuns(details.hostname)} />
            </span>
            <span className="flex items-center gap-1">
              <span className="font-mono text-[13px] text-address">{details.address}</span>
              <Button
                variant="icon"
                className="size-6 rounded-full p-0"
                aria-label={copied ? "Address copied" : "Copy address"}
                onClick={() => navigator.clipboard?.writeText(details.address).then(() => setCopied(true), () => {})}
              >
                <CopyIcon aria-hidden className="size-[13px]" />
              </Button>
            </span>
          </div>
          {details.facts.length > 0 && (
            <dl className="m-0 grid grid-cols-2 gap-2 px-1.5">
              {details.facts.map(([key, value]: [string, string]) => (
                <div key={key} className="flex flex-col gap-[3px]">
                  <dt className="text-[11px] text-tertiary">{key}</dt>
                  <dd className="m-0 truncate text-[13px] font-semibold">{value}</dd>
                </div>
              ))}
            </dl>
          )}
          <div className="mx-1.5 h-px bg-separator" />
          <div className="flex items-center justify-between px-1.5">
            <span className="eyebrow text-xs tracking-[0.24em] text-tertiary">Roster · {details.rosterCount}</span>
            <span className="text-[11px] text-tertiary">Score · Ping</span>
          </div>
          <div className="flex min-h-0 flex-1 flex-col gap-0.5 overflow-y-auto px-1.5 [mask-image:linear-gradient(180deg,#000_calc(100%-28px),transparent)]">
            {details.rosterNote && <span className="text-[13px] text-muted-foreground">{details.rosterNote}</span>}
            {details.roster.map((player: { name: string; score: number; ping: number }, index: number) => (
              <div key={index} className="flex h-[26px] shrink-0 items-center gap-2.5 text-[13px] tabular-nums">
                <span className="min-w-0 flex-1 truncate"><GameName runs={colourRuns(player.name)} /></span>
                <span className="w-[34px] text-right font-semibold">{player.score}</span>
                <span className="w-[34px] text-right text-tertiary">{player.ping}</span>
              </div>
            ))}
          </div>
          <div className="flex items-center gap-2 px-1.5 pb-1.5">
            <Button ref={joinRef} variant="prominent" size="md" className="flex-1" disabled={!details.canJoin} onClick={() => browser.join()}>
              {details.canJoin && <PlayIcon aria-hidden fill="currentColor" />}
              {details.join}
            </Button>
            <Button
              size="md"
              className={cn("w-9 px-0", details.favorite ? "text-brand" : "text-tertiary")}
              aria-pressed={details.favorite}
              aria-label={details.favorite ? "Remove from favorites" : "Add to favorites"}
              onClick={() => browser.toggleFavorite(details.address)}
            >
              <StarIcon aria-hidden className="size-4" fill={details.favorite ? "currentColor" : "none"} />
            </Button>
          </div>
        </>
      )}
    </aside>
  )
}

function RadioOff() {
  return (
    <svg width="30" height="30" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="1.3" aria-hidden className="text-tertiary">
      <path d="M4.9 19.1C1 15.2 1 8.8 4.9 4.9" /><path d="M7.8 16.2c-2.3-2.3-2.3-6.1 0-8.5" />
      <circle cx="12" cy="12" r="2" /><path d="M16.2 7.8c2.3 2.3 2.3 6.1 0 8.5" /><path d="M19.1 4.9C23 8.8 23 15.1 19.1 19" />
    </svg>
  )
}

function ConnectDialog({ browser, joinRef }: { browser: ServerBrowser; joinRef: React.RefObject<HTMLButtonElement | null> }) {
  const state = useStore(browser) as any
  const connect = state.connect
  return (
    <Dialog open={connect.open} onOpenChange={open => { if (!open) browser.closeConnect() }}>
      <DialogContent showCloseButton={false} className={cn(dialogPanel, "flex w-[520px] flex-col gap-4 rounded-(--radius-panel) border border-[var(--system-sheet-edge,var(--glass-stroke))] bg-glass-solid p-[22px] shadow-[0_22px_60px_var(--glass-shadow)]")}>
        <form
          className="flex flex-col gap-4"
          onSubmit={event => {
            event.preventDefault()
            if (browser.lookup() === "focus-join") requestAnimationFrame(() => joinRef.current?.focus())
          }}
        >
          <DialogTitle className={cn(dialogTitle, "text-[17px] font-[650]")}>Connect to Address</DialogTitle>
          <DialogDescription className={dialogText}>Choose an address on the refreshed server list.</DialogDescription>
          <Input
            className={capsuleInput}
            autoFocus
            value={connect.target}
            onChange={event => browser.setTarget(event.target.value)}
            placeholder="IP address and port"
            aria-label="Server address"
            autoComplete="off"
            required
          />
          <output role="alert" className="min-h-4 text-xs text-negative empty:min-h-0">{connect.missing}</output>
          <DialogFooter className={dialogFooter}>
            <DialogClose render={<Button size="md" />}>Cancel</DialogClose>
            <Button type="submit" variant="prominent" size="md">Find Server</Button>
          </DialogFooter>
        </form>
      </DialogContent>
    </Dialog>
  )
}

function ago(time: number) {
  const minutes = Math.floor((Date.now() - time) / 60000)
  return minutes < 1 ? "just now" : minutes === 1 ? "1 min ago" : `${minutes} min ago`
}

export { mapName }
