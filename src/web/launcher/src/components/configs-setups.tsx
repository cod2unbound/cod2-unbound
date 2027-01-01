import { cn } from "cn"
import {
  BookmarkIcon,
  ChevronLeftIcon,
  ChevronRightIcon,
  DownloadIcon,
  InfoIcon,
  LoaderCircleIcon,
  RefreshCwIcon,
  SearchIcon,
  ShareIcon,
  ShieldCheckIcon,
} from "lucide-react"
import type { LucideIcon } from "lucide-react"
import { useEffect, useRef, useState } from "react"
import type * as React from "react"

import { AddButton } from "@/components/configs-import"
import type { AddActions } from "@/components/configs-import"
import { PopUp, discoverBody, pageBar } from "@/components/configs-parts"
import { MapScene } from "@/components/library-parts"
import { Banner, Empty, HeroScene } from "@/components/parts"
import { Button, buttonVariants } from "@/components/ui/button"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuGroup,
  DropdownMenuItem,
  DropdownMenuLabel,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import type { ConfigDirectoryEntry } from "@/core/directory-index"
import { heroSetups, setupFilters, setupOrders, setupTeams, styleShelves } from "@/core/setup-lists"
import type { ConfigSetupFilter, ConfigSetupShelf } from "@/core/setup-lists"
import type { Configs } from "@/lib/configs"
import type { Importer } from "@/lib/configs-import"
import { checkerHash, setupHash, setupsHash } from "@/lib/configs-route"
import {
  cardNote,
  catalogueAddress,
  filterWords,
  initials,
  orderIn,
  orderWords,
  removalAddress,
  setupMap,
  setupsList,
  setupsStatus,
  staleWords,
} from "@/lib/configs-setups"
import type { Setups, SetupsState } from "@/lib/configs-setups"
import type { Sharing } from "@/lib/configs-share"
import { useStore } from "@/lib/use-store"

/* Player Setups: a front page with a few of them, a page for each group, the results of a search and what the player
   saved. Names and stories are other people's words, so each is only ever text and can't turn the words beside it. */

export const setupLink =
  "flex h-7 w-fit items-center gap-1 rounded-capsule px-1.5 -ms-1.5 -mbs-1.5 -mbe-3 text-control font-semibold text-link no-underline hover:underline"
const outside = { target: "_blank", rel: "noopener noreferrer" } as const
const plainCard =
  "min-w-0 text-inherit no-underline outline-none focus-visible:outline-3 focus-visible:outline-offset-2 focus-visible:outline-ring/75 focus-visible:outline-solid"

function SetupSearch({ setups, onSearch }: { setups: Setups; onSearch: () => void }) {
  const query = useStore(setups, () => setups.state.query)
  return (
    <label className="glass flex h-11 max-w-70 min-w-40 basis-70 items-center gap-2 rounded-capsule px-3.5 text-tertiary focus-within:outline-3 focus-within:outline-offset-2 focus-within:outline-ring/75 focus-within:outline-solid">
      <SearchIcon aria-hidden className="size-3.75 shrink-0" />
      <input
        type="search"
        value={query}
        onChange={(event) => {
          setups.search(event.target.value)
          if (event.target.value.trim() !== "") {
            onSearch()
          }
        }}
        placeholder="Search players, teams or styles"
        aria-label="Search players, teams or styles"
        className="min-w-0 flex-1 bg-transparent text-control text-ellipsis text-foreground outline-none placeholder:text-tertiary"
      />
      {query === "" && (
        <kbd aria-hidden className="font-sans text-xs text-hint">
          /
        </kbd>
      )}
    </label>
  )
}

/** The bar over every page of Player Setups. It stays while they change, so that a search goes on being typed. */
export function SetupsBar({
  setups,
  status,
  onSearch,
}: {
  setups: Setups
  status: boolean
  onSearch: () => void
}) {
  return (
    <div className={pageBar}>
      <SetupSearch setups={setups} onSearch={onSearch} />
      <div className="flex-1" />
      {status && <CatalogueStatus setups={setups} />}
    </div>
  )
}

