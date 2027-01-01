import { isHtmlElement } from "@/lib/targets.ts"
import { lookup } from "../core/lookup.ts"
import { Popover } from "@base-ui/react/popover"
import { cn } from "cn"
import { ChevronDownIcon, InfoIcon, KeyboardIcon } from "lucide-react"
import { useEffect, useRef, useState } from "react"
import type { KeyboardEvent as ReactKeyboardEvent, ReactNode } from "react"

import { samePlace } from "@/components/configs-binds"
import type { KeyChanger } from "@/components/configs-binds"
import { CommitField, KeyCap, PopUp, Segments } from "@/components/configs-parts"
import { TryKeys } from "@/components/configs-try"
import { Banner, Group, Row } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { isReservedKey } from "@/core/bindings"
import type { ConfigBindings } from "@/core/bindings"
import { keySpelling } from "@/core/config-document"
import type { ConfigProfileRead } from "@/core/profile"
import { escapeNote } from "@/lib/browser-notes.ts"
import type { Configs } from "@/lib/configs"
import { actionGroups, giveAction, isSystemKey, keyName, keyRole, roleNames } from "@/lib/configs-binds"
import type { BindRules, KeyRole } from "@/lib/configs-binds"
import { keyboardRows, layouts, shapes, sizes } from "@/lib/configs-keyboard"
import type { Cap, KeyboardSize } from "@/lib/configs-keyboard"
import type { KeyboardStore } from "@/lib/configs-keyboard-store"
import { setDpi } from "@/lib/configs-settings"
import type { ConfigsView } from "@/lib/configs-view"
import { useStore } from "@/lib/use-store"

/* The keyboard and the mouse as they lie on the desk, each key in the colour of what it does, and the chosen one
   explained beside them. */

const fills: Readonly<Record<KeyRole, string>> = {
  movement: "key-fill-movement",
  communication: "key-fill-communication",
  combat: "key-fill-combat",
  gameUI: "key-fill-game",
  free: "border-input bg-sunken text-tertiary",
  unusable: "border-input key-hatched text-tertiary",
}
/** Widths in quarters of a letter key. The class names are written out so the style build finds them. */
const spans = {
  1: "col-span-1",
  3: "col-span-3",
  4: "col-span-4",
  5: "col-span-5",
  6: "col-span-6",
  7: "col-span-7",
  8: "col-span-8",
  9: "col-span-9",
  12: "col-span-12",
  16: "col-span-16",
  20: "col-span-20",
  26: "col-span-26",
} as const satisfies Readonly<Record<number, string>>
const boards: Readonly<Record<KeyboardSize, string>> = {
  full: "w-220 grid-cols-keyboard-full",
  tkl: "w-177.5 grid-cols-keyboard-wide",
  75: "w-145 grid-cols-keyboard",
  65: "w-145 grid-cols-keyboard",
  60: "w-145 grid-cols-keyboard",
}
const sizeNames: Readonly<Record<KeyboardSize, string>> = {
  full: "Full",
  tkl: "TKL",
  75: "75%",
  65: "65%",
  60: "60%",
}
const panel = "relative flex min-w-0 flex-col rounded-panel border border-border bg-card p-5"
const chip =
  "inline-flex h-6.5 shrink-0 cursor-pointer items-center gap-2 rounded-capsule border border-button-stroke bg-button px-3 text-xs font-medium whitespace-nowrap text-chip-text outline-none hover:bg-button-hover focus-visible:outline-3 focus-visible:outline-ring/75"
const popover = "glass flex flex-col gap-2.5 rounded-panel bg-glass-solid p-3.5 outline-none"

interface Props {
  configs: Configs
  view: ConfigsView
  keyboard: KeyboardStore
  current: ConfigProfileRead
  bindings: ConfigBindings
  rules: BindRules
  changer: KeyChanger
  running: boolean
  mac: boolean
  /** The advanced bind a key runs, if it runs one. */
  chainNamed: (key: number) => { readonly id: string; readonly title: string } | null
  children: ReactNode
}

const Swatch = ({ role }: { role: KeyRole }) => (
  <span aria-hidden className={cn("block size-3.5 shrink-0 rounded-sm border", fills[role])} />
)

