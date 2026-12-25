import { cn } from "cn"
import { PencilIcon, TriangleAlertIcon } from "lucide-react"
import { useEffect, useState } from "react"

import { capsuleInput, dialogPanel } from "@/components/controls"
import { usePicture } from "@/components/library-parts"
import { Status } from "@/components/parts"
import { Sheet, SheetButton } from "@/components/sheet"
import { Button } from "@/components/ui/button"
import { Dialog, DialogClose, DialogContent, DialogDescription, DialogTitle } from "@/components/ui/dialog"
import { Input } from "@/components/ui/input"
import { stamp } from "@/lib/library"
import type { LibraryItem } from "@/lib/library"

/* A recording's new name, and a screenshot in full size. */

export function RenameSheet({ item, onRename, onClose }: {
  item: LibraryItem
  /** Answers why the recording can't have the name. Null closes the sheet. */
  onRename: (typed: string) => Promise<string | null>
  onClose: () => void
}) {
  const start = item.name.replace(/\.[^.]*$/, "")
  const [name, setName] = useState(start)
  const [problem, setProblem] = useState<string | null>(null)
  const [busy, setBusy] = useState(false)
  const rename = async () => {
    setBusy(true)
    const refused = await onRename(name)
    setBusy(false)
    if (refused === null) onClose()
    else setProblem(refused)
  }
  return (
    <Sheet open onClose={onClose} icon={<PencilIcon aria-hidden />} title="Rename recording" text="Choose a name you’ll recognize in your library." className="w-115">
      <form
        className="flex flex-col gap-4"
        onSubmit={event => {
          event.preventDefault()
          if (!busy && name.trim() !== "") void rename()
        }}
      >
        <div className="flex flex-col gap-2">
          <Input
            autoFocus
            autoComplete="off"
            spellCheck={false}
            className={cn(capsuleInput, "font-mono text-intro font-bold", problem !== null && "border-negative")}
            aria-label="Recording name"
            aria-invalid={problem !== null || undefined}
            aria-describedby="recording-name-note"
            value={name}
            onFocus={event => event.target.select()}
            onChange={event => {
              setName(event.target.value)
              setProblem(null)
            }}
          />
          <span id="recording-name-note" role="alert">
            {problem !== null && <Status tone="bad" icon={<TriangleAlertIcon aria-hidden />} className="ps-2 font-normal whitespace-normal">{problem}</Status>}
          </span>
        </div>
        <div className="flex items-center justify-end gap-2 pbs-0.5">
          <SheetButton onClick={onClose}>Cancel</SheetButton>
          <SheetButton type="submit" variant="prominent" disabled={busy || name.trim() === ""}>Rename</SheetButton>
        </div>
      </form>
    </Sheet>
  )
}

export function ScreenshotSheet({ shot, title, onCopy, onSave, onDelete, onStep, onClose }: {
  shot: LibraryItem
  title: string
  onCopy: () => Promise<boolean>
  onSave: () => void
  onDelete: () => void
  onStep: (step: number) => void
  onClose: () => void
}) {
  const url = usePicture(shot.file)
  const [size, setSize] = useState<string | null>(null)
  const [copied, setCopied] = useState(false)
  useEffect(() => {
    setSize(null)
    setCopied(false)
  }, [shot])
  const date = stamp(shot.file.lastModified)
  return (
    <Dialog open onOpenChange={open => { if (!open) onClose() }}>
      <DialogContent
        showCloseButton={false}
        className={cn(dialogPanel, "glass bg-glass sheet-top flex w-260 max-w-dialog sm:max-w-dialog translate-y-0 flex-col gap-3 rounded-(--radius-window) p-3")}
        onKeyDown={event => {
          const step = { ArrowLeft: -1, ArrowRight: 1 }[event.key]
          if (step !== undefined) onStep(step)
        }}
      >
        <span className="flex h-160 min-h-0 shrink items-center justify-center overflow-hidden rounded-crate bg-crate">
          {url !== null && (
            <img
              src={url}
              alt={`Screenshot, ${title}, ${date}`}
              className="size-full object-contain"
              onLoad={({ currentTarget: { naturalWidth, naturalHeight } }) => setSize(`${naturalWidth} by ${naturalHeight}`)}
            />
          )}
        </span>
        <div className="flex shrink-0 items-center gap-2 ps-2 pe-1 pbe-0.5">
          <span className="flex min-w-0 flex-1 flex-col gap-0.5">
            <DialogTitle className="m-0 truncate text-sm leading-parent font-semibold text-heading"><bdi>{title}</bdi></DialogTitle>
            <DialogDescription className="m-0 text-xs leading-help text-muted-foreground tabular-nums">{[date, size].filter(Boolean).join(" · ")}</DialogDescription>
          </span>
          <Button size="md" disabled={size === null} onClick={() => void onCopy().then(setCopied)}>{copied ? "Copied" : "Copy Image"}</Button>
          <Button size="md" onClick={onSave}>Save to Computer…</Button>
          <Button size="md" onClick={onDelete}>Delete…</Button>
          <DialogClose render={<Button size="md" variant="prominent" />}>Done</DialogClose>
        </div>
      </DialogContent>
    </Dialog>
  )
}