function CatalogueStatus({ setups }: { setups: Setups }) {
  const state = useStore(setups)
  return (
    <div className="glass flex h-11 shrink-0 items-center gap-1.5 rounded-capsule ps-4 pe-1">
      <span role="status" className="text-xs whitespace-nowrap text-muted-foreground tabular-nums">
        {setupsStatus(state)}
      </span>
      <Button
        variant="icon"
        size="icon"
        aria-label="Check the catalogue for new setups"
        disabled={state.phase === "loading"}
        onClick={() => void setups.reload()}
      >
        <RefreshCwIcon aria-hidden className="size-4.25" />
      </Button>
    </div>
  )
}

export interface SetupsProps {
  readonly setups: Setups
  readonly configs: Configs
  readonly importer: Importer
  readonly sharing: Sharing
  readonly actions: AddActions
  readonly light: boolean
}

export function SetupsPage({
  setups,
  configs,
  importer,
  sharing,
  actions,
  light,
  filter,
}: SetupsProps & { filter: ConfigSetupFilter | null }) {
  const state = useStore(setups)
  const { running, loadouts } = useStore(configs)
  const searching = state.query.trim() !== ""
  const top = useRef<HTMLElement>(null)
  useEffect(() => void setups.open(), [setups])
  useEffect(() => {
    top.current?.scrollTo({ top: 0 })
  }, [filter, searching])
  const { phase, snapshot, stale } = state
  const all = snapshot?.index.entries ?? []
  const ready = phase === "ready" && snapshot !== null
  const grid = ready && all.length > 0 && (searching || filter !== null)
  const list = grid ? setupsList(state, filter ?? "all") : null
  const own = <OwnConfigs importer={importer} actions={actions} disabled={running} />
  return (
    <section ref={top} aria-label={list?.title ?? "Player Setups"} className={discoverBody}>
      {grid && (
        <a href={setupsHash()} className={setupLink} onClick={() => setups.search("")}>
          <ChevronLeftIcon aria-hidden className="size-3.5" strokeWidth={2} />
          Player Setups
        </a>
      )}
      <header className="flex shrink-0 items-end gap-5">
        <div className="flex min-w-0 flex-1 flex-col gap-1.5">
          <h1 className="t-page m-0 truncate">{list?.title ?? "Player Setups"}</h1>
          {list && (
            <p role="status" className="t-sub m-0 truncate tabular-nums">
              {list.detail}
            </p>
          )}
        </div>
        {!grid && loadouts.length > 0 && (
          <ShareYourSetup configs={configs} sharing={sharing} setups={setups} />
        )}
      </header>
      {ready && stale && (
        <Banner role="status" icon={<InfoIcon aria-hidden />} className="-mbs-2 shrink-0 items-center">
          <span className="flex items-center justify-between gap-3">
            {staleWords(state)}
            <Button onClick={() => void setups.reload()}>Try Again</Button>
          </span>
        </Banner>
      )}
      {(phase === "loading" || phase === "idle") && <Loading />}
      {phase === "failed" && (
        <>
          <Empty
            title={state.problem?.title ?? "The catalogue couldn’t be reached"}
            className="shrink-0 pbs-11 pbe-5"
          >
            <p role="alert" className="t-sub m-0 max-w-130">
              {state.problem?.text} Your own loadouts, Add a Config and Check a Config work without it.
            </p>
            <Button variant="prominent" onClick={() => void setups.reload()}>
              Try Again
            </Button>
          </Empty>
          {own}
        </>
      )}
      {ready && all.length === 0 && (
        <>
          <Empty title="No setups yet" className="shrink-0 pbs-11 pbe-5">
            <p className="t-sub m-0">
              The catalogue doesn’t list any player setups yet. You can still bring in a config of your own.
            </p>
          </Empty>
          {own}
        </>
      )}
      {list && (
        <>
          {!searching && <Filters setups={setups} state={state} filter={filter ?? "all"} />}
          {list.entries.length > 0 ? (
            <SetupGrid setups={setups} state={state} entries={list.entries} />
          ) : (
            <Empty
              title={`No setup matches “${state.query.trim()}”`}
              className="shrink-0 py-15 wrap-anywhere"
            >
              <p className="t-sub m-0">
                Try a team, an era or where it was published. Search looks through {all.length} setups.
              </p>
              <Button onClick={() => setups.search("")}>Clear Search</Button>
            </Empty>
          )}
        </>
      )}
      {ready && all.length > 0 && !list && (
        <>
          <Hero setups={setups} entries={heroSetups(all)} light={light} />
          {styleShelves(all).map((shelf) => (
            <Shelf key={shelf.filter} shelf={shelf} />
          ))}
          <Teams setups={setups} entries={all} />
          {own}
        </>
      )}
      {phase !== "loading" && phase !== "idle" && <Footer />}
    </section>
  )
}