export function VisualBinds(props: Props) {
  const { view, bindings, keyboard, mac, children } = props
  const { chosen } = useStore(view)
  const board = useStore(keyboard)
  const [trying, setTrying] = useState<"keys" | "buttons" | null>(null)
  const drawing = useRef<HTMLDivElement>(null)
  useEffect(() => void keyboard.ask(), [keyboard])

  const does = (key: number | null): string => {
    if (key === null) {
      return "the game can’t use this key"
    }
    if (isReservedKey(key)) {
      return "Opens the console"
    }
    const entry = bindings.entry(key)
    return entry ? (props.chainNamed(key)?.title ?? bindings.titleOf(entry)) : "not bound"
  }
  const key = (cap: Cap, half = false) => {
    if (cap.shape === "gap") {
      return <span key={cap.code} className={lookup(spans, cap.width)} />
    }
    const role = cap.unsure ? "free" : keyRole(bindings, cap.key)
    const action = role === "free" || role === "unusable" ? null : does(cap.key)
    const picked =
      chosen.code === cap.code || (chosen.code === null && chosen.key !== null && chosen.key === cap.key)
    const name = cap.label || { Space: "Space", Touch: "Touch ID" }[cap.code] || cap.code
    // An action is written only on a key where it fits.
    const fits = !half && action !== null && cap.width * 10 > action.length * 6 + 14
    return (
      <button
        key={cap.code}
        type="button"
        data-key={cap.code}
        tabIndex={picked ? 0 : -1}
        aria-pressed={picked}
        aria-label={`${name}, ${cap.unsure ? "press it under Press Keys to Verify to see what the game hears" : does(cap.key)}`}
        onClick={() => view.set({ chosen: { key: cap.unsure ? null : cap.key, code: cap.code } })}
        className={cn(
          "flex min-h-0 min-w-0 cursor-pointer flex-col items-start justify-between overflow-hidden rounded-key border px-1.5 py-1.25 text-caption leading-none font-semibold whitespace-nowrap -outline-offset-1 outline-brand hover:border-selection-stroke focus-visible:outline-3 aria-pressed:outline-2",
          lookup(spans, cap.width),
          "me-1",
          fills[role],
          cap.unsure && "border-dashed",
          half && "h-full w-auto items-center justify-center p-0",
          cap.shape === "return" && "z-1 h-19 key-return",
          cap.shape === "tall" && "z-1 h-19"
        )}
      >
        <span>{cap.label}</span>
        {fits && <span className="font-medium text-chip-text">{action}</span>}
      </button>
    )
  }

  return (
    <section aria-label="Binds" className="-m-1 flex min-h-0 flex-1 flex-col gap-3.5 overflow-y-auto p-1">
      {children}
      <section aria-label="Keyboard" className={cn(panel, "shrink-0 gap-3")}>
        <div className="flex flex-wrap items-center justify-between gap-x-4 gap-y-2">
          <KeyboardPopover keyboard={keyboard} onTry={() => setTrying("keys")} />
          <span className="t-help">
            Click any key or button to see or change what it does. {escapeNote(navigator)}
          </span>
        </div>
        <div className="flex flex-wrap items-start gap-x-6 gap-y-4">
          <div className="max-w-full overflow-x-auto p-1 -m-1">
            <div
              ref={drawing}
              role="group"
              aria-label={`Keyboard, ${board.shape.toUpperCase()} layout. Each key shows what it does.`}
              onKeyDown={(event) => moveFocus(event, drawing.current)}
              className="flex flex-col gap-1"
            >
              {keyboardRows(board).map(({ low, caps }, index) => (
                <div
                  key={index}
                  className={cn("grid grid-rows-1", boards[board.size], low ? "mbe-0.5 h-5.5" : "h-9")}
                >
                  {caps.map((cap) =>
                    "code" in cap ? (
                      key(cap)
                    ) : (
                      <span key="arrows" className="me-1 col-span-4 grid h-full grid-rows-2 gap-1 *:me-0">
                        {key(cap[0], true)}
                        {key(cap[1], true)}
                      </span>
                    )
                  )}
                </div>
              ))}
            </div>
          </div>
          <ul
            aria-label="Key colours"
            className={cn(
              "m-0 flex list-none flex-col gap-3 p-0 text-control text-muted-foreground max-xl:basis-full max-xl:flex-row max-xl:flex-wrap",
              board.size === "full" && "basis-full flex-row flex-wrap"
            )}
          >
            <li aria-hidden className="t-label">
              Key colours
            </li>
            {(["movement", "communication", "combat", "gameUI", "free", "unusable"] as const).map((role) => (
              <li key={role} className="flex items-center gap-2">
                <Swatch role={role} />
                {roleNames[role]}
              </li>
            ))}
          </ul>
        </div>
      </section>
      <div className="grid flex-1 grid-cols-2 gap-4 @max-xl/page:flex-none @max-xl/page:grid-cols-1">
        <Pointer {...props} does={does} onTry={() => setTrying("buttons")} />
        <Chosen {...props} does={does} />
      </div>
      {trying && <TryKeys kind={trying} keyboard={keyboard} mac={mac} onClose={() => setTrying(null)} />}
    </section>
  )
}

