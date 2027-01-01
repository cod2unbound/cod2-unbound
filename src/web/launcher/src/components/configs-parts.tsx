import { cn } from "cn"
import { ChevronDownIcon } from "lucide-react"
import { useState } from "react"
import type * as React from "react"

import { fieldInput, segmentGroup, segmentItem } from "@/components/controls"
import { SecretInput } from "@/components/secret-input"
import { Button } from "@/components/ui/button"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuGroup,
  DropdownMenuRadioGroup,
  DropdownMenuRadioItem,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import { Input } from "@/components/ui/input"
import { ToggleGroup, ToggleGroupItem } from "@/components/ui/toggle-group"

/* The pieces the Configs pages share: the two bars, a choice of a few, a pop-up button, a field that saves when it is
   left, and the headings. */

export interface Option<Value extends string = string> {
  readonly value: Value
  readonly label: string
}

/** "6 Oct at 18:42", as the page writes every time. */
export function when(date: Date): string {
  const day = date.toLocaleDateString("en-GB", { day: "numeric", month: "short" })
  return `${day} at ${date.toLocaleTimeString("en-GB", { hour: "2-digit", minute: "2-digit" })}`
}

export const pageBar = "z-5 flex h-14.5 shrink-0 items-start gap-3 ps-8 pe-6 max-xl:ps-5"
/* A page of Discover scrolls as a whole under its bar. */
export const discoverBody =
  "flex min-h-0 flex-1 flex-col gap-6 overflow-y-auto ps-8 pe-6 pbs-2 pbe-6 max-xl:ps-5"
export const pageBody = "flex min-h-0 flex-1 flex-col ps-8 pe-6 pbs-2 pbe-6 max-xl:ps-5"
export const barPill = "glass flex h-11 shrink-0 items-center gap-0.5 rounded-capsule px-1"
export const barItem =
  "flex h-9 cursor-pointer items-center gap-2 rounded-capsule px-4.5 text-control font-semibold text-muted-foreground no-underline outline-none hover:text-heading focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-1 focus-visible:outline-ring/75 aria-[current=page]:bg-button-hover aria-[current=page]:text-heading aria-[current=page]:shadow-highlight aria-pressed:bg-button-hover aria-pressed:text-heading aria-pressed:shadow-highlight"
/* A row a player can choose in a list: quiet, gold-edged when it is the one shown. */
export const choiceRow =
  "flex w-full cursor-pointer items-center border border-transparent bg-transparent text-start text-foreground outline-none hover:row-tones hover:bg-hover focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-1 focus-visible:outline-ring/75 aria-[current=page]:row-tones aria-[current=true]:border-selection-stroke aria-[current=true]:bg-selection aria-[current=true]:row-tones aria-pressed:border-selection-stroke aria-pressed:bg-selection aria-pressed:row-tones"
/* A setting group beside the settings. */
export const railRow =
  "flex h-9.5 w-full cursor-pointer items-center gap-3 rounded-well border-0 bg-transparent px-3 text-start text-interface max-xl:gap-2 max-xl:px-2 whitespace-nowrap font-medium text-foreground outline-none hover:bg-hover focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-1 focus-visible:outline-ring/75 aria-[current=true]:bg-button aria-[current=true]:text-heading aria-[current=true]:shadow-highlight aria-pressed:bg-button aria-pressed:text-heading aria-pressed:shadow-highlight [&_svg]:size-4.25"

export function Segments<Value extends string>({
  value,
  options,
  onPick,
  large = false,
  isPlain = false,
  label,
  disabled,
  mark,
}: {
  value: Value | null
  options: ReadonlyArray<Option<Value>>
  onPick: (value: Value) => void
  label: string
  large?: boolean
  /** Without a frame of its own, on something that has one. */
  isPlain?: boolean
  disabled?: boolean
  /** What more a choice says, such as that the rules forbid it. */
  mark?: (value: Value) => { readonly className: string; readonly say: string } | null
}) {
  return (
    <ToggleGroup
      aria-label={label}
      className={cn(segmentGroup, large && "h-9", isPlain && "border-transparent bg-transparent")}
      disabled={disabled}
      value={value === null ? [] : [value]}
      onValueChange={(next) => {
        const picked = options.find((option) => option.value === next[0])
        if (picked) {
          onPick(picked.value)
        }
      }}
    >
      {options.map((option) => {
        const said = mark?.(option.value) ?? null
        return (
          <ToggleGroupItem
            key={option.value}
            value={option.value}
            aria-label={said ? `${option.label}, ${said.say}` : undefined}
            className={cn(segmentItem, large && "px-4.5 text-control", said?.className)}
          >
            {option.label}
          </ToggleGroupItem>
        )
      })}
    </ToggleGroup>
  )
}