export function SavedPage({ setups }: { setups: Setups }) {
  const state = useStore(setups)
  useEffect(() => {
    // A search looks through the whole list, so its words don't stand over this one.
    setups.search("")
    void setups.open()
  }, [setups])
  const { saved, phase, snapshot } = state
  const listed = saved.flatMap(({ entry }) => entry ?? [])
  const gone = saved.filter(({ entry }) => entry === null)
  return (
    <section aria-label="Saved" className={discoverBody}>
      <header className="flex shrink-0 flex-col gap-1.5">
        <h1 className="t-page m-0">Saved</h1>
        {saved.length > 0 && (
          <p className="t-sub m-0 tabular-nums">
            {saved.length === 1 ? "1 setup" : `${saved.length} setups`}
          </p>
        )}
      </header>
      {!snapshot && phase !== "failed" ? (
        <Loading />
      ) : (
        saved.length === 0 && (
          <Empty title="Nothing saved" className="shrink-0 py-15">
            <p className="t-sub m-0">
              {snapshot
                ? "Players you save appear here, so you can come back to their setups."
                : "Players you save appear here. The catalogue isn’t available yet, so there’s nothing to show."}
            </p>
            <a className={buttonVariants()} href={setupsHash()}>
              Browse Player Setups
            </a>
          </Empty>
        )
      )}
      {listed.length > 0 && (
        <SetupGrid
          setups={setups}
          state={{ ...state, order: "featuredFirst" }}
          entries={listed}
          marked={false}
        />
      )}
      {gone.length > 0 && (
        <ul className="m-0 list-none overflow-hidden rounded-panel border border-border bg-card p-0 [&>*+*]:row-divider">
          {gone.map(({ id }) => (
            <li key={id} className="flex items-center gap-3 px-5 py-3">
              <BookmarkIcon aria-hidden className="size-4 text-muted-foreground" />
              <span className="flex min-w-0 flex-1 flex-col gap-0.75">
                <span className="text-sm">No longer in the catalogue</span>
                <span className="t-help">
                  This saved setup isn’t in the signed catalogue any more, so its details can’t be shown.
                </span>
              </span>
              <Button aria-label="Remove this saved setup" onClick={() => void setups.save(id, false)}>
                Remove
              </Button>
            </li>
          ))}
        </ul>
      )}
      <Footer />
    </section>
  )
}

function Loading() {
  return (
    <>
      <p role="status" className="t-sub m-0 -mbs-2 flex items-center gap-2.5">
        <LoaderCircleIcon aria-hidden className="size-3.75 animate-spin text-brand" />
        Getting the catalogue…
      </p>
      <div aria-hidden className="h-75 shrink-0 rounded-art border border-border bg-card" />
      <div aria-hidden className="grid grid-cols-3 gap-3.5">
        {["opacity-80", "opacity-55", "opacity-30"].map((faint) => (
          <div key={faint} className={cn("h-62.5 rounded-card border border-border bg-card", faint)} />
        ))}
      </div>
    </>
  )
}