const middle = (element: Element) => {
  const { left, top, width, height } = element.getBoundingClientRect()
  return [left + width / 2, top + height / 2] as const
}

/** Arrow keys go to the nearest key in their direction. */
function moveFocus(event: ReactKeyboardEvent, board: HTMLElement | null) {
  const step = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[event.key]
  const from = isHtmlElement(event.target) ? event.target.closest<HTMLElement>("[data-key]") : null
  if (!step || !from || !board) {
    return
  }
  event.preventDefault()

  const [x, y] = middle(from)
  const [stepX = 0, stepY = 0] = step
  const near = [...board.querySelectorAll<HTMLElement>("[data-key]")]
    .flatMap((element) => {
      const [otherX, otherY] = middle(element)
      const along = (otherX - x) * stepX + (otherY - y) * stepY
      const across = Math.abs((otherX - x) * stepY) + Math.abs((otherY - y) * stepX)
      return along > 6 ? [{ element, distance: stepX === 0 ? along * 10 + across : along + across * 10 }] : []
    })
    .sort((left, right) => left.distance - right.distance)[0]
  near?.element.focus()
}

function KeyboardPopover({ keyboard, onTry }: { keyboard: KeyboardStore; onTry: () => void }) {
  const board = useStore(keyboard)
  const { shape, size, mac, layout } = board
  const [open, setOpen] = useState(false)
  return (
    <Popover.Root open={open} onOpenChange={setOpen}>
      <Popover.Trigger className={chip}>
        <KeyboardIcon aria-hidden className="size-3.75" />
        Keyboard · {shape.toUpperCase()} · {layout}
        <ChevronDownIcon aria-hidden className="size-3" />
      </Popover.Trigger>
      <Popover.Portal>
        <Popover.Positioner align="start" sideOffset={8} className="z-40">
          <Popover.Popup className={cn(popover, "w-100")}>
            <div className="flex flex-col gap-0.5 px-1 pbs-0.5">
              <Popover.Title className="m-0 text-intro font-panel text-heading">Your keyboard</Popover.Title>
              <Popover.Description className="t-help m-0">
                Choose what yours looks like, so the drawing matches.
              </Popover.Description>
            </div>
            <Group inGlass>
              <Row tight title="Key shape">
                <Segments
                  label="Key shape"
                  value={shape}
                  options={shapes.map((value) => ({ value, label: value.toUpperCase() }))}
                  onPick={(value) => keyboard.set({ ...board, shape: value })}
                />
              </Row>
              <Row tight title="Size">
                <PopUp
                  label="Keyboard size"
                  value={size}
                  options={sizes.map((value) => ({ value, label: sizeNames[value] }))}
                  onPick={(value) => keyboard.set({ ...board, size: value })}
                />
              </Row>
              <Row tight title="Modifier labels">
                <Segments
                  label="Modifier labels"
                  value={mac ? "mac" : "pc"}
                  options={[
                    { value: "mac", label: "⌃ ⌥ ⌘" },
                    { value: "pc", label: "Ctrl / Win / Alt" },
                  ]}
                  onPick={(value) => keyboard.set({ ...board, mac: value === "mac" })}
                />
              </Row>
              <Row tight title="Layout">
                <PopUp
                  label="Keyboard layout"
                  value={layout}
                  options={layouts.map((value) => ({ value, label: value }))}
                  onPick={(value) => keyboard.set({ ...board, layout: value, pressed: {} })}
                />
              </Row>
            </Group>
            <p className="t-help m-0 px-1">
              A web page isn’t told which keyboard you have. Some browsers say the layout; the shape and size
              are a guess until you press a few keys.
            </p>
            <Button
              className="self-start"
              onClick={() => {
                setOpen(false)
                onTry()
              }}
            >
              Press Keys to Verify…
            </Button>
          </Popover.Popup>
        </Popover.Positioner>
      </Popover.Portal>
    </Popover.Root>
  )
}

