import type { LucideIcon } from "lucide-react"
import { cn } from "cn"
import {
  CircleQuestionMarkIcon,
  FilmIcon,
  HouseIcon,
  LayersIcon,
  RadioIcon,
  RefreshCwIcon,
  SearchIcon,
  SettingsIcon,
} from "lucide-react"

import type { SheetName } from "@/app-state"
import { useConfirm } from "@/components/confirm"
import type { Ask } from "@/components/confirm"
import { Button, buttonVariants } from "@/components/ui/button"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuItem,
  DropdownMenuSeparator,
  DropdownMenuShortcut,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import { pageLabels, pages } from "@/lib/pages.ts"
import type { PageName } from "@/lib/pages.ts"
import { helpAddress, openSite, releaseNotesAddress } from "@/lib/sites.ts"

const icons = {
  home: HouseIcon,
  servers: RadioIcon,
  library: FilmIcon,
  configs: LayersIcon,
} satisfies Record<PageName, LucideIcon>

/* The bar on every page: the logo at the left, one centred switch with everything a player can go to, and at the right
   the line about a newer version, Jump to and Help. Settings opens over the page and is marked while it is open. In a
   narrower window the words of the newer version go, then the word mark, then its button leaves only its symbol, so
   nothing ever lies over the names. */
export function TopBar({
  current,
  newer,
  onSettings,
  onSheet,
  onReload,
  reloadAsk,
}: {
  current: PageName | "settings"
  newer: boolean
  onSettings: () => void
  onSheet: (sheet: SheetName) => void
  onReload: () => void
  /** What a reload would end, asked about first. */
  reloadAsk?: Ask | null
}) {
  const confirm = useConfirm()
  const item =
    "flex h-9 items-center gap-2 rounded-capsule px-4.5 text-control font-semibold text-muted-foreground no-underline outline-none hover:text-heading focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-1 focus-visible:outline-ring/75 aria-[current=page]:bg-button-hover aria-[current=page]:text-heading aria-[current=page]:shadow-highlight aria-pressed:bg-button-hover aria-pressed:text-heading max-xl:px-3.25 [&_svg]:size-4"
  return (
    <header className="relative z-10 flex h-21 items-center gap-3 pe-6 ps-8 max-xl:ps-6">
      <a href="#home" aria-label="CoD2 Unbound, Home" className="flex items-center gap-3 pe-3 no-underline">
        <img src="mark.svg" width={40} height={40} alt="" className="block" />
        <img src="wordmark.svg" alt="" className="block h-4.25 max-xl:hidden in-data-[theme=light]:hidden" />
        <img src="wordmark-ink.svg" alt="" className="hidden h-4.25 xl:in-data-[theme=light]:block" />
      </a>
      <nav
        aria-label="Pages"
        className="glass absolute inset-bs-5 inset-s-1/2 flex h-11 -translate-x-1/2 items-center gap-0.5 rounded-capsule px-1"
      >
        {pages.map((page) => {
          const Icon = icons[page]
          return (
            <a
              key={page}
              href={`#${page}`}
              className={item}
              aria-current={current === page ? "page" : undefined}
            >
              <Icon aria-hidden />
              {pageLabels[page]}
            </a>
          )
        })}
        <button
          type="button"
          className={cn(item, "cursor-pointer")}
          aria-haspopup="dialog"
          aria-pressed={current === "settings"}
          onClick={onSettings}
        >
          <SettingsIcon aria-hidden />
          Settings
        </button>
      </nav>
      <div className="flex-1" />
      {newer && (
        <div
          role="status"
          className="glass flex h-11 max-lg:hidden items-center gap-3 rounded-capsule pe-1 ps-4 max-news:gap-2 max-news:ps-3"
        >
          <RefreshCwIcon aria-hidden className="size-4 text-brand" />
          <span className="text-control max-news:sr-only">A new version is ready</span>
          <Button
            size="md"
            onClick={() => {
              if (!reloadAsk) {
                onReload()
                return
              }
              void confirm(reloadAsk).then((accepted) => {
                if (accepted) {
                  onReload()
                }
              })
            }}
          >
            Reload
          </Button>
        </div>
      )}
      <div
        role="group"
        aria-label="Search and help"
        className="glass flex h-11 items-center gap-0.5 rounded-capsule px-1"
      >
        {newer && (
          <Button
            variant="icon"
            size="icon"
            aria-label="A new version is ready. Reload"
            title="A new version is ready. Reload"
            className="text-brand lg:hidden"
            onClick={onReload}
          >
            <RefreshCwIcon aria-hidden className="size-4.25" />
          </Button>
        )}
        <Button
          variant="icon"
          size="icon"
          aria-haspopup="dialog"
          aria-label="Jump to a page, a server, a loadout or a setting"
          onClick={() => onSheet("jump")}
        >
          <SearchIcon aria-hidden className="size-4.25" />
        </Button>
        <DropdownMenu>
          <DropdownMenuTrigger
            aria-label="Help"
            className={cn(
              buttonVariants({ variant: "icon", size: "icon" }),
              "data-popup-open:bg-button-hover data-popup-open:text-heading"
            )}
          >
            <CircleQuestionMarkIcon aria-hidden className="size-4.5" />
          </DropdownMenuTrigger>
          <DropdownMenuContent align="end" className="w-65" aria-label="Help">
            <DropdownMenuItem onClick={() => openSite(helpAddress)}>CoD2 Unbound Help</DropdownMenuItem>
            <DropdownMenuItem onClick={() => onSheet("shortcuts")}>
              Keyboard Shortcuts<DropdownMenuShortcut>?</DropdownMenuShortcut>
            </DropdownMenuItem>
            <DropdownMenuSeparator />
            <DropdownMenuItem onClick={() => openSite(releaseNotesAddress)}>Release Notes</DropdownMenuItem>
            <DropdownMenuItem onClick={() => onSheet("report")}>Report a Problem…</DropdownMenuItem>
          </DropdownMenuContent>
        </DropdownMenu>
      </div>
    </header>
  )
}