function Footer() {
  return (
    <footer className="t-help mbs-auto flex shrink-0 items-baseline justify-between gap-4 max-xl:flex-col max-xl:gap-2">
      <span>
        Setups are collected from public pages and credited to where they were published. Passwords and
        personal details are removed.
      </span>
      <span className="flex shrink-0 gap-3.5">
        <a href={catalogueAddress} {...outside}>
          Catalogue on GitHub
        </a>
        <a href={removalAddress} {...outside}>
          Ask to remove or correct a setup
        </a>
      </span>
    </footer>
  )
}

/** Sends one of the player's loadouts to Player Setups. With one loadout there is nothing to choose. */
function ShareYourSetup({
  configs,
  sharing,
  setups,
}: {
  configs: Configs
  sharing: Sharing
  setups: Setups
}) {
  const { loadouts, running } = useStore(configs)
  const { snapshot } = useStore(setups)
  useStore(sharing)
  const free = loadouts.filter(
    ({ id, problem }) => problem === null && sharing.status(id, snapshot).phase === "notShared"
  )
  const face = (
    <>
      <ShareIcon aria-hidden />
      Share Your Setup…
    </>
  )
  if (loadouts.length === 1 && free[0]) {
    return (
      <Button size="md" disabled={running} onClick={() => void sharing.open(free[0].id)}>
        {face}
      </Button>
    )
  }
  return (
    <DropdownMenu>
      <DropdownMenuTrigger disabled={running} render={<Button size="md" />}>
        {face}
      </DropdownMenuTrigger>
      <DropdownMenuContent align="end" className="max-w-75">
        <DropdownMenuGroup>
          <DropdownMenuLabel>Share a loadout</DropdownMenuLabel>
          {loadouts.map(({ id, displayName }) => (
            <DropdownMenuItem
              key={id}
              disabled={!free.some((loadout) => loadout.id === id)}
              onClick={() => void sharing.open(id)}
            >
              <span className="truncate">{displayName}</span>
            </DropdownMenuItem>
          ))}
        </DropdownMenuGroup>
        {free.length < loadouts.length && (
          <p className="m-0 px-2.5 pbs-2 pbe-1 text-caption leading-help text-pretty text-tertiary">
            A loadout that is shared already has Stop Sharing in its own menu.
          </p>
        )}
      </DropdownMenuContent>
    </DropdownMenu>
  )
}

export function SaveButton({ setups, id }: { setups: Setups; id: string }) {
  const saved = useStore(setups, () => setups.isSaved(id))
  return (
    <Button
      size="icon"
      className="art-glass"
      aria-pressed={saved}
      aria-label={saved ? "Remove from Saved" : "Save for later"}
      onClick={() => void setups.save(id, !saved)}
    >
      <BookmarkIcon aria-hidden className={cn(saved && "fill-current text-art-gold")} />
    </Button>
  )
}

/** The round badge with a player's initials. */
export function Badge({ name, large = false }: { name: string; large?: boolean }) {
  return (
    <span
      aria-hidden
      className={cn(
        "flex shrink-0 items-center justify-center rounded-full font-stencil font-extrabold ring-1",
        large
          ? "size-19.5 border-3 border-art-badge-edge bg-art-badge text-host text-art-gold ring-art-gold/60"
          : "relative ms-3.5 -mbs-5.5 size-10 border-2 border-card bg-crate text-lg text-brand ring-selection-stroke"
      )}
    >
      {initials(name)}
    </span>
  )
}