const buttons = [
  { key: 200, label: "Mouse 1" },
  { key: 201, label: "Mouse 2" },
  { key: 202, label: "Wheel click" },
  { key: 206, label: "Wheel up" },
  { key: 205, label: "Wheel down" },
  { key: 203, label: "Mouse 4" },
  { key: 204, label: "Mouse 5" },
] as const
const gestures = [
  { key: 200, label: "Click", as: "Mouse 1" },
  { key: 201, label: "Two-finger click", as: "Mouse 2" },
  { key: 206, label: "Two-finger scroll up", as: "Wheel up" },
  { key: 205, label: "Two-finger scroll down", as: "Wheel down" },
] as const

function Pointer({
  configs,
  view,
  current,
  bindings,
  running,
  does,
  onTry,
}: Props & { does: (key: number) => string; onTry: () => void }) {
  const { pointer, chosen } = useStore(view)
  const { dpi } = current.metadata
  const trackpad = pointer === "trackpad"
  const devices = (
    <Segments
      label="Device shown"
      value={pointer}
      options={[
        { value: "trackpad", label: "Trackpad" },
        { value: "mouse", label: "Mouse" },
      ]}
      onPick={(value) => view.set({ pointer: value })}
    />
  )
  const fill = (key: number) =>
    cn(fills[keyRole(bindings, key)], chosen.key === key && "outline-2 -outline-offset-2 outline-brand")
  const rows: ReadonlyArray<{ readonly key: number; readonly label: string; readonly as?: string }> = trackpad
    ? gestures
    : buttons
  return (
    <section aria-label="Pointing device" className={cn(panel, "gap-2")}>
      <div className="flex flex-wrap items-center justify-between gap-x-3 gap-y-2">
        <Popover.Root>
          <Popover.Trigger className={chip}>
            {trackpad ? "Trackpad" : dpi === null ? "Mouse" : `Mouse · ${dpi} DPI`}
            <ChevronDownIcon aria-hidden className="size-3" />
          </Popover.Trigger>
          <Popover.Portal>
            <Popover.Positioner align="start" sideOffset={8} className="z-40">
              <Popover.Popup className={cn(popover, "w-95")}>
                <Popover.Title className="m-0 px-1 pbs-0.5 text-intro font-panel text-heading">
                  Pointing devices
                </Popover.Title>
                <Group inGlass>
                  <Row tight title="Show">
                    {devices}
                  </Row>
                  <Row tight title="Mouse DPI" detail="You enter this">
                    <CommitField
                      aria-label="Mouse DPI"
                      inputMode="numeric"
                      className="w-18 text-end tabular-nums"
                      disabled={running}
                      value={dpi === null ? "" : String(dpi)}
                      check={(text) => (/^(\d{2,5})?$/.test(text.trim()) ? text.trim() : null)}
                      onCommit={(text) => {
                        const { summary, editor } = setDpi(text === "" ? null : Number(text))
                        void configs.edit(summary, editor)
                      }}
                    />
                  </Row>
                </Group>
                <p className="t-help m-0 px-1">
                  Your mouse’s DPI isn’t shared with a web page, so mouse speed uses the number you enter
                  here.
                </p>
                <Popover.Close render={<Button className="self-start" onClick={onTry} />}>
                  Learn Button Positions…
                </Popover.Close>
              </Popover.Popup>
            </Popover.Positioner>
          </Popover.Portal>
        </Popover.Root>
        {devices}
      </div>
      <div className="flex items-start gap-4">
        {!trackpad && (
          <div aria-hidden className="relative h-37 w-23 shrink-0 max-xl:hidden">
            <div className="absolute inset-y-0 inset-s-1.5 inset-e-0 overflow-hidden border border-button-stroke bg-sunken mouse-shape">
              <span className={cn("absolute inset-bs-0 inset-s-0 h-15 w-1/2 border-e", fill(200))} />
              <span className={cn("absolute inset-bs-0 inset-e-0 h-15 w-1/2", fill(201))} />
              <span
                className={cn(
                  "absolute inset-bs-4 inset-s-1/2 h-6.5 w-3 -translate-x-1/2 rounded-key border ring-2 ring-card",
                  fill(202)
                )}
              />
            </div>
            <span
              className={cn("absolute inset-s-0 inset-bs-17.5 h-4.5 w-2 rounded-detail border", fill(204))}
            />
            <span
              className={cn("absolute inset-s-0 inset-bs-23 h-4.5 w-2 rounded-detail border", fill(203))}
            />
          </div>
        )}
        <div className="flex min-w-0 flex-1 flex-col">
          {rows.map(({ key, label, as }) => (
            <button
              key={key}
              type="button"
              aria-pressed={chosen.key === key}
              onClick={() => view.set({ chosen: { key, code: null } })}
              className={cn(
                "flex min-h-6 cursor-pointer items-center gap-3 rounded-banner border border-transparent bg-transparent px-2.5 text-start text-control text-foreground outline-none hover:row-tones hover:bg-hover focus-visible:outline-3 focus-visible:outline-ring/75 aria-pressed:border-selection-stroke aria-pressed:bg-selection aria-pressed:row-tones",
                trackpad ? "py-1.5" : "py-0.5"
              )}
            >
              <Swatch role={keyRole(bindings, key)} />
              <span className="flex w-36 shrink-0 flex-col font-semibold max-xl:w-24">
                {label}
                {as && <span className="t-help font-normal">{as}</span>}
              </span>
              <span className="min-w-0 flex-1 truncate text-muted-foreground first-letter:uppercase">
                {does(key)}
              </span>
            </button>
          ))}
        </div>
      </div>
      {trackpad ? (
        <p className="t-help m-0 px-1">If a light tap doesn’t fire, press the trackpad until it clicks.</p>
      ) : (
        <>
          <Banner icon={<InfoIcon aria-hidden />}>
            Buttons 6 and up can’t be used by the original game. Map them to a key in your mouse’s software.
          </Banner>
          <div className="mbs-auto flex flex-wrap items-center justify-between gap-3">
            <span className="t-help tabular-nums">
              {dpi === null
                ? "Enter your mouse’s DPI above to see how far a full turn is."
                : `${dpi} DPI, as you entered it`}
            </span>
            <Button onClick={onTry}>Learn Button Positions…</Button>
          </div>
        </>
      )}
    </section>
  )
}

