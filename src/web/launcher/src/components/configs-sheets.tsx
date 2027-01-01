import { cn } from "cn"
import { PencilIcon, PlusIcon } from "lucide-react"
import { useState } from "react"
import type { ReactNode } from "react"

import { PopUp } from "@/components/configs-parts"
import {
  capsuleInput,
  dialogPanel,
  dialogText,
  dialogTitle,
  sheetButton,
  sheetHead,
  sheetPanel,
  sheetProminent,
  sheetSymbol,
} from "@/components/controls"
import { Group, Row } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { Dialog, DialogClose, DialogContent, DialogDescription, DialogTitle } from "@/components/ui/dialog"
import { Input } from "@/components/ui/input"
import { profileNameProblem } from "@/core/profile-names"
import type { ConfigProfileListing } from "@/core/profile-store"

/* The two sheets that name a loadout. Making one can start from the game's defaults or from another loadout. */

const defaults = "default"

function NameSheet({
  title,
  detail,
  icon,
  action,
  start,
  taken,
  children,
  onDone,
  onClose,
}: {
  title: string
  detail: string
  icon: ReactNode
  action: string
  start: string
  taken: ReadonlyArray<string>
  children?: ReactNode
  onDone: (name: string) => void
  onClose: () => void
}) {
  const [name, setName] = useState(start)
  const problem = profileNameProblem(name, taken)
  const wrong = problem !== null && name.trim() !== ""
  return (
    <Dialog
      open
      onOpenChange={(open) => {
        if (!open) {
          onClose()
        }
      }}
    >
      <DialogContent
        showCloseButton={false}
        className={cn(
          dialogPanel,
          sheetPanel,
          "dialog-content:inset-bs-19 w-115 translate-y-0 short-window:dialog-content:inset-bs-4"
        )}
      >
        <form
          className="flex flex-col gap-4"
          onSubmit={(event) => {
            event.preventDefault()
            if (problem === null) {
              onDone(name)
            }
          }}
        >
          <div className={sheetHead}>
            <span aria-hidden className={sheetSymbol}>
              {icon}
            </span>
            <div className="flex min-w-0 flex-col gap-1">
              <DialogTitle className={cn(dialogTitle, "text-subhead font-panel wrap-anywhere")}>
                {title}
              </DialogTitle>
              <DialogDescription className={dialogText}>{detail}</DialogDescription>
            </div>
          </div>
          <Input
            autoFocus
            autoComplete="off"
            spellCheck={false}
            className={cn(capsuleInput, wrong && "border-negative")}
            aria-label="Loadout name"
            aria-invalid={wrong || undefined}
            aria-describedby="loadout-name-note"
            placeholder="Name, for example Scrim"
            value={name}
            onFocus={(event) => event.target.select()}
            onChange={(event) => setName(event.target.value)}
          />
          {children}
          <div className="flex items-center justify-end gap-2 pbs-0.5">
            <span
              id="loadout-name-note"
              role="status"
              className={cn("t-help me-auto wrap-anywhere", wrong && "text-negative")}
            >
              {problem}
            </span>
            <DialogClose render={<Button size="md" className={sheetButton} />}>Cancel</DialogClose>
            <Button
              size="md"
              type="submit"
              variant="prominent"
              className={sheetProminent}
              disabled={problem !== null || name === start}
            >
              {action}
            </Button>
          </div>
        </form>
      </DialogContent>
    </Dialog>
  )
}

export function NewLoadoutSheet({
  loadouts,
  onCreate,
  onClose,
}: {
  loadouts: ReadonlyArray<ConfigProfileListing>
  onCreate: (name: string, from: string | null) => void
  onClose: () => void
}) {
  const [from, setFrom] = useState(defaults)
  const copies = loadouts
    .filter(({ problem }) => problem === null)
    .map(({ id, displayName }) => ({ value: `copy:${id}`, label: displayName }))
  return (
    <NameSheet
      title="New loadout"
      detail={`A loadout is its own Call of Duty 2 player profile. ${
        loadouts.length === 0
          ? "Your first one is used for your next game right away."
          : "It isn’t used for your next game until you choose it."
      }`}
      icon={<PlusIcon />}
      action="Create Loadout"
      start=""
      taken={loadouts.map(({ displayName }) => displayName)}
      onDone={(name) => onCreate(name, from === defaults ? null : from.slice("copy:".length))}
      onClose={onClose}
    >
      <Group inGlass>
        <Row tight className="min-h-11" title="Start from">
          <PopUp
            label="Start from"
            value={from}
            options={[{ value: defaults, label: "The game’s defaults" }, ...copies]}
            onPick={setFrom}
          />
        </Row>
      </Group>
    </NameSheet>
  )
}

export function RenameLoadoutSheet({
  loadout,
  loadouts,
  onRename,
  onClose,
}: {
  loadout: { readonly id: string; readonly displayName: string }
  loadouts: ReadonlyArray<ConfigProfileListing>
  onRename: (name: string) => void
  onClose: () => void
}) {
  return (
    <NameSheet
      title={`Rename “${loadout.displayName}”`}
      detail={`The new name shows in CoD2 Unbound. The game’s own profile menu keeps showing the first name, ${loadout.id}.`}
      icon={<PencilIcon />}
      action="Rename"
      start={loadout.displayName}
      taken={loadouts.filter(({ id }) => id !== loadout.id).map(({ displayName }) => displayName)}
      onDone={onRename}
      onClose={onClose}
    />
  )
}
