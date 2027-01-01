import { isHtmlElement } from "@/lib/targets.ts"
import { cn } from "cn"
import { InfoIcon, SearchIcon, TriangleAlertIcon, XIcon } from "lucide-react"
import { useEffect, useEffectEvent, useMemo, useRef, useState } from "react"
import type { ReactNode } from "react"

import { ChainEditor, ChainList, useChains } from "@/components/configs-chains"
import { Segments } from "@/components/configs-parts"
import { VisualBinds } from "@/components/configs-visual"
import { Banner, Empty, Group } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { isReservedKey } from "@/core/bindings"
import type { ConfigBindings, ConfigBindingEntry, ConfigBindingRow, ConfigBindingSlot } from "@/core/bindings"
import { chainDraft } from "@/core/chain-draft"
import type { ConfigCatalog } from "@/core/config-catalog"
import type { ConfigProfileRead } from "@/core/profile"
import type { ConfigSettingsList } from "@/core/settings-list"
import { escapeNote } from "@/lib/browser-notes.ts"
import type { Configs } from "@/lib/configs"
import {
  actionGroups,
  actionRows,
  bindingsOf,
  changeKey,
  keyName,
  otherEntries,
  refusal,
  roleNames,
  sharedKeys,
} from "@/lib/configs-binds"
import type { BindRules, KeyChange, KeyPlace } from "@/lib/configs-binds"
import { listenForKeys } from "@/lib/configs-capture"
import { chainOn, chainTitle, readChains } from "@/lib/configs-chains"
import type { ChainWords } from "@/lib/configs-chains"
import type { ConfigsData } from "@/lib/configs-data"
import type { GameKeys } from "@/lib/configs-game-keys"
import type { KeyboardStore } from "@/lib/configs-keyboard-store"
import type { ConfigsView } from "@/lib/configs-view"
import { useStore } from "@/lib/use-store"
import { useWide } from "@/lib/use-wide"
import { wordsOf } from "@/lib/storage-words.ts"

/* A loadout's keys: a list of what the game can do with the keys for it, or a drawing of the keyboard and the mouse.
   A new key is pressed, never typed. */

export function BindsSwitch({ view }: { view: ConfigsView }) {
  const { binds } = useStore(view)
  return (
    <Segments
      large
      label="Show binds as"
      value={binds}
      options={[
        { value: "list", label: "List" },
        { value: "visual", label: "Visual" },
      ]}
      onPick={(next) => view.set({ binds: next })}
    />
  )
}

/** A key that runs something else already, until the player says what it should do. */
interface Clash {
  readonly place: KeyPlace
  readonly key: number
  readonly entry: ConfigBindingEntry
  readonly canShare: boolean
}

export interface KeyChanger {
  /** The place that waits for a key. */
  readonly waiting: KeyPlace | null
  /** Why the last key was not taken. */
  readonly note: string | null
  readonly clash: Clash | null
  listen(place: KeyPlace): void
  clear(place: KeyPlace): void
  settle(choice: "only" | "both" | "keep"): void
}

export const samePlace = (left: KeyPlace | null, right: KeyPlace): boolean =>
  JSON.stringify(left) === JSON.stringify(right)

function useKeyChanger({
  configs,
  rules,
  current,
  mac,
  onChanged,
}: {
  configs: Configs
  rules: BindRules
  current: ConfigProfileRead
  mac: boolean
  onChanged: (key: number | null) => void
}): KeyChanger {
  const [waiting, setWaiting] = useState<KeyPlace | null>(null)
  const [note, setNote] = useState<string | null>(null)
  const [clash, setClash] = useState<Clash | null>(null)

  const save = ({ summary, editor }: KeyChange, key: number | null) => {
    void configs.edit(summary, editor).then(() => {
      if (!configs.state.failure) {
        onChanged(key)
      }
    })
  }
  const change = (place: KeyPlace, key: number | null, both?: boolean) => {
    try {
      const next = changeKey(current, rules, place, key, both)
      if (next.conflict && key !== null && both === undefined) {
        setClash({ place, key, entry: next.conflict, canShare: next.canShare })
      } else {
        save(next, key)
      }
    } catch (error) {
      setNote(wordsOf(error, "This key can’t be used here."))
    }
  }
  const heard = useEffectEvent((key: number | null) => {
    const place = waiting
    if (!place) {
      return
    }
    setWaiting(null)
    const refused = refusal(key, mac)
    setNote(refused)
    if (refused === null) {
      change(place, key)
    }
  })
  useEffect(() => {
    if (!waiting) {
      return
    }
    return listenForKeys(
      window,
      (press) => {
        heard(press.key)
        return true
      },
      () => setWaiting(null)
    )
  }, [waiting])

  return {
    waiting,
    note,
    clash,
    listen: (place) => {
      setNote(null)
      setClash(null)
      setWaiting(place)
    },
    clear: (place) => {
      setNote(null)
      setClash(null)
      change(place, null)
    },
    settle: (choice) => {
      setClash(null)
      if (clash && choice !== "keep") {
        change(clash.place, clash.key, choice === "both")
      }
    },
  }
}