function Chosen({
  configs,
  view,
  rules,
  bindings,
  changer,
  running,
  mac,
  keyboard,
  chainNamed,
  does,
}: Props & { does: (key: number | null) => string }) {
  const {
    chosen: { key, code },
  } = useStore(view)
  const board = useStore(keyboard)
  const cap =
    code === null
      ? null
      : (keyboardRows(board)
          .flatMap(({ caps }) => caps.flat())
          .find((known) => known.code === code) ?? null)
  const role = cap?.unsure ? "free" : keyRole(bindings, key)
  const entry = key === null ? null : bindings.entry(key)
  const name = key === null ? cap?.label || "This key" : keyName(key, mac)
  const reserved = key !== null && isReservedKey(key)
  const usable = key !== null && !reserved && !isSystemKey(key)
  const place = key === null ? null : { kind: "move" as const, key }
  const listening = place !== null && samePlace(changer.waiting, place)
  const same = entry?.action ? (bindings.row(entry.action)?.keys ?? []) : entry ? [entry.key] : []
  const actions = actionGroups
    .flatMap((group) => bindings.actions.filter((action) => action.group === group))
    .map((action) => ({ value: action.name, label: action.title }))

  const title = cap?.unsure
    ? `${name} isn’t checked yet`
    : key === null
      ? `${name} can’t be bound`
      : reserved
        ? "Opens the console"
        : entry
          ? does(key)
          : `${name} is free`
  const detail = cap?.unsure
    ? "What the game hears here depends on your keyboard. Choose Press Keys to Verify in the keyboard’s menu and press it once."
    : key === null
      ? code === "IntlBackslash"
        ? "On this keyboard this key sends a code the game never reads, so it can’t be bound."
        : "Your system or your browser keeps this key for itself, so the game never sees it."
      : reserved
        ? "Reserved. This key opens the console, so it isn’t bound to anything else."
        : !entry
          ? "Not bound. Choose an action for it, or leave it free."
          : entry.action === null && bindings.actionsOf(entry).length !== 1
            ? `Pressing ${name} runs several commands.`
            : `Pressing ${name} does this in game.`
  const own = entry?.fromGame === true && !reserved
  const chain = key === null || !entry ? null : chainNamed(key)
  const label =
    key === null
      ? (cap?.label ?? "")
      : key >= 200 && key <= 204
        ? `M${key - 199}`
        : key === 205 || key === 206
          ? "W"
          : cap?.label || keyName(key, mac)

  return (
    <section aria-label="Selected key" className={cn(panel, "gap-3")}>
      <div className="flex items-center gap-4">
        <span
          aria-hidden
          className={cn(
            "flex size-16 shrink-0 items-center justify-center rounded-well border font-bold",
            label.length <= 2 ? "text-xl" : label.length <= 5 ? "text-sm" : "text-caption",
            fills[role]
          )}
        >
          {label}
        </span>
        <div className="flex min-w-0 flex-col gap-1.5">
          <h2 className="m-0 truncate text-xl leading-interface font-bold text-heading">{title}</h2>
          <span className="flex items-center gap-2 text-control text-muted-foreground">
            <Swatch role={role} />
            {cap?.unsure ? "Not checked" : roleNames[role]}
          </span>
        </div>
      </div>
      <p className="t-sub m-0">
        {detail}
        {own && " It is the game’s own key: your loadout doesn’t name it yet."}
      </p>
      {same.length > 0 && !reserved && (
        <div className="flex items-center gap-3">
          <span className="t-label w-33 shrink-0">Keys that do this</span>
          <span className="flex flex-wrap gap-2">
            {same.map((other) => (
              <KeyCap key={other}>{keyName(other, mac)}</KeyCap>
            ))}
          </span>
        </div>
      )}
      {entry && !own && (
        <div className="flex flex-wrap items-center gap-x-3 gap-y-1.5">
          <span className="t-label w-33 shrink-0">In the config file</span>
          <code className="min-w-0 flex-1 basis-40 rounded-well border border-input bg-sunken px-3 py-2 font-mono text-xs wrap-anywhere text-address select-text">
            bind {keySpelling(entry.key).toUpperCase()} &quot;{entry.text}&quot;
          </code>
        </div>
      )}
      {usable && chain ? (
        <>
          <p className="t-sub m-0">An advanced bind made here. Its steps are edited in List.</p>
          <Button
            size="md"
            className="self-start"
            onClick={() => view.set({ binds: "list", chain: chain.id })}
          >
            Edit Steps…
          </Button>
        </>
      ) : (
        usable &&
        place &&
        (entry ? (
          <>
            <p
              role="status"
              className={cn("m-0 text-xs leading-help", listening ? "text-brand" : "text-tertiary")}
            >
              {listening
                ? "Press a key or click a mouse button."
                : "Choose Change…, then press the new key or button."}{" "}
              <kbd className="font-sans text-hint">esc</kbd> cancels.
            </p>
            <div className="flex flex-wrap gap-2">
              <Button
                size="md"
                variant="prominent"
                disabled={running}
                aria-pressed={listening}
                onClick={() => changer.listen(place)}
              >
                {listening ? "Listening…" : "Change…"}
              </Button>
              <Button size="md" disabled={running} onClick={() => changer.clear(place)}>
                Clear
              </Button>
            </div>
          </>
        ) : (
          <PopUp
            label={`Choose an action for ${name}`}
            placeholder="Choose an Action"
            value={null}
            options={actions}
            disabled={running}
            className="self-start"
            onPick={(action) => {
              const { summary, editor } = giveAction(rules, key, action)
              void configs.edit(summary, editor)
            }}
          />
        ))
      )}
    </section>
  )
}