function Hero({
  setups,
  entries,
  light,
}: {
  setups: Setups
  entries: ReadonlyArray<ConfigDirectoryEntry>
  light: boolean
}) {
  const [place, setPlace] = useState(0)
  const at = Math.min(place, entries.length - 1)
  const entry = entries[at]
  if (!entry) {
    return null
  }
  const turn = (step: number) => setPlace((at + step + entries.length) % entries.length)
  return (
    <section
      aria-roledescription="carousel"
      aria-label={`Featured setups, ${at + 1} of ${entries.length}`}
      className="relative h-75 shrink-0 overflow-hidden rounded-art border border-art-edge"
    >
      <HeroScene tone={light ? "day" : "dusk"} className="absolute inset-0" />
      <div aria-hidden className="art-shade absolute inset-0" />
      {entries.length > 1 && (
        <div className="absolute inset-e-6 inset-bs-6 flex gap-2">
          <Button
            size="icon"
            className="art-glass"
            aria-label="Previous featured setup"
            onClick={() => turn(-1)}
          >
            <ChevronLeftIcon aria-hidden />
          </Button>
          <Button size="icon" className="art-glass" aria-label="Next featured setup" onClick={() => turn(1)}>
            <ChevronRightIcon aria-hidden />
          </Button>
        </div>
      )}
      <div
        aria-live="polite"
        className="absolute inset-x-7 inset-be-6 flex items-end gap-x-4.5 gap-y-3 @max-xl/page:flex-wrap"
      >
        <Badge name={entry.player} large />
        <div className="flex min-w-0 flex-1 @max-xl/page:basis-1/2 flex-col gap-1.5">
          <span className="eyebrow text-art-eyebrow">
            Featured setup{entry.styleTags[0] !== undefined && ` · ${entry.styleTags[0]}`}
          </span>
          <h2 className="stencil m-0 truncate text-setup text-art-heading">
            <bdi>{entry.player}</bdi>
          </h2>
          <p className="m-0 truncate text-interface text-art-text italic">
            <bdi>{entry.feel}</bdi>
          </p>
        </div>
        <div className="flex shrink-0 gap-2">
          <a className={buttonVariants({ variant: "prominent", size: "md" })} href={setupHash(entry.id)}>
            See This Setup
          </a>
          <SaveButton setups={setups} id={entry.id} />
        </div>
      </div>
      {entries.length > 1 && (
        <div aria-hidden className="absolute inset-x-0 inset-be-2.25 flex justify-center gap-1.5">
          {entries.map(({ id }, index) => (
            <span
              key={id}
              className={cn("h-1.5 rounded-full", index === at ? "w-4.5 bg-art-gold" : "w-1.5 bg-art-dot")}
            />
          ))}
        </div>
      )}
    </section>
  )
}

function SetupCard({
  entry,
  note,
  saved,
  className,
}: {
  entry: ConfigDirectoryEntry
  note: string | null
  saved: boolean
  className?: string
}) {
  const { id, player, team, era, feel, facts } = entry
  const values = [
    { label: "Mouse speed", value: facts?.sensitivity },
    { label: "resolution", value: facts?.resolution?.replace("x", "×") },
  ].flatMap(({ label, value }) => (value ? [{ label, value }] : []))
  return (
    <a
      href={setupHash(id)}
      className={cn(
        plainCard,
        "flex flex-col overflow-hidden rounded-card border border-border bg-card hover:border-selection-stroke",
        className
      )}
    >
      <MapScene map={setupMap(entry)} className="h-26 w-full" />
      <Badge name={player} />
      <span className="flex min-w-0 flex-col gap-2 px-4 pbs-2 pbe-3.5">
        <span className="flex min-w-0 flex-col gap-0.5">
          <span className="flex items-center gap-1.5 text-intro leading-panel font-semibold text-heading">
            <bdi className="truncate">{player}</bdi>
            {saved && (
              <BookmarkIcon
                role="img"
                aria-label="Saved"
                className="ms-auto size-3.25 shrink-0 fill-current text-brand"
              />
            )}
          </span>
          <span className="t-help truncate">
            <bdi>{team ?? "No team listed"}</bdi> · {era}
          </span>
        </span>
        <span className="truncate text-control text-chip-text">
          <bdi>{feel}</bdi>
        </span>
        {values.length > 0 && (
          <span className="flex gap-4">
            {values.map(({ label, value }) => (
              <span key={label} className="flex min-w-0 flex-col gap-0.5">
                <bdi className="truncate text-subhead leading-none font-panel text-heading tabular-nums">
                  {value}
                </bdi>
                <span className="t-help">{label}</span>
              </span>
            ))}
          </span>
        )}
        {note !== null && (
          <span className="t-help truncate tabular-nums">
            <bdi>{note}</bdi>
          </span>
        )}
      </span>
    </a>
  )
}

