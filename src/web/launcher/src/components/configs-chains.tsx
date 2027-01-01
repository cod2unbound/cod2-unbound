import { cn } from "cn"
import {
  ArrowDownIcon,
  ArrowUpIcon,
  ChevronDownIcon,
  ChevronRightIcon,
  CircleMinusIcon,
  InfoIcon,
  PlusIcon,
  TriangleAlertIcon,
} from "lucide-react"
import { Fragment, useEffect, useEffectEvent, useState } from "react"

import { CommitField, KeyCap, PopUp, Segments, choiceRow } from "@/components/configs-parts"
import { Banner, Group } from "@/components/parts"
import { Badge } from "@/components/ui/badge"
import { Button } from "@/components/ui/button"
import { chainDraft } from "@/core/chain-draft"
import type { ChainDraft, ChainStep, ChainStepKind } from "@/core/chain-draft"
import type { ConfigChain } from "@/core/chains"
import type { ConfigCatalog } from "@/core/config-catalog"
import type { ConfigProfileRead } from "@/core/profile"
import type { Configs } from "@/lib/configs"
import { actionGroups, keyName, refusal } from "@/lib/configs-binds"
import { listenForKeys } from "@/lib/configs-capture"
import {
  chainKinds,
  chainNotes,
  chainStanding,
  chainSummary,
  chainTitle,
  deleteChain,
  isBound,
  kindName,
  newDraft,
  ownPart,
  presses,
  readChains,
  saveChain,
  stepKinds,
  thing,
  toggleSettings,
  toggleValues,
} from "@/lib/configs-chains"
import type { ChainStanding, ChainWords } from "@/lib/configs-chains"
import type { ConfigsView } from "@/lib/configs-view"
import { useStore } from "@/lib/use-store"

/* Advanced binds: the list above the actions, and the one that is open beside it. A change is saved as soon as the bind
   is whole, unless it takes a key from something else or does what the player should agree to first. */

interface Edited {
  readonly draft: ChainDraft
  /** The saved bind this started from. When that one changes by itself, as with Undo, the page shows it again. */
  readonly from: string
}
const markOf = (chain: ConfigChain | undefined): string => JSON.stringify(chain ?? null)

export interface ChainBench {
  readonly chains: ReadonlyArray<ConfigChain>
  readonly problem: string | null
  readonly open: ChainDraft | null
  readonly isNew: boolean
  readonly standing: ChainStanding | null
  readonly words: ChainWords
  pick(id: string): void
  create(): void
  change(patch: Partial<ChainDraft>): void
  accept(): void
  remove(): void
}

