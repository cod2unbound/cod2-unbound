import { Menu } from "@base-ui/react/menu"
import { cn } from "cn"
import {
  ChevronDownIcon,
  ChevronRightIcon,
  EllipsisIcon,
  MonitorIcon,
  NewspaperIcon,
  PlayIcon,
  RadioIcon,
  TriangleAlertIcon,
  XIcon,
} from "lucide-react"
import { useState } from "react"
import type { ReactNode } from "react"

import type { Launcher } from "@/app-state"
import { Choice } from "@/components/choice"
import { useConfirm } from "@/components/confirm"
import { newsAction } from "@/components/help"
import { HeroScene, Scene, Status } from "@/components/parts"
import { BlockedNotice } from "@/components/report-blocked"
import { PlayerCard } from "@/components/player-card"
import { Button, buttonVariants } from "@/components/ui/button"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuItem,
  DropdownMenuLabel,
  DropdownMenuRadioGroup,
  DropdownMenuRadioItem,
  DropdownMenuSeparator,
  DropdownMenuShortcut,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import { joinLink } from "@/core/server-address"
import { checkupHash } from "@/lib/configs-door"
import { loadoutHash } from "@/lib/configs-route"
import { copyText } from "@/lib/copy.ts"
import { savedServers } from "@/lib/home-servers.ts"
import type { SavedServer } from "@/lib/home-servers.ts"
import { canDraw, sizeWords } from "@/lib/loadouts.ts"
import { plainName, scene } from "@/lib/names"
import { features } from "@/lib/features.ts"
import { hasPage } from "@/lib/pages.ts"
import { isMac, launchKeys } from "@/lib/shortcuts.ts"
import { useStore } from "@/lib/use-store"

const chip =
  "glass flex h-10 shrink-0 items-center gap-2.5 rounded-capsule px-4 text-control font-medium whitespace-nowrap text-chip-text no-underline outline-none hover:bg-button-hover focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-2 focus-visible:outline-ring/75 cursor-pointer"
const card = "flex min-w-0 flex-col rounded-panel border bg-card p-5"
const cardHead = "flex items-baseline justify-between gap-3"

/* Where the tab rests whenever no game runs: the hero with Launch and Find a Server, the chips that say what Launch
   will use, Jump back in, the last match and What's New. In a narrow window the news are a chip instead of a card. */