function SetupGrid({
  setups,
  state,
  entries,
  marked = true,
}: {
  setups: Setups
  state: SetupsState
  entries: ReadonlyArray<ConfigDirectoryEntry>
  /** Whether a saved setup carries its mark. Among the saved ones it says nothing. */
  marked?: boolean
}) {
  return (
    <ul className="m-0 grid shrink-0 list-none grid-cols-3 gap-3.5 p-0 max-xl:grid-cols-2">
      {entries.map((entry) => (
        <li key={entry.id} className="flex min-w-0">
          <SetupCard
            entry={entry}
            note={cardNote(state, entry)}
            saved={marked && setups.isSaved(entry.id)}
            className="flex-1"
          />
        </li>
      ))}
    </ul>
  )
}

/** One style: its first setups in a row that runs out of the page, with arrows for a mouse that can't scroll sideways. */
function Shelf({ shelf: { filter, entries, total } }: { shelf: ConfigSetupShelf }) {
  const { title, note } = filterWords[filter]
  const row = useRef<HTMLUListElement>(null)
  const [longer, setLonger] = useState(false)
  useEffect(() => {
    const list = row.current
    if (!list) {
      return
    }
    const observer = new ResizeObserver(() => setLonger(list.scrollWidth > list.clientWidth + 1))
    observer.observe(list)
    return () => observer.disconnect()
  }, [entries.length])
  const move = (step: number) => {
    const list = row.current
    list?.scrollBy({
      left: step * list.clientWidth * 0.8,
      behavior: matchMedia("(prefers-reduced-motion: reduce)").matches ? "auto" : "smooth",
    })
  }
  return (
    <section aria-label={title} className="flex shrink-0 flex-col gap-3">
      <div className="flex items-end gap-3">
        <div className="flex min-w-0 flex-1 flex-col gap-0.5">
          <h2 className="m-0 text-xl leading-interface font-bold text-heading">{title}</h2>
          <span className="t-sub">{note}</span>
        </div>
        <a
          href={setupsHash(filter)}
          aria-label={`See all ${total} ${title} setups`}
          className="text-control font-semibold whitespace-nowrap"
        >
          See All {total}
        </a>
        {longer && (
          <span className="flex gap-1.5">
            <Button size="icon-sm" aria-label={`Earlier ${title} setups`} onClick={() => move(-1)}>
              <ChevronLeftIcon aria-hidden />
            </Button>
            <Button size="icon-sm" aria-label={`More ${title} setups`} onClick={() => move(1)}>
              <ChevronRightIcon aria-hidden />
            </Button>
          </span>
        )}
      </div>
      <ul
        ref={row}
        className="-ms-0.5 -me-6 mbs-0 mbe-0 flex list-none gap-3.5 overflow-x-auto p-0.5 pe-6 no-scrollbar"
      >
        {entries.map((entry) => (
          <li key={entry.id} className="flex w-62.5 shrink-0">
            <SetupCard entry={entry} note={null} saved={false} className="flex-1" />
          </li>
        ))}
      </ul>
    </section>
  )
}