export function useChains({
  configs,
  view,
  catalog,
  words,
  current,
  mac,
  chains,
  problem,
}: {
  configs: Configs
  view: ConfigsView
  catalog: ConfigCatalog
  words: ChainWords
  current: ConfigProfileRead
  mac: boolean
  chains: ReadonlyArray<ConfigChain>
  problem: string | null
}): ChainBench {
  const { chain: picked } = useStore(view)
  const [edited, setEdited] = useState<Edited | null>(null)
  const [accepted, setAccepted] = useState<ReadonlySet<string>>(new Set())
  const savedOf = (id: string) => chains.find((chain) => chain.id === id)
  const own = edited && markOf(savedOf(edited.draft.id)) === edited.from ? edited.draft : null
  const chosen = chains.find(({ id }) => id === picked) ?? chains[0]
  const open = own ?? (chosen ? chainDraft(chosen) : null)
  const isNew = open !== null && !savedOf(open.id)
  const standingOf = (draft: ChainDraft, agreed: ReadonlySet<string>) =>
    chainStanding(draft, { read: current, catalog, bindings: words.bindings, mac, accepted: agreed })
  // What a saved bind does was agreed to when it was saved.
  const agreed = (id: string): ReadonlySet<string> => {
    const chain = savedOf(id)
    if (!chain) {
      return accepted
    }
    const standing = standingOf(chainDraft(chain), new Set())
    return "preview" in standing ? new Set([...accepted, ...standing.preview.risks]) : accepted
  }

  const save = (draft: ChainDraft) => {
    const { summary, editor } = saveChain(draft, chainTitle(draft, words), catalog)
    void configs.edit(summary, editor)
    const chain = configs.state.current
      ? readChains(configs.state.current).chains.find(({ id }) => id === draft.id)
      : undefined
    setEdited({ draft, from: markOf(chain) })
    view.set({ chain: draft.id })
  }
  const show = (draft: ChainDraft | null) => {
    setAccepted(new Set())
    setEdited(draft && { draft, from: markOf(undefined) })
  }
  return {
    chains,
    problem,
    open,
    isNew,
    words,
    standing: open && standingOf(open, agreed(open.id)),
    pick: (id) => {
      show(null)
      view.set({ chain: id })
    },
    create: () => show(newDraft(chains, toggleSettings(words.settings))),
    change: (patch) => {
      if (!open) {
        return
      }
      const draft = { ...open, ...patch }
      setEdited({ draft, from: markOf(savedOf(draft.id)) })
      if (standingOf(draft, agreed(draft.id)).phase === "ready") {
        save(draft)
      }
    },
    accept: () => {
      if (!open) {
        return
      }
      const standing = standingOf(open, new Set())
      if (standing.phase !== "ask") {
        return
      }
      setAccepted(new Set([...accepted, ...standing.preview.risks]))
      save(open)
    },
    remove: () => {
      if (!open) {
        return
      }
      show(null)
      if (isNew) {
        return
      }
      const { summary, editor } = deleteChain(open.id, chainTitle(open, words))
      void configs.edit(summary, editor)
      view.set({ chain: null })
    },
  }
}

export function ChainList({
  bench,
  current,
  disabled,
  mac,
}: {
  bench: ChainBench
  current: ConfigProfileRead
  disabled: boolean
  mac: boolean
}) {
  const { chains, problem, open, isNew, words } = bench
  const rows = [
    ...chains.map((chain) => ({
      draft: open?.id === chain.id ? open : chainDraft(chain),
      bound: isBound(chain, current),
    })),
    ...(open && isNew ? [{ draft: open, bound: true }] : []),
  ]
  return (
    <section aria-label="Advanced binds" className="shrink-0">
      <div className="flex items-center gap-2 ps-1.5 pbe-2">
        <h2 className="m-0 shrink-0 t-sec">Advanced binds</h2>
        <span className="flex-1 t-help">One key that does more than one thing.</span>
        <Button
          variant="quiet"
          className="-my-1"
          disabled={disabled || problem !== null || isNew}
          onClick={() => bench.create()}
        >
          <PlusIcon aria-hidden />
          New Bind
        </Button>
      </div>
      {problem !== null ? (
        <Banner role="status" icon={<InfoIcon aria-hidden />}>
          {problem}
        </Banner>
      ) : rows.length === 0 ? (
        <p className="m-0 px-1.5 t-help">
          None yet. A toggle, a cycle of messages, or several actions on one press start here.
        </p>
      ) : (
        <div className="flex flex-col gap-1 rounded-panel border border-border bg-card p-1">
          {rows.map(({ draft, bound }) => (
            <button
              key={draft.id}
              type="button"
              aria-pressed={open?.id === draft.id}
              onClick={() => bench.pick(draft.id)}
              className={cn(choiceRow, "min-h-12 gap-3 rounded-crate py-1.5 ps-3 pe-4")}
            >
              <KeyCap className="h-6.5 min-w-7.5">
                {draft.key === null ? "–" : keyName(draft.key, mac)}
              </KeyCap>
              <span className="flex min-w-0 flex-1 flex-col gap-0.5">
                <span className="truncate text-sm font-semibold">
                  {!isNew || draft.id !== open?.id || draft.name !== ""
                    ? chainTitle(draft, words)
                    : "New bind"}
                </span>
                <span className="truncate t-help">
                  {bound ? chainSummary(draft, words) : "Its key does something else now."}
                </span>
              </span>
              <Badge>{kindName(draft.kind)}</Badge>
            </button>
          ))}
        </div>
      )}
    </section>
  )
}

