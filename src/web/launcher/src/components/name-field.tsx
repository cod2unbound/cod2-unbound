import { cn } from "cn"
import { useRef, useState } from "react"

import type { Launcher } from "@/app-state"
import { fieldInput } from "@/components/controls"
import { GameName } from "@/components/parts"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuGroup,
  DropdownMenuItem,
  DropdownMenuLabel,
  DropdownMenuShortcut,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import { Input } from "@/components/ui/input"
import { colourRuns } from "@/lib/names"
import { useStore } from "@/lib/use-store"
import { savingWords } from "@/lib/storage-words.ts"

const longest = 31

/* The one player name of the page, for Settings and the player card. It is saved when the field is left, on Return, and
   when a colour is added. */
export function usePlayerName({ settings }: Launcher) {
  const saved = useStore(settings, () => settings.preferences.name)
  const [draft, setDraft] = useState({ saved, name: saved, problem: "" })
  const { name, problem } = draft
  if (draft.saved !== saved) {
    setDraft({ saved, name: saved, problem: "" })
  }
  const attempt = useRef(0)
  const setName = (next: string) => {
    attempt.current++
    setDraft({ saved, name: next, problem: "" })
  }
  const save = (next: string) => {
    const request = ++attempt.current
    if (next.trim() === settings.preferences.name) {
      setName(next.trim())
      return true
    }
    try {
      settings.save({ ...settings.preferences, name: next.trim() })
      setName(next.trim())
      return true
    } catch (error) {
      void savingWords(error, "Couldn’t save your name.").then((message) => {
        if (request === attempt.current && saved === settings.preferences.name) {
          setDraft({ saved, name: next, problem: message })
        }
      })
      return false
    }
  }
  return {
    name,
    problem,
    setName,
    save: () => save(name),
    addColour(code: string) {
      const next = (name + code).slice(0, longest)
      setName(next)
      save(next)
    },
  }
}
export type PlayerName = ReturnType<typeof usePlayerName>

export function NameInput({ player, className }: { player: PlayerName; className?: string }) {
  return (
    <Input
      className={cn(fieldInput, className)}
      value={player.name}
      maxLength={longest}
      autoComplete="off"
      placeholder="Use game profile"
      aria-label="In-game name"
      aria-invalid={player.problem !== "" || undefined}
      onChange={(event) => player.setName(event.target.value)}
      onBlur={player.save}
      onKeyDown={(event) => {
        if (event.key === "Enter") {
          player.save()
        }
      }}
    />
  )
}

/** "Shows as Morrow. Add colours…", or what a blank name means. */
export function NameShown({ player }: { player: PlayerName }) {
  const name = player.name.trim()
  if (name === "") {
    return <>Blank uses the name in your game profile.</>
  }
  return (
    <>
      Shows as <GameName runs={colourRuns(name)} className="font-semibold text-foreground" />.{" "}
      <AddColours onAdd={(code) => player.addColour(code)} />
    </>
  )
}

const gameColours = [
  ["1", "Red", "bg-game-red"],
  ["2", "Green", "bg-game-green"],
  ["3", "Yellow", "bg-game-yellow"],
  ["4", "Blue", "bg-game-blue"],
  ["5", "Cyan", "bg-game-cyan"],
  ["6", "Pink", "bg-game-violet"],
  ["7", "White, back to normal", "bg-heading"],
] as const

/* The game's colour codes as a menu: each one adds its code to the end of the name, so the colour starts there. */
function AddColours({ onAdd }: { onAdd: (code: string) => void }) {
  return (
    <DropdownMenu>
      <DropdownMenuTrigger className="cursor-pointer text-link outline-none hover:underline focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-ring/75">
        Add colours…
      </DropdownMenuTrigger>
      <DropdownMenuContent className="min-w-57.5">
        <DropdownMenuGroup>
          <DropdownMenuLabel>Colour from here on</DropdownMenuLabel>
          {gameColours.map(([code, label, swatch]) => (
            <DropdownMenuItem key={code} onClick={() => onAdd("^" + code)}>
              <i aria-hidden className={cn("block size-3 rounded-full", swatch)} />
              {label}
              <DropdownMenuShortcut className="font-mono">^{code}</DropdownMenuShortcut>
            </DropdownMenuItem>
          ))}
        </DropdownMenuGroup>
      </DropdownMenuContent>
    </DropdownMenu>
  )
}