function Teams({ setups, entries }: { setups: Setups; entries: ReadonlyArray<ConfigDirectoryEntry> }) {
  const teams = setupTeams(entries).slice(0, 5)
  if (teams.length === 0) {
    return null
  }
  return (
    <section aria-label="Teams" className="flex shrink-0 flex-col gap-3">
      <div className="flex flex-col gap-0.5">
        <h2 className="m-0 text-xl leading-interface font-bold text-heading">Teams</h2>
        <span className="t-sub">Every setup published under a team’s name.</span>
      </div>
      <div className="flex gap-3">
        {teams.map(({ name, count }) => (
          <button
            key={name}
            type="button"
            aria-label={`${name}, ${count} setups. Shows them`}
            className={cn(
              plainCard,
              "flex h-18 flex-1 cursor-pointer flex-col justify-center gap-1 rounded-crate border border-input bg-crate px-4.5 text-start hover:border-selection-stroke"
            )}
            onClick={() => setups.search(name)}
          >
            <bdi className="truncate text-intro leading-panel font-semibold text-heading">{name}</bdi>
            <span className="t-help tabular-nums">{count} setups</span>
          </button>
        ))}
      </div>
    </section>
  )
}

function Filters({
  setups,
  state,
  filter,
}: {
  setups: Setups
  state: SetupsState
  filter: ConfigSetupFilter
}) {
  const orders = setupOrders(state.popularity)
  return (
    <div className="-mbs-2 flex shrink-0 flex-wrap items-center gap-2">
      <nav aria-label="Narrow the setups" className="flex flex-wrap gap-2">
        {setupFilters(state.snapshot?.index.entries ?? []).map((known) => (
          <a
            key={known}
            href={setupsHash(known)}
            aria-current={known === filter ? "page" : undefined}
            className={buttonVariants({ variant: known === filter ? "prominent" : "default" })}
          >
            {filterWords[known].label}
          </a>
        ))}
      </nav>
      {orders.length > 1 && (
        <>
          <span aria-hidden className="t-help ms-auto">
            Order
          </span>
          <PopUp
            label="Order"
            value={orderIn(state)}
            options={orders.map((order) => ({ value: order, label: orderWords[order] }))}
            onPick={(order) => setups.sort(order)}
          />
        </>
      )}
    </div>
  )
}

function Promo({
  icon: Icon,
  eyebrow,
  title,
  text,
  children,
}: {
  icon: LucideIcon
  eyebrow: string
  title: string
  text: string
  children: React.ReactNode
}) {
  return (
    <div className="relative flex min-w-0 flex-1 flex-col items-start gap-2 overflow-hidden rounded-panel border border-border bg-card p-5">
      <Icon
        aria-hidden
        strokeWidth={1.2}
        className="pointer-events-none absolute -inset-e-3.5 -inset-be-5.5 size-37.5 text-brand opacity-12"
      />
      <span className="eyebrow text-xs">{eyebrow}</span>
      <h2 className="m-0 text-xl leading-interface font-bold text-heading">{title}</h2>
      <p className="t-sub m-0 mbe-1.5 max-w-90">{text}</p>
      {children}
    </div>
  )
}

function OwnConfigs({
  importer,
  actions,
  disabled,
}: {
  importer: Importer
  actions: AddActions
  disabled: boolean
}) {
  return (
    <section aria-label="Your own configs" className="flex shrink-0 gap-3.5 max-lg:flex-col">
      <Promo
        icon={DownloadIcon}
        eyebrow="Your own config"
        title="Bring the config you already play with"
        text="From a file, a link, your Windows install or the clipboard. You review every line before it becomes a loadout."
      >
        <AddButton importer={importer} actions={actions} disabled={disabled} />
      </Promo>
      <Promo
        icon={ShieldCheckIcon}
        eyebrow="Before a match"
        title="Check a config against a server’s rules"
        text="See which lines the rules would refuse and fix them, without adding anything to your loadouts."
      >
        <a className={buttonVariants({ size: "md" })} href={checkerHash}>
          Check a Config
        </a>
      </Promo>
    </section>
  )
}
