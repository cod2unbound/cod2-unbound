import { cn } from "cn"
import { SearchIcon } from "lucide-react"
import { useEffect, useId, useRef, useState } from "react"

import { shownValue } from "@/components/configs-controls"
import { groupIcon } from "@/components/configs-groups"
import { KeyCap } from "@/components/configs-parts"
import { dialogPanel } from "@/components/controls"
import { Button } from "@/components/ui/button"
import { Dialog, DialogClose, DialogContent, DialogTitle } from "@/components/ui/dialog"
import type { ConfigCatalog } from "@/core/config-catalog"
import type { ConfigSettingSpec } from "@/core/config-values"
import type { ConfigProfileRead } from "@/core/profile"
import type { ConfigSettingsList } from "@/core/settings-list"
import { settingState } from "@/lib/configs-settings"

/* Jump to any setting: type a part of its name, choose with the arrow keys, and Expert opens at it. */

export function Jump({
  list,
  catalog,
  current,
  onPick,
  onClose,
}: {
  list: ConfigSettingsList
  catalog: ConfigCatalog
  current: ConfigProfileRead
  onPick: (spec: ConfigSettingSpec) => void
  onClose: () => void
}) {
  const id = useId()
  const [query, setQuery] = useState("")
  const [at, setAt] = useState(0)
  const chosen = useRef<HTMLDivElement>(null)
  const results = list.search(query)
  const option = (index: number) => `${id}-${index}`
  useEffect(() => {
    void chosen.current?.scrollIntoView({ block: "nearest" })
  }, [at])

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
          "glass dialog-content:inset-bs-30 flex max-h-3/4 w-160 translate-y-0 flex-col gap-0 rounded-panel bg-glass-solid p-2 short-window:dialog-content:inset-bs-4"
        )}
      >
        <DialogTitle className="sr-only">Jump to any setting</DialogTitle>
        <div className="flex h-12 shrink-0 items-center gap-3 border-be border-separator px-3 pbe-1">
          <SearchIcon aria-hidden className="size-4.5 text-muted-foreground" />
          <input
            autoFocus
            role="combobox"
            aria-expanded={results.length > 0}
            aria-controls={`${id}-list`}
            aria-activedescendant={results.length > 0 ? option(at) : undefined}
            aria-label="Setting or console name"
            placeholder="Setting or console name"
            autoComplete="off"
            spellCheck={false}
            value={query}
            onChange={(event) => {
              setQuery(event.target.value)
              setAt(0)
            }}
            onKeyDown={(event) => {
              const step = event.key === "ArrowDown" ? 1 : event.key === "ArrowUp" ? -1 : 0
              if (step !== 0 && results.length > 0) {
                event.preventDefault()
                setAt((at + step + results.length) % results.length)
              }
              const spec = results[at]
              if (event.key === "Enter" && spec) {
                onPick(spec)
              }
            }}
            className="min-w-0 flex-1 border-0 bg-transparent p-0 text-subhead text-foreground outline-none placeholder:text-tertiary"
          />
          <KeyCap>esc</KeyCap>
        </div>
        <div
          id={`${id}-list`}
          role="listbox"
          aria-label="Matching settings"
          className="flex min-h-0 flex-1 flex-col gap-1 overflow-y-auto py-1.5"
        >
          {results.map((spec, index) => {
            const Icon = groupIcon(spec.setting.group)
            const group = catalog.data.groups.find((known) => known.id === spec.setting.group)?.title
            return (
              <div
                key={spec.setting.name}
                ref={index === at ? chosen : undefined}
                id={option(index)}
                role="option"
                aria-selected={index === at}
                onClick={() => onPick(spec)}
                onPointerMove={() => setAt(index)}
                className="flex min-h-10 shrink-0 cursor-pointer items-center gap-3 rounded-well border border-transparent px-3 text-control aria-selected:border-selection-stroke aria-selected:bg-selection aria-selected:row-tones"
              >
                <Icon aria-hidden className="size-4.25 shrink-0 text-chip-icon" />
                <span className="truncate font-semibold">{spec.setting.title}</span>
                <span className="truncate font-mono text-xs text-tertiary">{spec.setting.name}</span>
                <span className="ms-auto max-w-60 shrink-0 truncate ps-3 text-xs text-muted-foreground tabular-nums">
                  {group} · {shownValue(spec, settingState(spec, current).value)}
                </span>
              </div>
            )
          })}
          {results.length === 0 && (
            <p role="status" className="t-sub m-0 p-3">
              No setting matches. Try a word like “jump”, “turn” or “sound”.
            </p>
          )}
        </div>
        <div className="t-help flex shrink-0 items-center gap-3 border-bs border-separator ps-3 pe-1.5 pbs-2.5 pbe-1">
          <span className="flex items-center gap-1">
            <KeyCap>↑</KeyCap>
            <KeyCap>↓</KeyCap>to move
          </span>
          <span className="flex items-center gap-1">
            <KeyCap>↩</KeyCap>to jump
          </span>
          <span className="flex-1" />
          <DialogClose render={<Button />}>Close</DialogClose>
        </div>
      </DialogContent>
    </Dialog>
  )
}
