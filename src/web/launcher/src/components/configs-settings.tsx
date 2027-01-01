import { switchLook } from "@/components/controls"
import { Switch } from "@/components/ui/switch"
import { cn } from "cn"
import {
  ChevronRightIcon,
  CodeIcon,
  LightbulbIcon,
  LockIcon,
  PencilIcon,
  TriangleAlertIcon,
} from "lucide-react"
import { useMemo } from "react"
import type { ReactNode } from "react"

import { GuidedControl } from "@/components/configs-controls"
import { groupBlurb, groupIcon } from "@/components/configs-groups"
import { Diamond, GroupHeading, PopUp, Segments, railRow } from "@/components/configs-parts"
import { ExpertRow } from "@/components/configs-setting"
import { TextEditor } from "@/components/configs-text"
import { Banner, Empty, Group, Row, Status } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { displaySetting } from "@/core/config-values"
import type { ConfigSettingSpec } from "@/core/config-values"
import type { ConfigProfileRead } from "@/core/profile"
import type { ConfigSettingsList } from "@/core/settings-list"
import { isChanged } from "@/core/settings-list"
import type { Configs } from "@/lib/configs"
import type { ConfigsData } from "@/lib/configs-data"
import {
  pictureEffects,
  setPictureEffects,
  RuleBook,
  rulesetTitle,
  setSetting,
  settingState,
} from "@/lib/configs-settings"
import type { Change } from "@/lib/configs-settings"
import type { ConfigsView } from "@/lib/configs-view"
import { useStore } from "@/lib/use-store"
import { wordsOf } from "@/lib/storage-words.ts"

/* A loadout's settings. Guided has the few that matter, in plain words. Expert has all of them, with the rules to check
   against, another loadout to compare with, and the whole loadout as text. */

const nobody = "nobody"
const noRules = "none"
const count = (number: number): string => `${number} ${number === 1 ? "setting" : "settings"}`

interface Props {
  configs: Configs
  view: ConfigsView
  data: ConfigsData
  list: ConfigSettingsList
  current: ConfigProfileRead
  running: boolean
}

export function LevelSwitch({ view }: { view: ConfigsView }) {
  const { level } = useStore(view)
  return (
    <Segments
      large
      label="Detail level"
      value={level}
      options={[
        { value: "guided", label: "Guided" },
        { value: "expert", label: "Expert" },
      ]}
      onPick={(next) => view.set({ level: next, found: null })}
    />
  )
}

const filters = [
  ["changed", "Changed", PencilIcon],
  ["locked", "Locked", LockIcon],
] as const

