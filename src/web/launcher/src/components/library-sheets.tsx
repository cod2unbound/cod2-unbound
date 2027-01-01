import { cn } from "cn"
import { FileTextIcon, PencilIcon, TriangleAlertIcon } from "lucide-react"
import { useState } from "react"

import { Switch } from "@/components/ui/switch"
import { capsuleInput, dialogPanel, switchLook } from "@/components/controls"
import { Segments } from "@/components/configs-parts"
import { FileName, usePicture } from "@/components/library-parts"
import { Group, Row, Status } from "@/components/parts"
import { Sheet, SheetButton } from "@/components/sheet"
import { Button } from "@/components/ui/button"
import { Dialog, DialogClose, DialogContent, DialogDescription, DialogTitle } from "@/components/ui/dialog"
import { Input } from "@/components/ui/input"
import { exportName, exportWords } from "@/core/recording-export"
import type { ExportKind } from "@/core/recording-export"
import { cleanName } from "@/core/recording-text"
import { stamp } from "@/lib/library"
import type { LibraryItem } from "@/lib/library"
import { saveToComputer } from "@/lib/save-files"

/* A recording's new name, its statistics as a file, and a screenshot in full size. */

export function RenameSheet({
  item,
  onRename,
  onClose,
}: {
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
    if (refused === null) {
      onClose()
    } else {
      setProblem(refused)
    }
  }
  return (
    <Sheet
      open
      onClose={onClose}
      icon={<PencilIcon aria-hidden />}
      title="Rename recording"
      text="Choose a name you’ll recognize in your library."
      className="w-115"
    >
      <form
        className="flex flex-col gap-4"
        onSubmit={(event) => {
          event.preventDefault()
          if (!busy && name.trim() !== "") {
            void rename()
          }
        }}
      >
        <div className="flex flex-col gap-2">
          <Input
            autoFocus
            autoComplete="off"
            spellCheck={false}
            className={cn(
              capsuleInput,
              "font-mono text-intro font-bold",
              problem !== null && "border-negative"
            )}
            aria-label="Recording name"
            aria-invalid={problem !== null || undefined}
            aria-describedby="recording-name-note"
            value={name}
            onFocus={(event) => event.target.select()}
            onChange={(event) => {
              setName(event.target.value)
              setProblem(null)
            }}
          />
          <span id="recording-name-note" role="alert">
            {problem !== null && (
              <Status
                tone="bad"
                icon={<TriangleAlertIcon aria-hidden />}
                className="ps-2 font-normal whitespace-normal"
              >
                {problem}
              </Status>
            )}
          </span>
        </div>
        <div className="flex items-center justify-end gap-2 pbs-0.5">
          <SheetButton onClick={onClose}>Cancel</SheetButton>
          <SheetButton type="submit" variant="prominent" disabled={busy || name.trim() === ""}>
            Rename
          </SheetButton>
        </div>
      </form>
    </Sheet>
  )
}

export function StatisticsSheet({
  recording,
  title,
  saved,
  onClose,
}: {
  /** The name of the recording's file. */
  recording: string
  /** “Toujane · Search & Destroy” */
  title: string
  saved: (kind: ExportKind, includeChat?: boolean) => string
  onClose: () => void
}) {
  const [kind, setKind] = useState<ExportKind>("table")
  const [chat, setChat] = useState(false)
  const name = exportName(recording, kind)
  const save = () => {
    saveToComputer(
      new Blob([saved(kind, chat)], { type: kind === "table" ? "text/csv" : "application/json" }),
      name
    )
    onClose()
  }
  return (
    <Sheet
      open
      onClose={onClose}
      icon={<FileTextIcon aria-hidden />}
      title={exportWords.title}
      text={exportWords.message(title)}
      className="w-130"
      footer={
        <>
          <SheetButton onClick={onClose}>Cancel</SheetButton>
          <SheetButton variant="prominent" onClick={save}>
            Save…
          </SheetButton>
        </>
      }
    >
      <Group inGlass className="shrink-0">
        <Row tight title="Kind of file" detail={exportWords.detail[kind]}>
          <Segments
            label="Kind of file"
            value={kind}
            options={[
              { value: "table", label: "Table" },
              { value: "json", label: "JSON" },
            ]}
            onPick={setKind}
          />
        </Row>
        {kind === "json" && (
          <Row tight title="Include recorded chat">
            <Switch
              className={switchLook}
              aria-label="Include recorded chat"
              checked={chat}
              onCheckedChange={setChat}
            />
          </Row>
        )}
        <Row
          tight
          title="Name"
          detail={
            <span className="wrap-anywhere">
              <FileName>{cleanName(name, 200)}</FileName>
            </span>
          }
        />
      </Group>
      <p className="m-0 px-1 t-help">{exportWords.note}</p>
    </Sheet>
  )
}

export function ScreenshotSheet({
  shot,
  title,
  onCopy,
  onSave,
  onDelete,
  onStep,
  onClose,
}: {
  shot: LibraryItem
  title: string
  onCopy: () => Promise<boolean>
  onSave: () => void
  onDelete: () => void
  onStep: (step: number) => void
  onClose: () => void
}) {
  const picture = usePicture(shot.file)
  const [dimensions, setDimensions] = useState<{ file: File; size: string } | null>(null)
  const size = dimensions?.file === shot.file ? dimensions.size : null
  const [copied, setCopied] = useState<File | null>(null)
  const date = stamp(shot.file.lastModified)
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
          "sheet-top flex w-260 translate-y-0 flex-col gap-3 rounded-(--radius-window) glass bg-glass p-3 max-w-dialog sm:max-w-dialog"
        )}
        onKeyDown={(event) => {
          const step = { ArrowLeft: -1, ArrowRight: 1 }[event.key]
          if (step !== undefined) {
            onStep(step)
          }
        }}
      >
        <span className="flex h-160 min-h-0 shrink items-center justify-center overflow-hidden rounded-crate bg-crate">
          <img
            ref={picture}
            alt={`Screenshot, ${title}, ${date}`}
            className="size-full object-contain"
            onLoad={({ currentTarget: { naturalWidth, naturalHeight } }) =>
              setDimensions({ file: shot.file, size: `${naturalWidth} by ${naturalHeight}` })
            }
          />
        </span>
        <div className="flex shrink-0 items-center gap-2 ps-2 pe-1 pbe-0.5">
          <span className="flex min-w-0 flex-1 flex-col gap-0.5">
            <DialogTitle className="m-0 truncate text-sm leading-parent font-semibold text-heading">
              <bdi>{title}</bdi>
            </DialogTitle>
            <DialogDescription className="m-0 text-xs leading-help text-muted-foreground tabular-nums">
              {[date, size].filter(Boolean).join(" · ")}
            </DialogDescription>
          </span>
          <Button
            size="md"
            disabled={size === null}
            onClick={() => void onCopy().then((ok) => setCopied(ok ? shot.file : null))}
          >
            {copied === shot.file ? "Copied" : "Copy Image"}
          </Button>
          <Button size="md" onClick={onSave}>
            Save to Computer…
          </Button>
          <Button size="md" onClick={onDelete}>
            Delete…
          </Button>
          <DialogClose render={<Button size="md" variant="prominent" />}>Done</DialogClose>
        </div>
      </DialogContent>
    </Dialog>
  )
}
