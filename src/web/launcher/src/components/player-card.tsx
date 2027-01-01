import { Popover } from "@base-ui/react/popover"
import { cn } from "cn"
import { ChevronDownIcon } from "lucide-react"

import type { Launcher } from "@/app-state"
import { NameInput, NameShown, usePlayerName } from "@/components/name-field"
import { GameName, Group, Row, Status } from "@/components/parts"
import { Button, buttonVariants } from "@/components/ui/button"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuRadioGroup,
  DropdownMenuRadioItem,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import { keyLooksRight } from "@/lib/key-words.ts"
import { colourRuns, plainName } from "@/lib/names"
import { useStore } from "@/lib/use-store"

/* The player card, opened from the name on Home: the name, the CD key and the loadout for the next game. */
export function PlayerCard({
  launcher,
  name,
  className,
}: {
  launcher: Launcher
  name: string
  className: string
}) {
  return (
    <Popover.Root>
      <Popover.Trigger
        className={cn(className, "ps-2.5")}
        aria-label={`You play as ${name ? plainName(name) : "your game profile’s name"}. Open your player card`}
      >
        <TagMark />
        <GameName runs={colourRuns(name || "Game profile")} className="font-semibold" />
      </Popover.Trigger>
      <Popover.Portal>
        <Popover.Positioner className="isolate z-50 outline-none" align="start" sideOffset={6}>
          <Popover.Popup
            aria-label="Player card"
            className="glass flex w-107.5 max-w-(--available-width) flex-col gap-3.5 rounded-panel p-4.5 text-interface outline-none data-open:animate-in data-open:fade-in-0 data-closed:animate-out data-closed:fade-out-0"
          >
            <CardBody launcher={launcher} />
          </Popover.Popup>
        </Popover.Positioner>
      </Popover.Portal>
    </Popover.Root>
  )
}

function CardBody({ launcher }: { launcher: Launcher }) {
  const player = usePlayerName(launcher)
  const { lastFour } = useStore(launcher.playerKey)
  const { loadouts } = useStore(launcher.page)
  const inUse = loadouts.find((loadout) => loadout.inUse)
  return (
    <>
      <div className="flex items-start gap-4">
        <NameTag name={player.name} />
        <div className="flex min-w-0 flex-1 flex-col gap-2">
          <span className="eyebrow text-xs tracking-notice">Player</span>
          <span className="t-help">Name other players see</span>
          <NameInput player={player} />
          <span className="t-help">
            <NameShown player={player} />
          </span>
          {player.problem && (
            <span role="alert" className="t-help text-negative">
              {player.problem}
            </span>
          )}
        </div>
      </div>
      <Group inGlass>
        <Row
          tight
          title="CD key"
          detail={
            lastFour === ""
              ? "No key in this browser. You’re asked for it when you join a server."
              : "Kept encrypted in this browser."
          }
        >
          {lastFour && <Status>{keyLooksRight}</Status>}
          <Button onClick={() => launcher.page.set({ sheet: "key" })}>
            {lastFour === "" ? "Add…" : "Replace…"}
          </Button>
        </Row>
        {loadouts.length > 0 && (
          <Row tight title="Loadout for your next game">
            <DropdownMenu>
              <DropdownMenuTrigger
                className={cn(buttonVariants(), "max-w-44 gap-2 pe-2.5")}
                aria-label={`Loadout for your next game, ${inUse?.name ?? "none chosen"}`}
              >
                <span className="truncate">{inUse?.name ?? "Choose"}</span>
                <ChevronDownIcon aria-hidden className="size-3 text-muted-foreground" />
              </DropdownMenuTrigger>
              <DropdownMenuContent align="end">
                <DropdownMenuRadioGroup
                  value={inUse?.id ?? ""}
                  onValueChange={(id) => void launcher.useLoadout(String(id))}
                >
                  {loadouts.map(({ id, name }) => (
                    <DropdownMenuRadioItem key={id} value={id} closeOnClick>
                      {name}
                    </DropdownMenuRadioItem>
                  ))}
                </DropdownMenuRadioGroup>
              </DropdownMenuContent>
            </DropdownMenu>
          </Row>
        )}
      </Group>
      <div className="flex items-center justify-between gap-3">
        <span className="t-help">The same name in every loadout.</span>
        <Popover.Close render={<Button variant="prominent" />}>Done</Popover.Close>
      </div>
    </>
  )
}

/* The small tag the boards draw in the name chip. */
function TagMark() {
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

/** The name on up to two lines of the tag, eight letters each, cut at a space when there is one. */
function tagLines(name: string): Array<string> {
  const words = (plainName(name) || "Player").toUpperCase().split(" ")
  const [first = "", ...rest] = words
  return [first, rest.join(" ")]
    .filter(Boolean)
    .map((line) => (line.length > 8 ? `${line.slice(0, 7)}…` : line))
}

function NameTag({ name }: { name: string }) {
  const lines = tagLines(name)
  return (
    <svg width="74" height="94" viewBox="0 0 74 94" aria-hidden className="shrink-0">
      <rect x="3" y="6" width="68" height="85" rx="15" fill="#b9b4a6" />
      <rect x="3.5" y="6.5" width="67" height="84" rx="14.5" fill="none" stroke="#fff" strokeOpacity="0.35" />
      <circle cx="37" cy="19" r="5.5" fill="#22251b" />
      {lines.map((line, index) => (
        <text
          key={index}
          x="37"
          y={(lines.length === 1 ? 55 : 48) + index * 14}
          textAnchor="middle"
          className="font-mono text-caption font-bold"
          fill="#3a382e"
        >
          {line}
        </text>
      ))}
      <text x="37" y="79" textAnchor="middle" className="font-mono text-tag" fill="#6f6b5e">
        COD2 · 1.3
      </text>
    </svg>
  )
}
