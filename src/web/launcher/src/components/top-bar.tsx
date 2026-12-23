import { cn } from "cn"
import { CopyIcon, FilmIcon, HouseIcon, RadioIcon, RefreshCwIcon, SettingsIcon } from "lucide-react"

import { Button } from "@/components/ui/button"

/* The bar on every page: the logo at the left, one centred switch with Home, Servers, Library, Configs and Settings, and at the right
   only the line about a newer version. Settings opens over the page and is marked while it is open. */
export function TopBar({
  current,
  newer,
  onSettings,
  onReload,
}: {
  current: "home" | "servers" | "library" | "configs" | "settings"
  newer: boolean
  onSettings: () => void
  onReload: () => void
}) {
  const item =
    "flex h-9 items-center gap-2 rounded-capsule px-4.5 text-control font-semibold text-muted-foreground no-underline outline-none hover:text-heading focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-1 focus-visible:outline-ring/75 aria-[current=page]:bg-button-hover aria-[current=page]:text-heading aria-[current=page]:shadow-highlight aria-pressed:bg-button-hover aria-pressed:text-heading [&_svg]:size-4"
  return (
    <header className="relative z-10 flex h-21 items-center gap-3 pe-6 ps-8">
      <a href="#home" aria-label="CoD2 Unbound, Home" className="flex items-center gap-3 pe-3 no-underline">
        <img src="mark.svg" width={40} height={40} alt="" className="block" />
        <img src="wordmark.svg" alt="" className="block h-4.25 in-data-[theme=light]:hidden" />
        <img src="wordmark-ink.svg" alt="" className="hidden h-4.25 in-data-[theme=light]:block" />
      </a>
      <nav
        aria-label="Pages"
        className="glass absolute inset-bs-5 inset-s-1/2 flex h-11 -translate-x-1/2 items-center gap-0.5 rounded-capsule px-1"
      >
        <a href="#home" className={item} aria-current={current === "home" ? "page" : undefined}>
          <HouseIcon aria-hidden />
          Home
        </a>
        <a href="#servers" className={item} aria-current={current === "servers" ? "page" : undefined}>
          <RadioIcon aria-hidden />
          Servers
        </a>
        <a href="#library" className={item} aria-current={current === "library" ? "page" : undefined}>
          <FilmIcon aria-hidden />
          Library
        </a>
        <a href="#configs" className={item} aria-current={current === "configs" ? "page" : undefined}>
          <CopyIcon aria-hidden />
          Configs
        </a>
        <button type="button" className={cn(item, "cursor-pointer")} aria-haspopup="dialog" aria-pressed={current === "settings"} onClick={onSettings}>
          <SettingsIcon aria-hidden />
          Settings
        </button>
      </nav>
      <div className="flex-1" />
      {newer && (
        <div role="status" className="glass flex h-11 items-center gap-3 rounded-capsule pe-1 ps-4">
          <RefreshCwIcon aria-hidden className="size-4 text-brand" />
          <span className="text-control">A new version is ready</span>
          <Button size="md" onClick={onReload}>
            Reload
          </Button>
        </div>
      )}
    </header>
  )
}