/** A button that shows the chosen one of many and opens the list. */
export function PopUp<Value extends string>({
  value,
  options,
  onPick,
  label,
  placeholder = "Choose…",
  disabled,
  className,
  id,
  before,
}: {
  value: Value | null
  options: ReadonlyArray<Option<Value>>
  onPick: (value: Value) => void
  label: string
  placeholder?: string
  disabled?: boolean
  className?: string
  id?: string
  before?: React.ReactNode
}) {
  const shown = options.find((option) => option.value === value)?.label ?? value ?? placeholder
  return (
    <DropdownMenu>
      <DropdownMenuTrigger
        id={id}
        disabled={disabled}
        render={<Button className={cn("max-w-70 pe-2.5 font-normal", className)} />}
        aria-label={value === null ? label : `${label}: ${shown}`}
      >
        {before}
        <span className="truncate">{shown}</span>
        <ChevronDownIcon aria-hidden className="text-muted-foreground" />
      </DropdownMenuTrigger>
      <DropdownMenuContent align="end">
        <DropdownMenuGroup aria-label={label}>
          <DropdownMenuRadioGroup
            value={value}
            onValueChange={(next) => {
              const picked = options.find((option) => option.value === next)
              if (picked) {
                onPick(picked.value)
              }
            }}
          >
            {options.map((option) => (
              <DropdownMenuRadioItem key={option.value} value={option.value} closeOnClick>
                {option.label}
              </DropdownMenuRadioItem>
            ))}
          </DropdownMenuRadioGroup>
        </DropdownMenuGroup>
      </DropdownMenuContent>
    </DropdownMenu>
  )
}

/** A field that hands its text on when it is left or Return is pressed. Escape puts the old text back. */
export function CommitField({
  value,
  onCommit,
  check,
  className,
  secret = false,
  ...props
}: Omit<React.ComponentProps<typeof SecretInput>, "onChange" | "shown"> & {
  /** Covered, and kept out of the browser's own passwords. */
  secret?: boolean
  /** Answers the text to save, or null when it cannot be. */
  check?: (text: string) => string | null
  onCommit: (text: string) => void
}) {
  const [draft, setDraft] = useState<string | null>(null)
  const bad = draft !== null && check !== undefined && check(draft) === null
  const commit = () => {
    if (draft === null) {
      return
    }
    const text = check ? check(draft) : draft
    setDraft(null)
    if (text !== null && text !== value) {
      onCommit(text)
    }
  }
  const field: React.ComponentProps<typeof SecretInput> = {
    ...props,
    className: cn(fieldInput, "text-foreground", bad && "border-negative", className),
    value: draft ?? value,
    "aria-invalid": bad || undefined,
    onChange: (event) => setDraft(event.target.value),
    onBlur: commit,
    onKeyDown: (event) => {
      if (event.key === "Enter") {
        commit()
      }
      if (event.key !== "Escape" || draft === null) {
        return
      }
      event.stopPropagation()
      setDraft(null)
    },
  }
  return secret ? (
    <SecretInput {...field} />
  ) : (
    <Input type="text" autoComplete="off" spellCheck={false} {...field} />
  )
}

/** The system's slider in the launcher's gold. It tells every step while it moves and hands on the last one. */
export function Slider({
  value,
  min,
  max,
  step,
  label,
  onCommit,
  onMove,
  disabled,
  className,
  id,
}: {
  value: number
  min: number
  max: number
  step: number
  label: string
  onCommit: (value: number) => void
  onMove?: (value: number | null) => void
  disabled?: boolean
  className?: string
  id?: string
}) {
  const [draft, setDraft] = useState<number | null>(null)
  const move = (next: number | null) => {
    setDraft(next)
    onMove?.(next)
  }
  const commit = () => {
    if (draft === null) {
      return
    }
    move(null)
    if (draft !== value) {
      onCommit(draft)
    }
  }
  return (
    <input
      id={id}
      type="range"
      aria-label={label}
      disabled={disabled}
      min={min}
      max={max}
      step={step > 0 ? step : "any"}
      value={draft ?? value}
      onChange={(event) => move(event.target.valueAsNumber)}
      onPointerUp={commit}
      onKeyUp={commit}
      onBlur={commit}
      className={cn(
        "m-0 h-5 min-w-0 cursor-pointer accent-primary disabled:cursor-default disabled:opacity-45",
        className
      )}
    />
  )
}

export function GroupHeading({
  title,
  detail,
  children,
}: {
  title: string
  detail: string
  children?: React.ReactNode
}) {
  return (
    <div className="flex min-h-11 shrink-0 items-end justify-between gap-4 px-1.5">
      <div className="flex min-w-0 flex-col gap-1">
        <h2 className="m-0 text-xl leading-interface font-bold text-heading">{title}</h2>
        <p className="t-sub m-0">{detail}</p>
      </div>
      {children}
    </div>
  )
}

/** A key as it is printed on the keyboard. */
export function KeyCap({ children, className }: { children: React.ReactNode; className?: string }) {
  return (
    <kbd
      className={cn(
        "inline-flex h-5.5 min-w-5.5 items-center justify-center rounded-key border border-button-stroke bg-button px-1.5 font-sans text-xs font-semibold text-chip-text",
        className
      )}
    >
      {children}
    </kbd>
  )
}

/** The mark of a value that belongs to the compared loadout. */
export function Diamond() {
  return <span aria-hidden className="size-1.75 shrink-0 rotate-45 rounded-line bg-compare" />
}