export function Home({
  launcher,
  light,
  onLaunch,
  stopped,
  onDismissStopped,
  inert,
  children,
}: {
  launcher: Launcher
  light: boolean
  onLaunch: () => void
  /** The mark that the last game left when it stopped by itself. "key": it lacked a CD key. */
  stopped: string | null
  onDismissStopped: () => void
  inert: boolean
  children: ReactNode
}) {
  const { running } = useStore(launcher.gameTab)
  const { lastFour } = useStore(launcher.playerKey)
  // The list, the favorites and the recent servers are all the server browser's.
  useStore(launcher.servers)
  const { match, emptied, noFiles } = useStore(launcher.page)
  const unready = emptied || noFiles
  const { status, stopper } = useStore(launcher.crashes)
  const showMatch = features.matchSummaries || match !== null
  const first = launcher.servers.recent.length === 0
  const sub = running
    ? "The game is running in another tab of this browser. Go back to that tab, or quit the game there to launch it here."
    : first
      ? `${unready ? "Setup asks for your game folder first. " : "You’re set up. "}Launch opens the game’s own menu, exactly as on a PC. Or pick a server here first.`
      : `${unready ? "Setup asks for your game folder first. " : ""}Launch opens the game’s own menu, exactly as on a PC: join, host or change your options.`
  return (
    <div className="relative flex flex-col min-h-home" inert={inert}>
      <div
        className="pointer-events-none absolute inset-x-0 inset-bs-0 h-160 overflow-hidden bg-background"
        aria-hidden
      >
        <HeroScene tone={light ? "day" : "dusk"} className="absolute inset-0" />
        <div className="absolute inset-0 home-scrim" />
        <div className="absolute inset-0 bg-linear-to-b from-transparent from-60% to-background" />
      </div>
      {children}
      <main className="relative flex flex-1 flex-col px-8 pbe-5 xl:px-18 xl:pbe-6">
        <section
          aria-labelledby="hero-title"
          className="flex min-h-67 w-205 max-w-full flex-col gap-3 pbs-1 pbe-4 xl:min-h-108.5 xl:gap-4.5 xl:pbs-12.5"
        >
          <span className="eyebrow text-intro tracking-kicker">
            {unready ? "Not set up" : first ? "Ready to play" : "Welcome back"}
          </span>
          <h1
            id="hero-title"
            className="m-0 stencil text-hero-small leading-hero text-on-art xl:text-hero dark:title-glow"
          >
            CoD2 Unbound
          </h1>
          <p className="m-0 max-w-135 text-base leading-copy text-on-art">{sub}</p>
          <div className="flex flex-wrap items-center gap-3.5 pbs-3.5">
            <Button variant="prominent" size="lg" disabled={running} onClick={onLaunch}>
              <PlayIcon aria-hidden fill="currentColor" />
              Launch
            </Button>
            <a href="#servers" className={buttonVariants({ size: "lg" })}>
              <RadioIcon aria-hidden className="size-4.5" />
              Find a Server
            </a>
            <span className="ps-1.5 text-xs text-hint">
              {running ? "The game is running in another tab." : launchKeys(isMac(navigator.platform))}
            </span>
          </div>
        </section>
        <Chips launcher={launcher} />
        <div
          className={cn(
            "mbs-4 grid min-h-64 flex-1 gap-4.5 xl:mbs-6",
            showMatch ? "grid-cols-home xl:grid-cols-home-wide" : "grid-cols-1 xl:grid-cols-home"
          )}
        >
          <JumpBackIn launcher={launcher} blocked={running} />
          {showMatch && <LastMatchCard launcher={launcher} />}
          <NewsCard launcher={launcher} />
        </div>
      </main>
      {stopped && !emptied && stopped !== "key" && stopper !== null && (
        <BlockedNotice
          status={status}
          blocked={stopper !== "offline"}
          running={running}
          onAllow={() => launcher.page.set({ sheet: "allowReports" })}
          onLaunch={onLaunch}
          onDismiss={onDismissStopped}
        />
      )}
      {stopped && !emptied && (stopped === "key" || stopper === null) && (
        <div
          role="status"
          className="fixed inset-s-1/2 inset-be-6 z-30 flex max-w-180 -translate-x-1/2 items-center gap-3 rounded-capsule glass py-2.5 ps-4.5 pe-3 text-control"
        >
          <TriangleAlertIcon aria-hidden className="size-4 text-brand" />
          {stopped === "key" ? (
            <>
              <span>
                {lastFour
                  ? "The game couldn’t use your CD key. It needs one to join servers."
                  : "No CD key. The game needs one to join servers."}
              </span>
              <Button aria-haspopup="dialog" onClick={() => launcher.page.set({ sheet: "key" })}>
                {lastFour ? "Replace CD Key…" : "Enter CD Key…"}
              </Button>
            </>
          ) : (
            <>
              <span>
                The game closed unexpectedly. Your settings and loadouts are safe.{status && ` ${status}`}
              </span>
              <Button aria-haspopup="dialog" onClick={() => launcher.page.set({ sheet: "log" })}>
                Show Game Log
              </Button>
              <Button disabled={running} onClick={onLaunch}>
                Launch Again
              </Button>
            </>
          )}
          <Button variant="icon" size="icon-sm" aria-label="Dismiss" onClick={onDismissStopped}>
            <XIcon aria-hidden />
          </Button>
        </div>
      )}
    </div>
  )
}