export function Settings(props: Props) {
  const { configs, view, data, list, current } = props
  const { level, group, filter, text, rules: chosen } = useStore(view)
  const { dialect } = current.document
  const ruleset = chosen[dialect]
  const rules = useMemo(
    () => (ruleset === null ? null : new RuleBook(data.rules, data.catalog, dialect, ruleset)),
    [data, dialect, ruleset]
  )
  const change = ({ summary, editor }: Change) => configs.edit(summary, editor)
  const expert = level === "expert"
  const changed = list.specs.filter((spec) => !spec.launcherOwned && isChanged(spec, current.document))
  const counts = {
    changed: changed.length,
    locked: list.specs.filter((spec) => settingState(spec, current).locked).length,
  }

  return (
    <div className="flex min-h-0 flex-1 items-stretch gap-6 max-xl:gap-4 @max-xl/page:flex-col @max-xl/page:gap-3">
      <div className="hidden px-1 @max-xl/page:block">
        <PopUp
          label={expert ? "Setting group or filter" : "Setting group"}
          placeholder="All settings as text"
          value={expert && text ? null : expert && filter !== null ? `only ${filter}` : group}
          options={[
            ...data.catalog.data.groups.map(({ id, title }) => ({ value: id, label: title })),
            ...(expert
              ? filters.map(([id, title]) => ({ value: `only ${id}`, label: `${title} (${counts[id]})` }))
              : []),
          ]}
          onPick={(picked) => {
            const only = filters.find(([id]) => picked === `only ${id}`)?.[0] ?? null
            view.set({ ...(only === null && { group: picked }), filter: only, text: false, found: null })
          }}
        />
      </div>
      <nav
        aria-label={expert ? "Setting groups and filters" : "Setting groups"}
        className="-m-1 flex w-46 shrink-0 flex-col gap-1 overflow-y-auto p-1 max-xl:w-40 @max-xl/page:hidden"
      >
        {data.catalog.data.groups.map(({ id, title }) => {
          const Icon = groupIcon(id)
          return (
            <button
              key={id}
              type="button"
              className={railRow}
              aria-current={id === group && !(expert && (filter !== null || text)) ? "true" : undefined}
              onClick={() => view.set({ group: id, filter: null, text: false, found: null })}
            >
              <Icon aria-hidden />
              {title}
            </button>
          )
        })}
        {expert && (
          <>
            <hr className="mx-3 mbs-2.5 mbe-3 h-px w-auto border-0 bg-separator" />
            <span className="px-3 pbe-1.5 t-label">Filters</span>
            {filters.map(([id, title, Icon]) => (
              <button
                key={id}
                type="button"
                className={railRow}
                aria-pressed={filter === id && !text}
                onClick={() =>
                  view.set({ filter: filter === id && !text ? null : id, text: false, found: null })
                }
              >
                <Icon aria-hidden />
                {title}
                <span className="ms-auto text-xs font-normal text-tertiary tabular-nums">{counts[id]}</span>
              </button>
            ))}
          </>
        )}
      </nav>
      {expert ? (
        <Expert {...props} rules={rules} changed={changed} onChange={change} />
      ) : (
        <Guided {...props} rules={rules} onChange={(edit) => void change(edit)} />
      )}
    </div>
  )
}

function PictureEffects({
  current,
  running,
  onChange,
}: Pick<Props, "current" | "running"> & { onChange: (edit: Change) => void }) {
  const state = pictureEffects(current)
  const detail = state.locked
    ? "Unlock the picture effects in Expert to change them together."
    : (state.mixed ? "Some are on. " : "") +
      "Glow, heat haze and soft smoke edges. Turn them off if the game feels slow."
  return (
    <Row title="Picture effects" detail={detail} wraps>
      <Switch
        className={switchLook}
        aria-label="Picture effects"
        disabled={running || state.locked}
        checked={state.on}
        onCheckedChange={(on) => onChange(setPictureEffects(on))}
      />
    </Row>
  )
}

function Guided({
  view,
  data,
  list,
  current,
  running,
  rules,
  onChange,
}: Props & { rules: RuleBook | null; onChange: (change: Change) => void }) {
  const { group } = useStore(view)
  const { document, metadata } = current
  const title = data.catalog.data.groups.find(({ id }) => id === group)?.title ?? ""
  const all = list.specs.filter(({ setting }) => setting.group === group).length
  return (
    <section aria-label={title} className="flex min-h-0 flex-1 flex-col gap-3 overflow-y-auto">
      <GroupHeading title={title} detail={groupBlurb(group)}>
        <Button
          variant="quiet"
          onClick={() => view.set({ level: "expert", filter: null, text: false, found: null })}
        >
          Show All {all} in Expert
          <ChevronRightIcon aria-hidden />
        </Button>
      </GroupHeading>
      <Group className="shrink-0">
        {group === "gfx" && <PictureEffects current={current} running={running} onChange={onChange} />}
        {list.guided(group).map((spec) => {
          const state = settingState(spec, current)
          const words = guidedWords(spec, metadata.dpi)
          const rule = rules?.view(spec, state.raw)
          const fix = rule?.issue ? (rules?.fix(spec, state.value) ?? null) : null
          return (
            <div key={spec.setting.name}>
              <Row title={words.title} detail={words.detail} wraps>
                <div className="flex shrink-0 items-center gap-3">
                  <GuidedControl
                    spec={spec}
                    state={state}
                    document={document}
                    dpi={metadata.dpi}
                    disabled={running}
                    onSet={(value) => onChange(setSetting(spec, value))}
                  />
                </div>
              </Row>
              {rule?.issue && rules && (
                <Banner tone="tip" icon={<LightbulbIcon aria-hidden />} className="mx-5 mbe-3.5 items-center">
                  <div className="flex items-center gap-3">
                    <span className="flex-1">
                      {rules.title}: {rule.issue}
                    </span>
                    {fix !== null && (
                      <Button disabled={running} onClick={() => onChange(setSetting(spec, fix))}>
                        Use {displaySetting(spec, fix)}
                      </Button>
                    )}
                  </div>
                </Banner>
              )}
            </div>
          )
        })}
      </Group>
      <p className="m-0 px-1.5 t-help">
        Changes save to this loadout as you make them. Undo anytime from History.
      </p>
    </section>
  )
}