export function Binds({
  configs,
  view,
  data,
  list,
  gameKeys,
  keyboard,
  current,
  running,
}: {
  configs: Configs
  view: ConfigsView
  data: ConfigsData
  list: ConfigSettingsList
  gameKeys: GameKeys
  keyboard: KeyboardStore
  current: ConfigProfileRead
  running: boolean
}) {
  const { binds } = useStore(view)
  const { mac } = useStore(keyboard)
  const { phase, keys } = useStore(gameKeys)
  const { document } = current
  const rules = useMemo(() => ({ catalog: data.catalog, gameKeys: keys }), [data, keys])
  const bindings = useMemo(() => bindingsOf(document, rules), [document, rules])
  useEffect(() => void gameKeys.look(document.dialect), [gameKeys, document.dialect])
  // A file that begins with "unbindall", as the game writes it, leaves nothing to the game.
  const unseen = phase === "missing" && !document.commands.some(({ kind }) => kind === "unbindall")
  const changer = useKeyChanger({
    configs,
    rules,
    current,
    mac,
    onChanged: (key) => {
      if (key !== null) {
        view.set({ chosen: { key, code: null } })
      }
    },
  })
  const { clash, note } = changer

  const wanted = clash && titleOfPlace(bindings, clash.place, mac)
  const messages = (
    <>
      {clash && wanted !== null && (
        <Banner role="alert" tone="tip" icon={<TriangleAlertIcon aria-hidden />} className="shrink-0">
          <div className="flex flex-col gap-2.5">
            <span>
              {keyName(clash.key, mac)} already does “{bindings.titleOf(clash.entry)}”
              {clash.entry.fromGame && ", which the game set by itself"}. Use it for “{wanted}” instead
              {clash.canShare && ", or for both in one press"}?
            </span>
            <div className="flex flex-wrap gap-2">
              <Button autoFocus onClick={() => changer.settle("only")}>
                Keep {keyName(clash.key, mac)} for {wanted} Only
              </Button>
              {clash.canShare && <Button onClick={() => changer.settle("both")}>Keep Both</Button>}
              <Button variant="quiet" onClick={() => changer.settle("keep")}>
                Cancel
              </Button>
            </div>
          </div>
        </Banner>
      )}
      {unseen && (
        <Banner role="status" icon={<InfoIcon aria-hidden />} className="shrink-0">
          The game adds its own keys to this loadout until it has run with it once. They show here when your
          game files are in this browser.
        </Banner>
      )}
      {note && (
        <Banner role="alert" icon={<InfoIcon aria-hidden />} className="shrink-0">
          {note}
        </Banner>
      )}
    </>
  )
  const owned = useMemo(() => readChains(current), [current])
  const words = useMemo(() => ({ bindings, settings: list }), [bindings, list])
  /** The advanced bind on a key, by its id and its name. */
  const chainNamed = (key: number) => {
    const chain = chainOn(key, owned, current)
    return chain && { id: chain.id, title: chainTitle(chainDraft(chain), words) }
  }
  const shared = { bindings, rules, changer, running, mac, chainNamed }
  return binds === "list" ? (
    <List
      bindings={bindings}
      changer={changer}
      running={running}
      mac={mac}
      configs={configs}
      view={view}
      catalog={data.catalog}
      words={words}
      current={current}
      owned={owned}
    >
      {messages}
    </List>
  ) : (
    <VisualBinds {...shared} configs={configs} view={view} keyboard={keyboard} current={current}>
      {messages}
    </VisualBinds>
  )
}

function titleOfPlace(bindings: ConfigBindings, place: KeyPlace, mac: boolean): string {
  if (place.kind === "slot") {
    return bindings.action(place.action)?.title ?? place.action
  }
  const entry = bindings.entry(place.key)
  return entry ? bindings.titleOf(entry) : keyName(place.key, mac)
}