function Chips({ launcher }: { launcher: Launcher }) {
  const { paired, edition, settings, page: pageState } = launcher
  const page = useStore(pageState)
  const preferences = useStore(settings, () => settings.preferences)
  const extended = paired ? preferences.preferExtended : edition === "CoD2x"
  const version = extended ? COD2X_TITLE : "Original 1.3"
  const inTab = preferences.display === "window"
  const inUse = page.loadouts.find((loadout) => loadout.inUse)
  const size = inUse?.size ?? null
  const setVersion = (value: string) => {
    try {
      settings.save({ ...settings.preferences, preferExtended: value === "cod2x" })
    } catch {
      pageState.set({ notice: "Could not save your game version." })
    }
  }
  return (
    <div className="relative flex min-h-10 flex-wrap items-center gap-2.5">
      <PlayerCard launcher={launcher} name={preferences.name} className={chip} />
      {page.loadouts.length > 0 && (
        <DropdownMenu>
          <DropdownMenuTrigger
            className={cn(chip, "max-w-80")}
            aria-label={
              inUse
                ? `${inUse.name} loadout${size ? `, ${sizeWords(size, " by ")}` : ""}. Choose the loadout for your next game`
                : "Choose the loadout for your next game"
            }
          >
            <span className="flex min-w-0 gap-1">
              <span className="truncate">{inUse ? `${inUse.name} loadout` : "Choose a loadout"}</span>
              {size && <span className="max-xl:hidden">· {sizeWords(size)}</span>}
            </span>
            <ChevronDownIcon aria-hidden className="size-3.25 text-muted-foreground" />
          </DropdownMenuTrigger>
          <DropdownMenuContent className="min-w-58" aria-label="Loadout for your next game">
            <DropdownMenuRadioGroup
              value={inUse?.id ?? ""}
              onValueChange={(id) => void launcher.useLoadout(String(id))}
            >
              <DropdownMenuLabel>Use for your next game</DropdownMenuLabel>
              {page.loadouts.map((loadout) => (
                <DropdownMenuRadioItem
                  key={loadout.id}
                  value={loadout.id}
                  closeOnClick
                  className="group/item"
                >
                  {loadout.name}
                  {loadout.size && <DropdownMenuShortcut>{sizeWords(loadout.size)}</DropdownMenuShortcut>}
                </DropdownMenuRadioItem>
              ))}
            </DropdownMenuRadioGroup>
            {inUse && (
              <>
                <DropdownMenuSeparator />
                <DropdownMenuItem
                  className="ps-7"
                  onClick={() => {
                    location.hash = loadoutHash(inUse.id)
                  }}
                >
                  Edit {inUse.name} in Configs…
                </DropdownMenuItem>
              </>
            )}
          </DropdownMenuContent>
        </DropdownMenu>
      )}
      {paired ? (
        <DropdownMenu open={page.versionMenu} onOpenChange={(open) => pageState.set({ versionMenu: open })}>
          <DropdownMenuTrigger
            className={chip}
            aria-label={`Game version, ${version}. Choose the version the game’s menu opens in`}
          >
            {version}
            <ChevronDownIcon aria-hidden className="size-3.25 text-muted-foreground" />
          </DropdownMenuTrigger>
          <DropdownMenuContent className="min-w-75">
            <DropdownMenuRadioGroup value={extended ? "cod2x" : "stock"} onValueChange={setVersion}>
              <DropdownMenuLabel>The game’s menu opens in</DropdownMenuLabel>
              <DropdownMenuRadioItem closeOnClick value="cod2x" className="group/item">
                {COD2X_TITLE}
                <DropdownMenuShortcut>Community patch</DropdownMenuShortcut>
              </DropdownMenuRadioItem>
              <DropdownMenuRadioItem closeOnClick value="stock" className="group/item">
                Original 1.3<DropdownMenuShortcut>Final official patch</DropdownMenuShortcut>
              </DropdownMenuRadioItem>
            </DropdownMenuRadioGroup>
          </DropdownMenuContent>
        </DropdownMenu>
      ) : (
        <span className={cn(chip, "cursor-default hover:bg-glass")}>{version}</span>
      )}
      <button
        type="button"
        className={chip}
        onClick={() => launcher.openSettings("display")}
        aria-label={`The game ${inTab ? "opens in this tab" : "fills the screen from your first click or key in it"}. Open Display settings`}
      >
        <MonitorIcon aria-hidden className="size-4 text-chip-icon" />
        {inTab ? "In This Tab" : "Full Screen"}
      </button>
      <button
        type="button"
        className={cn(chip, "xl:hidden")}
        aria-haspopup="dialog"
        aria-label="What’s New. Shows the news and releases"
        onClick={() => pageState.set({ sheet: "news" })}
      >
        <NewspaperIcon aria-hidden className="size-4 text-chip-icon" />
        What’s New
      </button>
      {page.attention ? (
        <WarningChip
          title={page.attention.title}
          action="Show…"
          label={page.attention.spoken}
          onClick={() => launcher.openSettings("data")}
        />
      ) : inUse && size && !canDraw(size) ? (
        <WarningChip
          title={`The game can’t show ${sizeWords(size)} here`}
          action="Choose…"
          label={`The game cannot show ${sizeWords(size, " by ")} in a browser and uses the size of the page instead. Choose a resolution for the ${inUse.name} loadout`}
          onClick={() => {
            location.hash = loadoutHash(inUse.id)
          }}
        />
      ) : null}
    </div>
  )
}