export function ChainEditor({
  bench,
  current,
  disabled,
  mac,
  className,
}: {
  bench: ChainBench
  current: ConfigProfileRead
  disabled: boolean
  mac: boolean
  className?: string
}) {
  const { open: draft, isNew, standing, words } = bench
  const [listening, setListening] = useState(false)
  const [refused, setRefused] = useState<string | null>(null)
  // A cycle writes many lines, so those stay closed until they are asked for.
  const [lines, setLines] = useState<boolean | null>(null)
  const heard = useEffectEvent((key: number | null) => {
    setListening(false)
    const reason = refusal(key, mac)
    setRefused(reason)
    if (reason === null) {
      bench.change({ key })
    }
  })
  useEffect(() => {
    if (!listening) {
      return
    }
    return listenForKeys(
      window,
      (press) => {
        heard(press.key)
        return true
      },
      () => setListening(false)
    )
  }, [listening])
  if (!draft || !standing) {
    return null
  }

  const title = isNew && draft.name === "" ? "New bind" : chainTitle(draft, words)
  const key = draft.key === null ? null : keyName(draft.key, mac)
  const part = "preview" in standing ? ownPart(draft, current) : null
  const linesOpen = lines ?? draft.kind !== "cycle"
  const settings = toggleSettings(words.settings)
  const { lead, parts, joiner } = presses(draft, words)
  return (
    <section aria-label={`Edit ${title}`} className={cn("flex flex-col gap-3", className)}>
      <div className="flex flex-col gap-0.75">
        <h2 className="m-0 text-xl leading-interface font-bold wrap-anywhere text-heading">{title}</h2>
        <span className="t-sub">
          {key === null ? "Advanced bind, no key chosen yet" : `Advanced bind on ${key}`}
        </span>
      </div>
      <Group className="shrink-0">
        <div className="flex min-h-11 items-center gap-3 px-5 py-2">
          <span className="flex-1 text-sm">Name</span>
          <CommitField
            aria-label="Name"
            className="w-50"
            maxLength={40}
            placeholder="Optional"
            disabled={disabled}
            value={draft.name}
            onCommit={(name) => bench.change({ name })}
          />
        </div>
        <div className="flex min-h-11 items-center gap-3 px-5 py-2">
          <span className="flex-1 text-sm">Key</span>
          <button
            type="button"
            disabled={disabled}
            aria-pressed={listening}
            aria-label={`Key for ${title}: ${key ?? "not chosen"}. Press to change`}
            onClick={() => {
              setRefused(null)
              setListening(true)
            }}
            className={cn(
              "flex h-7 w-23 cursor-pointer items-center justify-center rounded-field border border-input bg-field px-2 text-control font-semibold whitespace-nowrap outline-none focus-visible:outline-3 focus-visible:outline-ring/75 disabled:cursor-default disabled:opacity-45",
              listening && "border-ring text-brand"
            )}
          >
            {listening ? "Listening…" : (key ?? "Choose…")}
          </button>
        </div>
        <div className="flex flex-col gap-1.5 px-5 py-2.25">
          <div className="flex items-center justify-between gap-3">
            <span className="text-sm">Type</span>
            <Segments
              label="What a press does"
              value={draft.kind}
              options={chainKinds}
              disabled={disabled}
              onPick={(kind) => bench.change({ kind })}
            />
          </div>
          <span className="t-help">{chainKinds.find(({ value }) => value === draft.kind)?.detail}</span>
        </div>
      </Group>
      {refused !== null && (
        <Banner role="alert" icon={<InfoIcon aria-hidden />}>
          {refused}
        </Banner>
      )}
      {draft.kind === "several" && (
        <Steps
          kind="action"
          steps={draft.several}
          words={words}
          disabled={disabled}
          onChange={(several) => bench.change({ several })}
        />
      )}
      {draft.kind === "cycle" && (
        <Steps
          kind="step"
          steps={draft.cycle}
          words={words}
          disabled={disabled}
          onChange={(cycle) => bench.change({ cycle })}
        />
      )}
      {draft.kind === "toggle" && (
        <Group className="shrink-0">
          <div className="flex min-h-13 items-center gap-3 px-5 py-2">
            <span className="flex-1 text-sm">Turns on or off</span>
            <PopUp
              label="Turns on or off"
              className="max-w-55"
              disabled={disabled}
              value={
                settings.find(({ setting }) => setting.name.toLowerCase() === draft.setting.toLowerCase())
                  ?.setting.name ?? draft.setting
              }
              options={settings.map((spec) => ({ value: spec.setting.name, label: thing(spec) }))}
              onPick={(name) => {
                const spec = settings.find(({ setting }) => setting.name === name)
                if (spec) {
                  bench.change({ setting: name, values: toggleValues(spec) })
                }
              }}
            />
          </div>
        </Group>
      )}
      {parts.length > 0 && (
        <p className="m-0 flex flex-wrap gap-x-2 gap-y-1 rounded-well border border-input bg-muted px-4 py-3 text-control text-muted-foreground">
          <span>{lead}</span>
          {parts.map((part, index) => (
            <Fragment key={index}>
              {index > 0 && (
                <span aria-hidden={joiner !== "then"} className="text-tertiary">
                  {joiner}
                </span>
              )}
              <b
                className={cn(
                  "wrap-anywhere",
                  draft.kind === "cycle" && index === parts.length - 1
                    ? "font-normal"
                    : "font-semibold text-foreground"
                )}
              >
                {part}
              </b>
            </Fragment>
          ))}
        </p>
      )}
      {part &&
        chainNotes(part.issues, current.document.dialect).map((note) => (
          <p key={note} className="m-0 flex gap-2 px-1.5 t-help">
            <InfoIcon aria-hidden className="mbs-0.25 size-3.5 shrink-0" />
            {note}
          </p>
        ))}
      {part && (
        <div className="flex flex-col items-start gap-2">
          <Button
            variant="quiet"
            className="-ms-1"
            aria-expanded={linesOpen}
            onClick={() => setLines(!linesOpen)}
          >
            {linesOpen ? <ChevronDownIcon aria-hidden /> : <ChevronRightIcon aria-hidden />}
            Show the Lines
          </Button>
          {linesOpen && (
            <pre
              aria-label="What is written into the config"
              className="m-0 w-full rounded-well border border-input bg-sunken px-3 py-2.5 font-mono text-xs leading-help wrap-anywhere whitespace-pre-wrap text-address select-text"
            >
              {part.lines}
            </pre>
          )}
        </div>
      )}
      {standing.phase === "ask" && (
        <Banner role="alert" tone="tip" icon={<TriangleAlertIcon aria-hidden />}>
          <div className="flex flex-col items-start gap-2.5">
            {standing.reasons.map((reason) => (
              <span key={reason}>{reason}</span>
            ))}
            <Button disabled={disabled} onClick={() => bench.accept()}>
              Save Bind
            </Button>
          </div>
        </Banner>
      )}
      {standing.phase === "blocked" && (
        <Banner role="alert" tone="bad" icon={<TriangleAlertIcon aria-hidden />}>
          This bind can’t be saved. {standing.reasons.map((reason) => `${reason}.`).join(" ")}
        </Banner>
      )}
      <div className="mbs-auto flex items-center justify-between gap-3 pbs-1">
        <Button size="md" variant="danger" disabled={disabled && !isNew} onClick={() => bench.remove()}>
          {isNew ? "Discard" : "Delete Bind"}
        </Button>
        <span role="status" className="text-end t-help">
          {standing.phase === "missing"
            ? `Not saved yet. ${standing.reason}`
            : standing.phase === "ask" || standing.phase === "blocked"
              ? "Not saved yet"
              : "Saved as you go"}
        </span>
      </div>
    </section>
  )
}

