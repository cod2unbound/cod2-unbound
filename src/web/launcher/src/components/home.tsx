import { cn } from "cn"
import { ChevronDownIcon, FileTextIcon, MonitorIcon, PlayIcon, RadioIcon, TriangleAlertIcon, XIcon } from "lucide-react"
import type * as React from "react"

import { GameName, HeroScene, Scene } from "@/components/parts"
import { Button, buttonVariants } from "@/components/ui/button"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuLabel,
  DropdownMenuRadioGroup,
  DropdownMenuRadioItem,
  DropdownMenuShortcut,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import { colourRuns, scene } from "@/lib/names"
import { news } from "@/news"

export type RecentRow = { address: string; name?: string; meta?: string; map?: string; when?: string }

const chip =
  "glass flex h-10 shrink-0 items-center gap-2.5 rounded-capsule px-4 text-control font-medium whitespace-nowrap text-chip-text no-underline outline-none hover:bg-button-hover focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-2 focus-visible:outline-ring/75 cursor-pointer"

/* Where the tab rests whenever no game runs: the hero with Launch and Find a Server, the chips that say what Launch
   will use, Jump back in and What's New. */
export function Home({
  light,
  name,
  paired,
  edition,
  preferExtended,
  display,
  configName,
  recent,
  onLaunch,
  onJoin,
  onEdition,
  onSettings,
  onConfig,
  stopped,
  onDismissStopped,
  versionMenu,
  onVersionMenu,
  inert,
  children,
}: {
  light: boolean
  name: string
  paired: boolean
  edition: string
  preferExtended: boolean
  display: string
  configName: string
  recent: RecentRow[]
  onLaunch: () => void
  onJoin: (address: string) => void
  onEdition: (extended: boolean) => void
  onSettings: () => void
  onConfig: () => void
  stopped?: boolean
  onDismissStopped?: () => void
  versionMenu?: boolean
  onVersionMenu?: (open: boolean) => void
  inert?: boolean
  children?: React.ReactNode
}) {
  const first = recent.length === 0
  const hero = first
    ? { eyebrow: "Ready to play", sub: "You’re set up. Launch opens the game’s own menu, exactly as on a PC. Or pick a server here first." }
    : { eyebrow: "Welcome back", sub: "Launch opens the game’s own menu, exactly as on a PC: join, host or change your options." }
  const versionName = paired ? (preferExtended ? "CoD2x 1.4.6.8" : "Original 1.3") : edition === "CoD2x" ? "CoD2x 1.4.6.8" : "Original 1.3"
  const displayName = display === "fullscreen" ? "Full Screen" : display === "window" ? "In This Tab" : "Game’s Display"
  return (
    <div className="relative flex min-h-home flex-col" inert={inert}>
      <div className="pointer-events-none absolute inset-x-0 inset-bs-0 h-160 overflow-hidden bg-background" aria-hidden>
        <HeroScene tone={light ? "day" : "dusk"} className="absolute inset-0" />
        <div className="home-scrim absolute inset-0" />
        <div className="absolute inset-0 bg-linear-to-b from-transparent from-60% to-background" />
      </div>
      {children}
      <main className="relative flex flex-1 flex-col px-18 pbe-8">
        <section aria-labelledby="hero-title" className="flex min-h-113 w-205 max-w-full flex-col gap-4.5 pbs-16.5 pbe-8">
          <span className="eyebrow text-intro tracking-kicker">{hero.eyebrow}</span>
          <h1
            id="hero-title"
            className="stencil m-0 text-7xl leading-hero text-on-art md:text-8xl lg:text-hero dark:title-glow"
          >
            CoD2 Unbound
          </h1>
          <p className="m-0 max-w-135 text-base leading-copy text-on-art">{hero.sub}</p>
          <div className="flex flex-wrap items-center gap-3.5 pbs-3.5">
            <Button variant="prominent" size="lg" onClick={onLaunch}>
              <PlayIcon aria-hidden fill="currentColor" />
              Launch
            </Button>
            <a href="#servers" className={buttonVariants({ size: "lg" })}>
              <RadioIcon aria-hidden className="size-4.5" />
              Find a Server
            </a>
          </div>
        </section>

        <div className="relative flex min-h-10 flex-wrap items-center gap-2.5">
          <button type="button" className={cn(chip, "ps-2.5")} onClick={onSettings} aria-label={`You play as ${name ? stripColours(name) : "your game profile’s name"}. Change your name in Settings`}>
            <ProfileMark />
            <GameName runs={colourRuns(name || "Game profile")} className="font-semibold" />
          </button>
          {paired ? (
            <DropdownMenu open={versionMenu} onOpenChange={open => onVersionMenu?.(open)}>
              <DropdownMenuTrigger
                className={chip}
                aria-label={`Game version, ${versionName}. Choose the version the game’s menu opens in`}
              >
                {versionName}
                <ChevronDownIcon aria-hidden className="size-3.25 text-muted-foreground" />
              </DropdownMenuTrigger>
              <DropdownMenuContent className="min-w-75" sideOffset={6}>
                <DropdownMenuRadioGroup value={preferExtended ? "cod2x" : "stock"} onValueChange={value => onEdition(value === "cod2x")}>
                  <DropdownMenuLabel>The game’s menu opens in</DropdownMenuLabel>
                  <DropdownMenuRadioItem closeOnClick value="cod2x" className="group/item">
                    CoD2x 1.4.6.8<DropdownMenuShortcut>Community patch</DropdownMenuShortcut>
                  </DropdownMenuRadioItem>
                  <DropdownMenuRadioItem closeOnClick value="stock" className="group/item">
                    Original 1.3<DropdownMenuShortcut>Final official patch</DropdownMenuShortcut>
                  </DropdownMenuRadioItem>
                </DropdownMenuRadioGroup>
              </DropdownMenuContent>
            </DropdownMenu>
          ) : (
            <span className={cn(chip, "cursor-default hover:bg-glass")}>{versionName}</span>
          )}
          <button type="button" className={chip} onClick={onSettings} aria-label={`The game opens ${displayName.toLowerCase()}. Change it in Settings`}>
            <MonitorIcon aria-hidden className="size-4 text-chip-icon" />
            {displayName}
          </button>
          <button type="button" className={chip} onClick={onConfig} aria-label={configName ? `Your config, ${configName}. Load another in Settings` : "Load a config in Settings"}>
            <FileTextIcon aria-hidden className="size-4 text-chip-icon" />
            {configName || "Load Config"}
          </button>
        </div>

        <div className="mbs-9 grid min-h-64 flex-1 grid-cols-home gap-4.5">
          <section aria-labelledby="recent-title" className="flex flex-col gap-2 rounded-panel border bg-card p-5">
            <div className="flex items-baseline justify-between">
              <h2 id="recent-title" className="t-panel m-0">Jump back in</h2>
              <a href="#recent" className="text-control">All Recent</a>
            </div>
            {first ? (
              <div className="flex flex-col items-center gap-2 px-2.5 py-8.5 text-center">
                <span className="font-stencil text-xl font-extrabold tracking-empty text-chip-icon uppercase">Nothing played yet</span>
                <p className="m-0 text-control text-muted-foreground">Servers you join appear here, ready to rejoin.</p>
                <a href="#servers" className={buttonVariants()}>Find a Server</a>
              </div>
            ) : (
              recent.slice(0, 3).map(row => (
                <div key={row.address} className="-mx-2 flex items-center gap-3 rounded-crate py-1.75 pe-2 ps-1.75 hover:bg-hover">
                  <span className="relative h-12 w-16 shrink-0 overflow-hidden rounded-action">
                    <Scene kind={scene(row.map || "")} />
                  </span>
                  <span className="flex min-w-0 flex-1 flex-col gap-0.75">
                    <span className="truncate text-sm font-semibold">
                      {row.name ? stripColours(row.name) : <span className="font-mono">{row.address}</span>}
                    </span>
                    <span className="truncate text-xs text-muted-foreground">{row.meta || row.address}</span>
                  </span>
                  {row.when && <span className="t-help font-mono whitespace-nowrap uppercase">{row.when}</span>}
                  <Button aria-label={`Join ${row.name ? stripColours(row.name) : row.address}`} onClick={() => onJoin(row.address)}>
                    <PlayIcon aria-hidden fill="currentColor" className="size-2.75" />
                    Join
                  </Button>
                </div>
              ))
            )}
          </section>

          <section aria-labelledby="news-title" className="flex flex-col gap-3.5 rounded-panel border bg-card p-5">
            <div className="flex items-baseline justify-between">
              <h2 id="news-title" className="t-panel m-0">What’s New</h2>
              <a href="https://cod2unbound.com/whats-new" target="_blank" rel="noopener noreferrer" className="text-control">See All</a>
            </div>
            {news.map(item => (
              <div key={item.title} className="flex flex-col gap-1">
                <span className="font-mono text-xs text-address uppercase">{item.stamp}</span>
                <span className="text-sm font-semibold">{item.title}</span>
                <span className="text-control leading-help text-body">{item.body}</span>
              </div>
            ))}
          </section>
        </div>
      </main>

      {stopped && (
        <div role="status" className="glass fixed inset-be-6 inset-s-1/2 z-30 flex max-w-180 -translate-x-1/2 items-center gap-3 rounded-capsule py-2.5 pe-3 ps-4.5 text-control">
          <TriangleAlertIcon aria-hidden className="size-4 text-brand" />
          <span>The game stopped unexpectedly. Your config and key are safe.</span>
          <Button onClick={onLaunch}>Launch Again</Button>
          <Button variant="icon" size="icon-sm" aria-label="Dismiss" onClick={onDismissStopped}>
            <XIcon aria-hidden />
          </Button>
        </div>
      )}
    </div>
  )
}

export const stripColours = (name: string) => name.replace(/\^\d/g, "")

/* The small profile card the boards draw in the name chip. */
function ProfileMark() {
  return (
    <svg width="17" height="22" viewBox="0 0 30 38" aria-hidden className="shrink-0">
      <rect x="2" y="4" width="26" height="32" rx="7" fill="#b9b4a6" />
      <circle cx="15" cy="10" r="2.6" fill="#22251b" />
      <rect x="7" y="18" width="16" height="2.4" rx="1.2" fill="#6f6b5e" />
      <rect x="7" y="23" width="11" height="2.4" rx="1.2" fill="#6f6b5e" />
      <rect x="7" y="28" width="14" height="2.4" rx="1.2" fill="#6f6b5e" />
    </svg>
  )
}