function WarningChip({
  title,
  action,
  label,
  onClick,
}: {
  title: string
  action: string
  label: string
  onClick: () => void
}) {
  return (
    <button
      type="button"
      className={cn(chip, "border-selection-stroke")}
      aria-label={label}
      onClick={onClick}
    >
      <TriangleAlertIcon aria-hidden className="size-4 text-brand" />
      <span>
        {title} · <span className="font-semibold text-brand">{action}</span>
      </span>
    </button>
  )
}

/** An empty card: what is not there yet, and how it gets there. */
function CardEmpty({ title, text, children }: { title: string; text: string; children?: ReactNode }) {
  return (
    <div className="flex flex-1 flex-col items-center justify-center gap-2 px-2.5 py-4 text-center">
      <span className="font-stencil text-xl font-extrabold tracking-empty text-chip-icon uppercase">
        {title}
      </span>
      <p className="m-0 text-control text-pretty text-muted-foreground">{text}</p>
      {children}
    </div>
  )
}

function JumpBackIn({ launcher, blocked }: { launcher: Launcher; blocked: boolean }) {
  const [shown, setShown] = useState<"recent" | "favorites">("recent")
  const rows = savedServers(launcher.servers, shown).slice(0, 3)
  const favorites = shown === "favorites"
  return (
    <section aria-labelledby="recent-title" className={cn(card, "gap-2")}>
      <div className={cardHead}>
        <h2 id="recent-title" className="m-0 t-panel">
          Jump back in
        </h2>
        <div className="flex items-baseline gap-3.5">
          <Choice
            aria-label="Show"
            value={shown}
            onValueChange={setShown}
            options={[
              { value: "recent", label: "Recent" },
              { value: "favorites", label: "Favorites" },
            ]}
          />
          <a href={favorites ? "#favorites" : "#recent"} className="text-control">
            {favorites ? "All Favorites" : "All Recent"}
          </a>
        </div>
      </div>
      {rows.length > 0 ? (
        rows.map((row) => <SavedRow key={row.address} launcher={launcher} row={row} blocked={blocked} />)
      ) : (
        <CardEmpty
          title={favorites ? "No favorites yet" : "Nothing played yet"}
          text={
            favorites
              ? "Star a server and it stays here, one click from a match."
              : "Servers you join appear here, ready to rejoin."
          }
        >
          <a href="#servers" className={buttonVariants()}>
            Find a Server
          </a>
        </CardEmpty>
      )}
    </section>
  )
}

