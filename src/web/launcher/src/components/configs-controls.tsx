import { cn } from "cn"
import { useState } from "react"

import { CommitField, PopUp, Segments, Slider } from "@/components/configs-parts"
import { switchLook } from "@/components/controls"
import { GameName } from "@/components/parts"
import { Switch } from "@/components/ui/switch"
import type { ConfigDocument } from "@/core/config-document"
import {
  clampedSetting,
  displaySetting,
  formatNumber,
  mousePitch,
  sameSetting,
  sliderRange,
} from "@/core/config-values"
import type { ConfigSettingSpec } from "@/core/config-values"
import {
  filterSteps,
  frameCaps,
  isOn,
  isSecret,
  namedValues,
  numberOf,
  numberText,
  pictureSizeName,
  pictureSizes,
  readout,
  turnText,
  vectorText,
  wordText,
} from "@/lib/configs-settings"
import type { SettingState } from "@/lib/configs-settings"
import { colourRuns } from "@/lib/names"

/* The control a setting gets: a switch for yes or no, segments for a few named choices, a pop-up for more, a slider for
   a range, and a field for the rest. Expert adds the exact number beside a slider. */

export interface ControlProps {
  spec: ConfigSettingSpec
  state: SettingState
  disabled: boolean
  onSet: (value: string) => void
}

const custom = "custom"

function Choice({
  spec,
  state,
  disabled,
  onSet,
  options,
  mark,
}: ControlProps & {
  options: ReadonlyArray<{ value: string; label: string }>
  mark?: (value: string) => { readonly className: string; readonly say: string } | null
}) {
  const known = options.find(({ value }) => sameSetting(spec, value, state.value))
  // A value set by hand that no menu names still shows as itself.
  const shown =
    known || state.value === "" ? options : [...options, { value: state.value, label: state.value }]
  const value = known?.value ?? (state.value === "" ? null : state.value)
  const few = shown.length <= 4 && shown.every(({ label }) => label.length <= 14)
  return few ? (
    <Segments
      label={spec.setting.title}
      value={value}
      options={shown}
      onPick={onSet}
      disabled={disabled}
      mark={mark}
    />
  ) : (
    <PopUp label={spec.setting.title} value={value} options={shown} onPick={onSet} disabled={disabled} />
  )
}

function NumberField({
  spec,
  state,
  disabled,
  onSet,
  bad,
  aligned = false,
}: ControlProps & { bad?: boolean; aligned?: boolean }) {
  const { unit } = spec.setting.control
  const number = numberOf(spec, state.value)
  return (
    <>
      <CommitField
        aria-label={unit ? `${spec.setting.title}, ${unit}` : spec.setting.title}
        inputMode="decimal"
        className={cn("w-16 text-end tabular-nums", bad && "border-negative")}
        disabled={disabled}
        value={number === null ? state.value : formatNumber(number, spec.type === "int")}
        check={(text) => numberText(spec, text)}
        onCommit={onSet}
      />
      {(unit || aligned) && <span className="w-14 t-help">{unit}</span>}
    </>
  )
}

function FrameCap({
  spec,
  state,
  disabled,
  onSet,
  bad,
  mark,
}: ControlProps & {
  bad?: boolean
  mark?: (value: string) => { readonly className: string; readonly say: string } | null
}) {
  const [open, setOpen] = useState(false)
  const preset = frameCaps.find((cap) => sameSetting(spec, cap, state.value))
  const own = open || preset === undefined
  return (
    <>
      <Segments
        label={spec.setting.title}
        value={own ? custom : preset}
        options={[
          ...frameCaps.map((cap) => ({ value: cap as string, label: cap as string })),
          { value: custom, label: "Custom" },
        ]}
        disabled={disabled}
        mark={mark}
        onPick={(value) => {
          setOpen(value === custom)
          if (value !== custom) {
            onSet(value)
          }
        }}
      />
      {own && <NumberField spec={spec} state={state} disabled={disabled} onSet={onSet} bad={bad} />}
    </>
  )
}

function Words({ spec, state, disabled, onSet }: ControlProps) {
  const vector = spec.type !== "string"
  return (
    <CommitField
      aria-label={spec.setting.title}
      secret={isSecret(spec)}
      className="w-50 max-xl:w-40"
      disabled={disabled}
      value={state.value}
      check={(text) => (vector ? vectorText(spec, text) : wordText(text))}
      onCommit={onSet}
    />
  )
}

function sizes(state: SettingState) {
  const listed = pictureSizes.map((size) => ({ value: size as string, label: pictureSizeName(size) }))
  return listed.some(({ value }) => value.toLowerCase() === state.value.toLowerCase()) || state.value === ""
    ? listed
    : [...listed, { value: state.value, label: pictureSizeName(state.value) }]
}