function List({
  bindings,
  changer,
  running,
  mac,
  configs,
  view,
  catalog,
  words,
  current,
  owned,
  children,
}: {
  bindings: ConfigBindings
  changer: KeyChanger
  running: boolean
  mac: boolean
  configs: Configs
  view: ConfigsView
  catalog: ConfigCatalog
  words: ChainWords
  current: ConfigProfileRead
  owned: ReturnType<typeof readChains>
  children: ReactNode
}) {
  const wide = useWide()
  const bench = useChains({ configs, view, catalog, words, current, mac, ...owned })
  const [query, setQuery] = useState("")
  const search = useRef<HTMLInputElement>(null)
  const groups = actionGroups
    .map((group) => ({ group, rows: actionRows(bindings, group, query, mac) }))
    .filter(({ rows }) => rows.length > 0)
  const others = otherEntries(bindings, query, mac).filter(({ key }) => !chainOn(key, owned, current))
  const editor = (className: string) =>
    bench.open && (
      <ChainEditor
        key={bench.open.id}
        bench={bench}
        current={current}
        disabled={running}
        mac={mac}
        className={className}
      />
    )

  useEffect(() => {
    const find = (event: KeyboardEvent) => {
      if (
        event.key !== "/" ||
        event.metaKey ||
        event.ctrlKey ||
        event.altKey ||
        document.querySelector("[role=dialog], [role=alertdialog]")
      ) {
        return
      }
      if (isHtmlElement(event.target) && event.target.matches("input, textarea")) {
        return
      }
      event.preventDefault()
      search.current?.focus()
    }
    addEventListener("keydown", find)
    return () => removeEventListener("keydown", find)
  }, [])

  return (
    <div className="flex min-h-0 flex-1 gap-5">
      <section aria-label="Binds" className="flex min-h-0 min-w-0 flex-1 flex-col gap-4">
        <label className="flex h-9 shrink-0 items-center gap-2 rounded-capsule border border-input bg-sunken px-3.5 has-focus-visible:outline-3 has-focus-visible:outline-ring/75">
          <SearchIcon aria-hidden className="size-3.75 text-tertiary" />
          <input
            ref={search}
            type="search"
            aria-label="Find an action or key"
            placeholder="Find an action or key"
            autoComplete="off"
            spellCheck={false}
            value={query}
            onChange={(event) => setQuery(event.target.value)}
            className="min-w-0 flex-1 appearance-none border-0 bg-transparent p-0 text-control text-foreground outline-none placeholder:text-tertiary"
          />
          <kbd aria-hidden className="font-sans text-xs text-hint">
            /
          </kbd>
        </label>
        {children}
        <div className="flex min-h-0 flex-1 flex-col gap-4 overflow-y-auto pbe-2">
          {query.trim() === "" && <ChainList bench={bench} current={current} disabled={running} mac={mac} />}
          {query.trim() === "" && !wide && editor("shrink-0")}
          {groups.map(({ group, rows }, index) => (
            <section key={group} aria-label={roleNames[group]}>
              <div className="flex gap-2 ps-1.5 pe-5 pbe-2">
                <h2 className="t-sec m-0 flex-1">{roleNames[group]}</h2>
                {index === 0 &&
                  ["Primary", "Second"].map((title) => (
                    <span key={title} aria-hidden className="t-label w-23 text-center">
                      {title}
                    </span>
                  ))}
              </div>
              <Group>
                {rows.map((row) => (
                  <ActionRow
                    key={row.action.name}
                    row={row}
                    own={row.keys.filter((key) => bindings.entry(key)?.fromGame)}
                    shared={sharedKeys(bindings, row.action.name)}
                    advanced={(key) => chainOn(key, owned, current) !== null}
                    changer={changer}
                    running={running}
                    mac={mac}
                  />
                ))}
              </Group>
            </section>
          ))}
          {others.length > 0 && (
            <section aria-label="Other binds">
              <h2 className="t-sec m-0 px-1.5 pbe-2">Other binds</h2>
              <Group>
                {others.map((entry) => (
                  <div key={entry.key} className="flex min-h-11 items-center gap-2 px-5 py-2">
                    <span className="flex min-w-0 flex-1 flex-col gap-0.5">
                      <span className="truncate text-sm">
                        {isReservedKey(entry.key) ? "Opens the console" : bindings.titleOf(entry)}
                      </span>
                      {entry.fromGame && <span className="t-help">{ownWords(null, 1)}</span>}
                      {bindings.titleOf(entry) !== entry.text && (
                        <span className="truncate font-mono text-xs text-tertiary">{entry.text}</span>
                      )}
                    </span>
                    <KeyChip
                      place={{ kind: "move", key: entry.key }}
                      bound={entry.key}
                      own={entry.fromGame}
                      title={bindings.titleOf(entry)}
                      name="Key"
                      changer={changer}
                      disabled={running || isReservedKey(entry.key)}
                      mac={mac}
                    />
                    <Button
                      className="w-23"
                      disabled={running || isReservedKey(entry.key)}
                      aria-label={`Clear ${keyName(entry.key, mac)}`}
                      onClick={() => changer.clear({ kind: "move", key: entry.key })}
                    >
                      Clear
                    </Button>
                  </div>
                ))}
              </Group>
            </section>
          )}
          {groups.length === 0 && others.length === 0 && (
            <Empty title="Nothing found">
              <p className="t-sub m-0">No action or key matches. Try a word like “lean” or a key like “F”.</p>
            </Empty>
          )}
        </div>
        <p
          role="status"
          className={cn("t-help m-0 min-h-4 shrink-0 px-1.5", changer.waiting && "text-brand")}
        >
          {changer.waiting
            ? "Press a key or click a mouse button. Esc cancels."
            : `Choose a key to change it. ${escapeNote(navigator)}`}
        </p>
      </section>
      {wide && editor("w-105 shrink-0 overflow-y-auto")}
    </div>
  )
}