function SavedRow({ launcher, row, blocked }: { launcher: Launcher; row: SavedServer; blocked: boolean }) {
  const name = plainName(row.name) || row.address
  return (
    <div className="-mx-2 flex items-center gap-3 rounded-crate py-1.75 ps-1.75 pe-2 hover:bg-hover hover:row-tones has-data-popup-open:bg-selection has-data-popup-open:row-tones">
      {row.silent ? (
        <span
          aria-hidden
          className="flex h-12 w-16 shrink-0 items-center justify-center rounded-action border border-input bg-muted text-tertiary"
        >
          <RadioIcon className="size-4.5" />
        </span>
      ) : (
        <span className="relative h-12 w-16 shrink-0 overflow-hidden rounded-action">
          <Scene kind={scene(row.map)} />
        </span>
      )}
      <span className="flex min-w-0 flex-1 flex-col gap-0.75">
        <span className={cn("truncate text-sm font-semibold", !row.name && "font-mono")}>{name}</span>
        <span className="truncate text-xs text-muted-foreground max-lg:hidden">{row.meta}</span>
        <span className="truncate text-xs text-muted-foreground lg:hidden">{row.brief}</span>
      </span>
      {row.when && (
        <span className="font-mono t-help whitespace-nowrap uppercase max-lg:hidden">{row.when}</span>
      )}
      <Button aria-label={`Join ${name}`} disabled={blocked} onClick={() => void launcher.join(row.address)}>
        <PlayIcon aria-hidden fill="currentColor" className="size-2.75" />
        Join
      </Button>
      <SavedMenu launcher={launcher} row={row} name={name} blocked={blocked} />
    </div>
  )
}

const submenu =
  "relative flex h-6 cursor-default items-center gap-2 rounded-field px-2.5 whitespace-nowrap outline-none select-none data-highlighted:bg-linear-to-b data-highlighted:from-prominent-top data-highlighted:to-prominent-bottom data-highlighted:text-prominent-text data-popup-open:bg-button-hover data-disabled:pointer-events-none data-disabled:opacity-40"

function SavedMenu({
  launcher,
  row: { address, favorite },
  name,
  blocked,
}: {
  launcher: Launcher
  row: SavedServer
  name: string
  blocked: boolean
}) {
  const confirm = useConfirm()
  const { servers } = launcher
  const { loadouts } = useStore(launcher.page)
  const copy = async (text: string, done: string) =>
    servers.notify((await copyText(text)) ? done : "This browser didn’t let the page copy.")
  const setFavorite = async () => {
    const asked =
      !favorite ||
      (await confirm({
        title: `Remove “${name}” from Favorites?`,
        body: "It stays in the server list and in Recent.",
        action: "Remove",
        danger: true,
      }))
    if (asked) {
      await servers.toggleFavorite(address)
    }
  }
  return (
    <DropdownMenu>
      <DropdownMenuTrigger
        render={<Button variant="icon" size="icon-sm" aria-label={`More actions for ${name}`} />}
      >
        <EllipsisIcon aria-hidden className="size-4.25" />
      </DropdownMenuTrigger>
      <DropdownMenuContent align="end" aria-label={name}>
        <DropdownMenuItem disabled={blocked} onClick={() => void launcher.join(address)}>
          Join
        </DropdownMenuItem>
        <Menu.SubmenuRoot>
          <Menu.SubmenuTrigger className={submenu} disabled={blocked || loadouts.length === 0}>
            Join with Loadout
            <ChevronRightIcon aria-hidden className="ms-auto size-3.5" />
          </Menu.SubmenuTrigger>
          <DropdownMenuContent side="inline-end" sideOffset={2}>
            {loadouts.map((loadout) => (
              <DropdownMenuItem key={loadout.id} onClick={() => void launcher.join(address, loadout.id)}>
                {loadout.inUse ? `${loadout.name} (in use)` : loadout.name}
              </DropdownMenuItem>
            ))}
          </DropdownMenuContent>
        </Menu.SubmenuRoot>
        <DropdownMenuSeparator />
        <DropdownMenuItem onClick={() => servers.find(address)}>Show in Servers</DropdownMenuItem>
        <DropdownMenuItem onClick={() => void setFavorite()}>
          {favorite ? "Remove from Favorites" : "Add to Favorites"}
        </DropdownMenuItem>
        <DropdownMenuSeparator />
        <DropdownMenuItem onClick={() => void copy(address, "Address copied.")}>
          Copy Address
        </DropdownMenuItem>
        <DropdownMenuItem onClick={() => void copy(joinLink(address) ?? address, "Join link copied.")}>
          Copy Join Link
        </DropdownMenuItem>
      </DropdownMenuContent>
    </DropdownMenu>
  )
}