/** What both levels show the same way, or null for a setting that is a number in between. */
function common(props: ControlProps) {
  const { spec, state, disabled, onSet } = props
  const named = namedValues(spec)
  if (named) {
    return <Choice {...props} options={named} />
  }
  if (spec.type === "bool") {
    return (
      <Switch
        className={switchLook}
        aria-label={spec.setting.title}
        disabled={disabled}
        checked={isOn(state.value)}
        onCheckedChange={(on) => onSet(on ? "1" : "0")}
      />
    )
  }
  if (spec.setting.name === "r_mode") {
    return (
      <PopUp
        label={spec.setting.title}
        value={state.value || "Native"}
        options={sizes(state)}
        onPick={onSet}
        disabled={disabled}
      />
    )
  }
  if (spec.choices.length > 0) {
    return <Choice {...props} options={spec.choices.map((value) => ({ value, label: value }))} />
  }
  if (spec.setting.name === "r_anisotropy") {
    return <Choice {...props} options={filterSteps(spec).map((value) => ({ value, label: `${value}×` }))} />
  }
  if (spec.type !== "int" && spec.type !== "float") {
    return <Words {...props} />
  }
  return null
}

/** The plain control: what the value does comes first, its number second. */
export function GuidedControl(props: ControlProps & { document: ConfigDocument; dpi: number | null }) {
  const { spec, state, disabled, onSet, document, dpi } = props
  const [moved, setMoved] = useState<number | null>(null)
  if (spec.setting.name === "m_pitch") {
    return (
      <Switch
        className={switchLook}
        aria-label="Invert up and down"
        disabled={disabled}
        checked={(numberOf(spec, state.value) ?? 0) < 0}
        onCheckedChange={(inverted) => onSet(mousePitch(state.value, inverted))}
      />
    )
  }
  if (spec.setting.name === "com_maxfps") {
    return <FrameCap {...props} />
  }
  if (spec.setting.name === "name") {
    return (
      <>
        {state.value.includes("^") && (
          <GameName runs={colourRuns(state.value)} className="max-w-50 truncate text-control font-semibold" />
        )}
        <Words {...props} />
      </>
    )
  }
  const range = sliderRange(spec)
  const control = common(props)
  if (control) {
    return control
  }
  if (!range) {
    return <NumberField {...props} />
  }
  const value = Math.min(Math.max(numberOf(spec, state.value) ?? range.min, range.min), range.max)
  const text = moved === null ? state.value : clampedSetting(moved, spec)
  return (
    <div className="flex w-75 shrink-0 items-center gap-3 max-xl:w-60">
      <Slider
        className="flex-1"
        label={spec.setting.title}
        value={value}
        min={range.min}
        max={range.max}
        step={spec.step}
        disabled={disabled}
        onMove={setMoved}
        onCommit={(next) => onSet(clampedSetting(next, spec))}
      />
      <span className="w-34 text-end text-control font-semibold whitespace-nowrap tabular-nums max-xl:w-auto max-xl:min-w-16">
        {(spec.setting.name === "sensitivity" ? turnText(document, dpi, spec, moved) : null) ??
          readout(spec, text)}
      </span>
    </div>
  )
}

/** The exact control, with the other loadout's value marked and a choice the rules forbid drawn in red. */
export function ExpertControl(
  props: ControlProps & {
    theirs: string | null
    theirName: string
    bad: boolean
    forbidden: (value: string) => string | null
  }
) {
  const { spec, state, disabled, onSet, theirs, theirName, forbidden } = props
  const mark = (value: string) => {
    const theirChoice =
      theirs !== null &&
      (sameSetting(spec, theirs, value) ||
        (value === custom && !frameCaps.some((cap) => sameSetting(spec, cap, theirs))))
    const rule = value === custom ? null : forbidden(value)
    if (!theirChoice && rule === null) {
      return null
    }
    return {
      className: cn(
        theirChoice && "ring-1 ring-compare ring-inset",
        rule !== null && "text-negative line-through aria-pressed:text-negative"
      ),
      say: [theirChoice ? `${theirName}’s choice` : null, rule].filter(Boolean).join(", "),
    }
  }
  if (spec.setting.name === "com_maxfps") {
    return <FrameCap {...props} mark={mark} />
  }
  const named = namedValues(spec)
  if (named) {
    return <Choice {...props} options={named} mark={mark} />
  }
  const control = common(props)
  if (control) {
    return control
  }
  const range = sliderRange(spec)
  if (!range) {
    return <NumberField aligned {...props} />
  }
  const number = numberOf(spec, state.value) ?? range.min
  const other = theirs === null ? null : numberOf(spec, theirs)
  const place =
    other === null
      ? null
      : Math.round(1000 * Math.min(Math.max((other - range.min) / (range.max - range.min), 0), 1)) / 10
  return (
    <>
      <span className="relative flex w-37.5 items-center max-xl:w-25">
        <Slider
          className="w-full"
          label={spec.setting.title}
          value={Math.min(Math.max(number, range.min), range.max)}
          min={range.min}
          max={range.max}
          step={spec.step}
          disabled={disabled}
          onCommit={(next) => onSet(clampedSetting(next, spec))}
        />
        {place !== null && (
          <svg
            aria-hidden
            className="pointer-events-none absolute inset-x-2 -inset-bs-1 h-2 overflow-visible fill-compare"
          >
            <svg x={`${place}%`} className="overflow-visible">
              <path d="M0 0l3.5 3.5L0 7l-3.5-3.5z" />
            </svg>
          </svg>
        )}
      </span>
      <NumberField aligned {...props} />
    </>
  )
}

export const shownValue = (spec: ConfigSettingSpec, value: string): string =>
  spec.setting.name === "r_mode" ? pictureSizeName(value) : displaySetting(spec, value)