/** What the last choice of an action list stands for: a command the player types. */
const typed = ":console"

function Steps({
  kind,
  steps,
  words,
  disabled,
  onChange,
}: {
  kind: "action" | "step"
  steps: ReadonlyArray<ChainStep>
  words: ChainWords
  disabled: boolean
  onChange: (steps: ReadonlyArray<ChainStep>) => void
}) {
  const actions = actionGroups
    .flatMap((group) => words.bindings.actions.filter((action) => action.group === group))
    .map(({ name, title }) => ({ value: name, label: title }))
  const only = kind === "action"
  const name = only ? "Action" : "Step"
  const set = (index: number, step: ChainStep) => onChange(steps.with(index, step))
  const move = (index: number, by: 1 | -1) => {
    const [step, other] = [steps[index], steps[index + by]]
    if (step && other) {
      onChange(steps.with(index, other).with(index + by, step))
    }
  }
  const pickKind = (index: number, next: ChainStepKind) =>
    set(index, { kind: next, text: next === "action" ? "gocrouch" : "" })
  return (
    <section aria-label={`${name}s`} className="shrink-0">
      <div className="flex items-center justify-between ps-1.5 pbe-2">
        <h3 className="m-0 t-sec">{name}s, in order</h3>
        <Button
          variant="quiet"
          className="-my-1"
          disabled={disabled}
          onClick={() =>
            onChange([...steps, only ? { kind: "action", text: "gocrouch" } : { kind: "say", text: "" }])
          }
        >
          <PlusIcon aria-hidden />
          Add {name}
        </Button>
      </div>
      <Group>
        {steps.map((step, index) => (
          <div key={index} className="flex min-h-11 flex-wrap items-center gap-2 py-2 ps-4 pe-3">
            <span
              aria-hidden
              className="w-3.5 shrink-0 text-control font-semibold text-tertiary tabular-nums"
            >
              {index + 1}
            </span>
            <span className="flex min-w-0 flex-1 items-center gap-2">
              {!only && (
                <PopUp
                  label={`Step ${index + 1} action`}
                  value={step.kind}
                  options={stepKinds}
                  disabled={disabled}
                  className="max-w-45 shrink-0"
                  onPick={(next) => pickKind(index, next)}
                />
              )}
              {step.kind === "action" ? (
                <PopUp
                  label={`${name} ${index + 1}`}
                  value={step.text}
                  options={only ? [...actions, { value: typed, label: "Console command…" }] : actions}
                  disabled={disabled}
                  onPick={(text) =>
                    set(index, text === typed ? { kind: "console", text: "" } : { kind: "action", text })
                  }
                />
              ) : (
                <CommitField
                  aria-label={`${name} ${index + 1} text`}
                  placeholder={step.kind === "console" ? "Command" : "Text"}
                  className={cn("min-w-0 flex-1", step.kind === "console" && "font-mono text-xs")}
                  disabled={disabled}
                  value={step.text}
                  onCommit={(text) => set(index, { ...step, text })}
                />
              )}
            </span>
            <span className="flex shrink-0">
              <Button
                variant="icon"
                size="icon-sm"
                disabled={disabled || index === 0}
                aria-label={`Move ${name.toLowerCase()} ${index + 1} up`}
                onClick={() => move(index, -1)}
              >
                <ArrowUpIcon aria-hidden />
              </Button>
              <Button
                variant="icon"
                size="icon-sm"
                disabled={disabled || index === steps.length - 1}
                aria-label={`Move ${name.toLowerCase()} ${index + 1} down`}
                onClick={() => move(index, 1)}
              >
                <ArrowDownIcon aria-hidden />
              </Button>
              <Button
                variant="icon"
                size="icon-sm"
                disabled={disabled || steps.length === 1}
                aria-label={`Remove ${name.toLowerCase()} ${index + 1}`}
                onClick={() => onChange(steps.toSpliced(index, 1))}
              >
                <CircleMinusIcon aria-hidden />
              </Button>
            </span>
          </div>
        ))}
      </Group>
    </section>
  )
}