const matchRow = "flex h-8.5 items-center justify-between gap-3 border-bs border-separator"

function LastMatchCard({ launcher }: { launcher: Launcher }) {
  const { match } = useStore(launcher.page)
  return (
    <section aria-labelledby="match-title" className={cn(card, "gap-3")}>
      <div className={cardHead}>
        <h2 id="match-title" className="m-0 t-panel">
          Last match
        </h2>
        {hasPage("library") && (
          <a href="#library/matches" className="text-control">
            All Matches
          </a>
        )}
      </div>
      {match ? (
        <>
          <div className="flex items-center gap-3">
            <span className="relative h-12 w-16 shrink-0 overflow-hidden rounded-action">
              <Scene kind={scene(match.map)} />
            </span>
            <span className="flex min-w-0 flex-1 flex-col gap-0.75">
              <span className="truncate text-sm font-semibold" title={match.title}>
                {match.title}
              </span>
              <span className="truncate font-mono t-help uppercase">{match.when}</span>
            </span>
          </div>
          <div className="flex flex-col">
            <div className={matchRow}>
              <span className="t-sub">Ping</span>
              <span className="text-sm font-semibold tabular-nums">{match.ping}</span>
            </div>
            <div className={matchRow}>
              <span className="t-sub">Connection</span>
              {match.connection === "Steady" ? (
                <Status circle={false}>Steady</Status>
              ) : (
                <Status tone={match.connection === "Not measured" ? "none" : "warn"}>
                  {match.connection}
                </Status>
              )}
            </div>
          </div>
          <div className="mbs-auto flex justify-end">
            <a className={buttonVariants()} href={checkupHash(match.endedAt)}>
              Open Check-up
            </a>
          </div>
        </>
      ) : (
        <CardEmpty
          title="Not measured yet"
          text="After your first match, its ping and connection show up here."
        />
      )}
    </section>
  )
}

function NewsCard({ launcher }: { launcher: Launcher }) {
  const news = useStore(launcher.news)
  return (
    <section aria-labelledby="news-title" className={cn(card, "gap-3.5 max-xl:hidden")}>
      <div className={cardHead}>
        <h2 id="news-title" className="m-0 t-panel">
          What’s New
        </h2>
        <Button
          variant="quiet"
          className="h-auto p-0 font-normal"
          aria-haspopup="dialog"
          onClick={() => launcher.page.set({ sheet: "news" })}
        >
          See All
        </Button>
      </div>
      {news.items.slice(0, 2).map((item) => (
        <button
          key={item.title}
          type="button"
          className="flex cursor-pointer flex-col gap-1 rounded-field text-start outline-none hover:underline focus-visible:outline-3 focus-visible:outline-offset-4 focus-visible:outline-ring/75 focus-visible:outline-solid"
          onClick={newsAction(launcher, item)?.run ?? (() => launcher.page.set({ sheet: "news" }))}
        >
          <span className="font-mono text-xs text-address">{item.stamp}</span>
          <span className="text-sm font-semibold">{item.title}</span>
          <span className="line-clamp-3 text-control leading-help text-body">{item.summary}</span>
        </button>
      ))}
      <div className="flex-1" />
      {news.state === "ready" && <span className="t-help">Checked when this page opened.</span>}
      {news.state === "failed" && <span className="t-help">The news couldn’t be loaded.</span>}
    </section>
  )
}