function ActionRow({
  row: { action, keys },
  own,
  shared,
  advanced,
  changer,
  running,
  mac,
}: {
  row: ConfigBindingRow
  own: ReadonlyArray<number>
  shared: ReadonlyArray<number>
  advanced: (key: number) => boolean
  changer: KeyChanger
  running: boolean
  mac: boolean
}) {
  const names = (list: ReadonlyArray<number>) => list.map((key) => keyName(key, mac)).join(", ")
  const chained = shared.filter(advanced)
  const others = shared.filter((key) => !advanced(key))
  const slots: ReadonlyArray<readonly [ConfigBindingSlot, string]> = [
    ["primary", "Primary key"],
    ["secondary", "Second key"],
  ]
  return (
    <div className="flex min-h-11 items-center gap-2 px-5 py-2">
      <span className="flex min-w-0 flex-1 flex-col">
        <span className="text-sm" title={action.summary}>
          {action.title}
        </span>
        {own.length > 0 && (
          <span className="t-help">
            {ownWords(own.length === keys.length ? null : own.map((key) => keyName(key, mac)), own.length)}
          </span>
        )}
        {keys.length > 2 && (
          <span className="t-help">
            Also{" "}
            {keys
              .slice(2)
              .map((key) => keyName(key, mac))
              .join(", ")}
          </span>
        )}
        {chained.length > 0 && <span className="t-help">Also on {names(chained)}, in an advanced bind</span>}
        {others.length > 0 && (
          <span className="t-help">
            Also on {names(others)}, together with something else. See Other binds.
          </span>
        )}
      </span>
      {slots.map(([slot, name], index) => (
        <KeyChip
          key={slot}
          place={{ kind: "slot", action: action.name, slot }}
          bound={keys[index] ?? null}
          own={own.includes(keys[index] ?? 0)}
          title={action.title}
          name={name}
          changer={changer}
          disabled={running}
          mac={mac}
          clearable
        />
      ))}
    </div>
  )
}

/** Which of an action's keys the game set. `named` is null when it set them all. */
const ownWords = (named: ReadonlyArray<string> | null, count: number): string =>
  named === null
    ? count === 1
      ? "The game’s own key"
      : "The game’s own keys"
    : `${named.join(" and ")} ${count === 1 ? "is the game’s own key" : "are the game’s own keys"}`

function KeyChip({
  place,
  bound,
  own = false,
  title,
  name,
  changer,
  disabled,
  mac,
  clearable = false,
}: {
  place: KeyPlace
  bound: number | null
  /** The game set it, and the loadout leaves it so. */
  own?: boolean
  title: string
  name: string
  changer: KeyChanger
  disabled: boolean
  mac: boolean
  clearable?: boolean
}) {
  const listening = samePlace(changer.waiting, place)
  const shown = bound === null ? "none" : keyName(bound, mac)
  return (
    <span className="group/chip relative flex shrink-0">
      <button
        type="button"
        disabled={disabled}
        aria-label={`${name} for ${title}: ${shown}${own ? ", the game’s own key" : ""}. Press to change`}
        aria-pressed={listening}
        onClick={() => changer.listen(place)}
        className={cn(
          "flex h-7 w-23 cursor-pointer items-center justify-center rounded-field border border-input bg-field px-2 text-control font-semibold whitespace-nowrap outline-none focus-visible:outline-3 focus-visible:outline-ring/75 disabled:cursor-default disabled:opacity-45",
          bound === null && "border-dashed bg-transparent font-medium text-tertiary",
          own && "font-medium text-muted-foreground",
          listening && "border-ring text-brand"
        )}
      >
        {listening ? "Listening…" : bound === null ? "Add" : keyName(bound, mac)}
      </button>
      {clearable && bound !== null && !listening && !disabled && (
        <button
          type="button"
          aria-label={`Clear ${shown} from ${title}`}
          onClick={() => changer.clear(place)}
          className="absolute -inset-e-1.5 -inset-bs-1.5 flex size-4.5 cursor-pointer items-center justify-center rounded-full border border-button-stroke bg-popover text-muted-foreground opacity-0 outline-none group-hover/chip:opacity-100 hover:text-heading focus-visible:opacity-100 focus-visible:outline-3 focus-visible:outline-ring/75"
        >
          <XIcon aria-hidden className="size-2.5" />
        </button>
      )}
    </span>
  )
}
