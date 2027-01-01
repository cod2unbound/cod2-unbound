import { ChevronRightIcon, UsersIcon } from "lucide-react"
import { useEffect, useState } from "react"

import { Group } from "@/components/parts"
import { Sheet, SheetButton } from "@/components/sheet"
import { Badge } from "@/components/ui/badge"
import type { Acknowledgement } from "@/lib/acknowledgements.ts"
import { copyText } from "@/lib/copy.ts"
import { loadPart } from "@/lib/load-part.ts"

/* Settings › About › Acknowledgements. The texts are long, so they load when this opens. */
export function AcknowledgementsSheet({ onClose, overDialog }: { onClose: () => void; overDialog: boolean }) {
  const [list, setList] = useState<{
    readonly all: ReadonlyArray<Acknowledgement>
    readonly text: () => string
  } | null>(null)
  const [failed, setFailed] = useState(false)
  const [open, setOpen] = useState<Acknowledgement | null>(null)
  const [copied, setCopied] = useState("")
  useEffect(() => {
    loadPart(() => import("@/lib/acknowledgements.ts")).then(
      ({ acknowledgements, acknowledgementsText }) =>
        setList({ all: acknowledgements, text: acknowledgementsText }),
      () => setFailed(true)
    )
  }, [])
  if (open) {
    return (
      <Sheet
        open
        overDialog={overDialog}
        onClose={() => setOpen(null)}
        icon={<UsersIcon aria-hidden />}
        title={open.name}
        text={`${open.author} · ${open.licence}. ${open.role}`}
        footer={
          <>
            <SheetButton className="me-auto" onClick={() => setOpen(null)}>
              Back
            </SheetButton>
            <SheetButton variant="prominent" onClick={onClose}>
              Done
            </SheetButton>
          </>
        }
      >
        <pre
          tabIndex={0}
          aria-label={`The licence of ${open.name}`}
          className="m-0 max-h-95 overflow-y-auto rounded-well border border-input bg-muted px-3.5 py-3 font-mono text-caption leading-relaxed whitespace-pre-wrap select-text"
        >
          {open.text.trim()}
        </pre>
      </Sheet>
    )
  }
  return (
    <Sheet
      open
      overDialog={overDialog}
      onClose={onClose}
      icon={<UsersIcon aria-hidden />}
      title="Acknowledgements"
      text={
        failed
          ? "The list couldn’t be loaded. Check your connection and try again."
          : "CoD2 Unbound stands on other people’s work. Select one to read its licence."
      }
      footer={
        <>
          <span className="t-help me-auto">Made when this page was built.</span>
          <SheetButton
            disabled={list === null}
            onClick={() => {
              if (list) {
                void copyText(list.text()).then((ok) => setCopied(ok ? "Copied" : "Couldn’t Copy"))
              }
            }}
          >
            {copied || "Copy All"}
          </SheetButton>
          <SheetButton variant="prominent" onClick={onClose}>
            Done
          </SheetButton>
        </>
      }
    >
      <Group inGlass className="max-h-95 overflow-y-auto">
        {list?.all.map((item) => (
          <button
            key={item.name}
            type="button"
            onClick={() => setOpen(item)}
            className="flex min-h-10 w-full cursor-pointer items-center gap-3.5 px-4 py-2 text-start outline-none hover:bg-hover focus-visible:bg-hover"
          >
            <span className="flex-1 text-sm font-semibold">{item.name}</span>
            <span className="t-help">{item.author}</span>
            <Badge>{item.licence}</Badge>
            <ChevronRightIcon aria-hidden className="size-3 text-tertiary" />
          </button>
        ))}
      </Group>
    </Sheet>
  )
}