/** The words for a setting whose own summary says too little about a browser or about what the control shows. */
function guidedWords({ setting: { name, title, summary } }: ConfigSettingSpec, dpi: number | null) {
  if (name === "m_pitch") {
    return { title: "Invert up and down", detail: "Moving the mouse forward looks down." }
  }
  if (name === "in_rawmouse") {
    return {
      title,
      detail:
        "Uses your mouse directly, without the pointer acceleration of your system. Works in Chrome, Brave and Edge; other browsers always add it.",
    }
  }
  if (name === "sensitivity") {
    return {
      title,
      detail:
        dpi === null
          ? `${summary} Enter your mouse’s DPI in Binds to see the distance.`
          : `Worked out from the ${dpi} DPI you entered in Binds.`,
    }
  }
  return { title, detail: summary }
}

const names = (specs: ReadonlyArray<ConfigSettingSpec>) =>
  new Set(specs.map(({ setting }) => setting.name.toLowerCase()))

function Expert({
  configs,
  view,
  data,
  list,
  current,
  running,
  rules,
  changed,
  onChange,
}: Props & {
  rules: RuleBook | null
  changed: ReadonlyArray<ConfigSettingSpec>
  onChange: (change: Change) => Promise<void | null>
}) {
  const { group, filter, text, compare, rules: chosen, found } = useStore(view)
  const { loadouts, saving } = useStore(configs)
  const { document, metadata, profile } = current
  const { dialect } = document
  const sections = useMemo(
    () => list.expert(group, filter ?? "group", "", document, metadata),
    [list, group, filter, document, metadata]
  )
  const broken = useMemo(() => rules?.broken(list.specs, document) ?? [], [rules, list, document])

  const titleOf = (id: string) => data.catalog.data.groups.find((known) => known.id === id)?.title ?? id
  const others = loadouts.filter(({ id, problem }) => id !== profile.id && problem === null)
  const other = compare?.partial || others.some(({ id }) => id === compare?.id) ? compare : null
  const shown = sections.reduce((sum, { specs }) => sum + specs.length, 0)
  const own = new Set(changed)
  const lines = text ? document.commands.length : 0
  const heading = text
    ? {
        title: "All settings as text",
        detail: "Every setting of this loadout, line by line, as the game reads it.",
        count: `${lines} ${lines === 1 ? "line" : "lines"}`,
      }
    : filter === "changed"
      ? {
          title: "Changed",
          detail: "Settings that differ from the game’s defaults, in every group.",
          count: count(shown),
        }
      : filter === "locked"
        ? {
            title: "Locked",
            detail: "Imports and Check-up leave these settings as they are.",
            count: count(shown),
          }
        : {
            title: titleOf(group),
            detail: groupBlurb(group),
            count: `${count(shown)} · ${sections.flatMap(({ specs }) => specs).filter((spec) => own.has(spec)).length} changed`,
          }

  const compareWith = async (id: string) => {
    if (id === nobody) {
      return view.set({ compare: null })
    }
    try {
      const read = await configs.peek(id)
      view.set({ compare: { id, name: read.metadata.displayName, document: read.document } })
    } catch (error) {
      configs.tell(wordsOf(error, "This loadout can’t be read."))
    }
  }

  return (
    <section
      aria-label="Settings"
      className="flex min-h-0 min-w-0 flex-1 flex-col gap-3 @max-xl/page:overflow-y-auto"
    >
      <div
        role="toolbar"
        aria-label="Expert tools"
        className="flex shrink-0 flex-wrap items-center gap-2 px-1.5"
      >
        <span aria-hidden className="t-sec">
          Rules
        </span>
        <PopUp
          label="Rules to check against"
          value={chosen[dialect] ?? noRules}
          options={[
            ...data.rules.data.rulesets
              .filter(({ mode }) => mode === dialect)
              .map(({ id, title }) => ({ value: id, label: rulesetTitle(title) })),
            { value: noRules, label: "No rules" },
          ]}
          onPick={(id) => view.set({ rules: { ...chosen, [dialect]: id === noRules ? null : id } })}
        />
        {rules &&
          (broken.length > 0 ? (
            <Status tone="bad" icon={<TriangleAlertIcon aria-hidden />} className="ms-1">
              {broken.length === 1 ? "1 setting breaks" : `${broken.length} settings break`} {rules.title}
            </Status>
          ) : (
            <Status className="ms-1">Follows {rules.title}</Status>
          ))}
        <span aria-hidden className="mx-2 h-5 w-px bg-separator" />
        <span aria-hidden className="t-sec">
          Compare with
        </span>
        <PopUp
          label="Compare with"
          value={other?.id ?? nobody}
          options={[
            { value: nobody, label: "Nobody" },
            ...(compare?.partial ? [{ value: compare.id, label: `${compare.name}’s setup` }] : []),
            ...others.map(({ id, displayName }) => ({ value: id, label: displayName })),
          ]}
          onPick={(id) => {
            if (id !== other?.id) {
              void compareWith(id)
            }
          }}
          before={other && <Diamond />}
        />
        <span className="flex-1" />
        <Button
          aria-pressed={text}
          className="aria-pressed:border-selection-stroke aria-pressed:bg-selection aria-pressed:text-brand"
          onClick={() => view.set({ text: !text, filter: null, found: null })}
        >
          <CodeIcon aria-hidden />
          Edit as Text
        </Button>
      </div>
      <GroupHeading title={heading.title} detail={heading.detail}>
        <span className="shrink-0 t-help whitespace-nowrap tabular-nums">{heading.count}</span>
      </GroupHeading>
      {text ? (
        <TextEditor
          key={profile.id}
          profileId={profile.id}
          saving={saving}
          document={document}
          catalog={data.catalog}
          disabled={running}
          changed={names(changed)}
          broken={names(broken)}
          onChange={async (change) => {
            const result = await onChange(change)
            if (result === null) {
              await configs.refresh()
            }
            return result
          }}
        />
      ) : (
        <Rows grouped={filter !== null}>
          {sections.map(({ group: id, specs }) => (
            <section key={id} aria-label={titleOf(id)}>
              {filter !== null && (
                <h3 className="m-0 flex justify-between px-1.5 pbe-2 t-sec">
                  {titleOf(id)}
                  <span className="t-help font-normal tabular-nums">{count(specs.length)}</span>
                </h3>
              )}
              <Group>
                {specs.map((spec) => (
                  <ExpertRow
                    key={spec.setting.name}
                    spec={spec}
                    current={current}
                    dialect={dialect}
                    rules={rules}
                    compare={other}
                    disabled={running}
                    found={spec.setting.name === found}
                    onChange={(change) => void onChange(change)}
                  />
                ))}
              </Group>
            </section>
          ))}
          {sections.length === 0 && (
            <Empty title="All clear">
              <p className="m-0 max-w-100 t-sub">
                {filter === "locked"
                  ? "Nothing is locked. Lock a setting to keep imports and Check-up away from it."
                  : "Everything here matches the game’s defaults."}
              </p>
            </Empty>
          )}
        </Rows>
      )}
    </section>
  )
}

function Rows({ grouped, children }: { grouped: boolean; children: ReactNode }) {
  return (
    <div
      className={cn(
        "flex min-h-0 flex-1 flex-col overflow-y-auto pbe-2 @max-xl/page:flex-none @max-xl/page:overflow-visible",
        grouped ? "gap-5" : "gap-3"
      )}
    >
      {children}
    </div>
  )
}
