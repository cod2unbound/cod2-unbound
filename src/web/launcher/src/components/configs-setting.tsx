import { Popover } from "@base-ui/react/popover"
import { cn } from "cn"
import {
  CircleAlertIcon,
  LockIcon,
  LockOpenIcon,
  NotebookPenIcon,
  StickyNoteIcon,
  Undo2Icon,
} from "lucide-react"
import { useEffect, useRef, useState } from "react"

import { ExpertControl, shownValue } from "@/components/configs-controls"
import { Diamond } from "@/components/configs-parts"
import { Status } from "@/components/parts"
import { Badge } from "@/components/ui/badge"
import { Button } from "@/components/ui/button"
import type { ConfigDialect } from "@/core/config-document"
import type { ConfigSettingSpec } from "@/core/config-values"
import type { ConfigProfileRead } from "@/core/profile"
import type { Change, Comparison, RuleBook } from "@/lib/configs-settings"
import {
  keptValue,
  resetSetting,
  setLock,
  setNote,
  setSetting,
  settingState,
  theirs,
} from "@/lib/configs-settings"

/* One setting in Expert: its name and console name, the control, reset, lock and note, and under them what the rules,
   the compared loadout and the player's own note say. */

const action = "text-tertiary aria-pressed:text-brand disabled:opacity-30"

export function ExpertRow({
  spec,
  current,
  dialect,
  rules,
  compare,
  disabled,
  found,
  onChange,
}: {
  spec: ConfigSettingSpec
  current: Pick<ConfigProfileRead, "document" | "metadata">
  dialect: ConfigDialect
  rules: RuleBook | null
  compare: Comparison | null
  disabled: boolean
  found: boolean
  onChange: (change: Change) => void
}) {
  const row = useRef<HTMLDivElement>(null)
  const { setting } = spec
  const { title, name } = setting
  const state = settingState(spec, current)
  const rule = rules?.view(spec, state.raw) ?? null
  const other = compare && theirs(spec, state, compare)
  const kept = other === null ? null : keptValue(spec, current.metadata, dialect, rules)
  const reset = resetSetting(spec)
  const byServer = setting.variants[dialect]?.serverControlled === true

  useEffect(() => {
    if (!found) {
      return
    }
    row.current?.scrollIntoView({ block: "center" })
    row.current?.focus({ preventScroll: true })
  }, [found])

  return (
    <div
      ref={row}
      role="group"
      tabIndex={-1}
      aria-label={title}
      className={cn(
        "flex min-h-13 flex-wrap items-center gap-x-3.5 gap-y-2 py-2.25 ps-5 pe-4 -outline-offset-1 outline-selection-stroke",
        found && "bg-selection outline-1",
        rule?.issue && !found && "bg-negative/7"
      )}
    >
      <div className="flex min-w-40 flex-1 flex-col gap-0.75">
        <span className="flex items-center gap-2 text-sm">
          <span title={setting.summary}>{title}</span>
          {state.changed && !spec.launcherOwned && (
            <span
              role="img"
              aria-label="Changed from the game’s default"
              className="size-1.5 shrink-0 rounded-full bg-brand"
            />
          )}
          {state.locked && <LockIcon role="img" aria-label="Locked" className="size-3 shrink-0 text-brand" />}
        </span>
        <span className="font-mono text-xs wrap-anywhere text-tertiary select-text">{name}</span>
        {(rule || byServer) && (
          <span className="flex flex-wrap gap-1 pbs-0.5">
            {rule && (
              <Badge variant={rule.tone}>
                {rules?.title} · {rule.badge}
              </Badge>
            )}
            {byServer && !rule?.evaluation.serverOwned && <Badge>Servers can set this</Badge>}
          </span>
        )}
      </div>
      <div className="flex shrink-0 items-center gap-2">
        {spec.launcherOwned ? (
          <span className="text-control font-semibold">{shownValue(spec, state.value)}</span>
        ) : (
          <ExpertControl
            spec={spec}
            state={state}
            disabled={disabled}
            onSet={(value) => onChange(setSetting(spec, value))}
            theirs={other}
            theirName={compare?.name ?? ""}
            bad={rule?.issue !== undefined && rule.issue !== null}
            forbidden={(value) => (rules?.view(spec, value)?.issue ? `not allowed by ${rules.title}` : null)}
          />
        )}
      </div>
      <div className="flex shrink-0 items-center gap-1">
        <Button
          variant="icon"
          size="icon-sm"
          className={action}
          aria-label={
            spec.defaultText === null
              ? `${title} has no fixed default`
              : `Reset ${title} to the default, ${shownValue(spec, spec.defaultText)}`
          }
          title={
            spec.defaultText === null
              ? undefined
              : `Reset to the default, ${shownValue(spec, spec.defaultText)}`
          }
          disabled={disabled || !state.changed || spec.launcherOwned || reset === null}
          onClick={() => {
            if (reset) {
              onChange(reset)
            }
          }}
        >
          <Undo2Icon aria-hidden />
        </Button>
        <Button
          variant="icon"
          size="icon-sm"
          className={action}
          aria-label={`Lock ${title}`}
          title={
            state.locked
              ? "Locked. Imports and Check-up leave it as it is."
              : "Lock, so imports and Check-up leave it as it is"
          }
          aria-pressed={state.locked}
          disabled={disabled || spec.launcherOwned}
          onClick={() => onChange(setLock(spec, !state.locked))}
        >
          {state.locked ? <LockIcon aria-hidden /> : <LockOpenIcon aria-hidden />}
        </Button>
        <Note
          key={state.note}
          title={title}
          note={state.note}
          disabled={disabled}
          onSave={(text) => onChange(setNote(spec, text))}
        />
      </div>
      {(rule?.issue || other !== null || spec.launcherOwned || state.note) && (
        <div className="flex basis-full flex-wrap items-center gap-x-3 gap-y-1.5 text-xs leading-help">
          {rule?.issue && (
            <Status
              tone="bad"
              icon={<CircleAlertIcon aria-hidden />}
              className="font-medium whitespace-normal"
            >
              {rule.issue}
            </Status>
          )}
          {other !== null && compare && (
            <>
              <span className="flex items-center gap-2 font-semibold text-compare tabular-nums">
                <Diamond />
                {compare.name}: {shownValue(spec, other)}
              </span>
              {kept === null ? (
                <Button
                  disabled={disabled}
                  aria-label={`Take ${compare.name}’s ${title}, ${shownValue(spec, other)}`}
                  onClick={() => onChange(setSetting(spec, other, `Took ${title} from ${compare.name}`))}
                >
                  Take Theirs
                </Button>
              ) : (
                <span className="text-muted-foreground">{kept}</span>
              )}
            </>
          )}
          {spec.launcherOwned && (
            <span className="text-muted-foreground">
              CoD2 Unbound sets this from Settings each time the game starts.
            </span>
          )}
          {state.note && (
            <span className="wrap-anywhere text-muted-foreground italic">Note: {state.note}</span>
          )}
        </div>
      )}
    </div>
  )
}

function Note({
  title,
  note,
  disabled,
  onSave,
}: {
  title: string
  note: string | null
  disabled: boolean
  onSave: (text: string) => void
}) {
  const [open, setOpen] = useState(false)
  const [text, setText] = useState(note ?? "")
  const save = (next: string) => {
    setOpen(false)
    onSave(next)
  }
  return (
    <Popover.Root open={open} onOpenChange={setOpen}>
      <Popover.Trigger
        disabled={disabled}
        render={
          <Button
            variant="icon"
            size="icon-sm"
            className={cn("text-tertiary disabled:opacity-30", note !== null && "text-brand")}
          />
        }
        aria-label={note === null ? `Add a note to ${title}` : `Edit the note on ${title}`}
        title={note === null ? "Add a note" : "Edit the note"}
      >
        {note === null ? <NotebookPenIcon aria-hidden /> : <StickyNoteIcon aria-hidden />}
      </Popover.Trigger>
      <Popover.Portal>
        <Popover.Positioner align="end" sideOffset={6} className="z-50">
          <Popover.Popup className="flex w-80 flex-col gap-2.5 rounded-banner glass bg-glass-solid p-4 text-control outline-none">
            <Popover.Title className="m-0 text-control font-semibold text-heading">
              Note on {title}
            </Popover.Title>
            <textarea
              rows={3}
              autoFocus
              maxLength={500}
              aria-label={`Note on ${title}`}
              placeholder="Why it’s set this way"
              value={text}
              onChange={(event) => setText(event.target.value)}
              className="resize-none rounded-field border border-input bg-field px-3 py-2 text-control text-foreground outline-none placeholder:text-tertiary focus-visible:outline-3 focus-visible:outline-ring/75"
            />
            <div className="flex items-center justify-between gap-2">
              {note !== null ? <Button onClick={() => save("")}>Remove Note</Button> : <span />}
              <Button variant="prominent" disabled={text.trim() === (note ?? "")} onClick={() => save(text)}>
                Save Note
              </Button>
            </div>
          </Popover.Popup>
        </Popover.Positioner>
      </Popover.Portal>
    </Popover.Root>
  )
}
