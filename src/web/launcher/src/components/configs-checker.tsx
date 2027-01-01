import { isNode, isHtmlElement } from "@/lib/targets.ts"
import { cn } from "cn"
import {
  CheckIcon,
  CircleCheckIcon,
  CircleXIcon,
  CopyIcon,
  FileTextIcon,
  GaugeIcon,
  InfoIcon,
  KeyRoundIcon,
  LockIcon,
  MinusIcon,
  ShieldCheckIcon,
  TriangleAlertIcon,
  Undo2Icon,
  XIcon,
} from "lucide-react"
import type { LucideIcon } from "lucide-react"
import { useEffect, useMemo, useRef, useState } from "react"

import { PopUp, Segments, barPill, pageBar } from "@/components/configs-parts"
import { Banner } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { latin1 } from "@/core/bytes"
import { applyFixes, checkSeverities, fixableFindings, shownLines } from "@/core/checker"
import type { ConfigCheckFinding, ConfigCheckMark, ConfigCheckSeverity } from "@/core/checker"
import type { Configs } from "@/lib/configs"
import { fixedIds, severityWords, summaryOf } from "@/lib/configs-check"
import type { CheckState, Checker } from "@/lib/configs-check"
import type { ConfigsData } from "@/lib/configs-data"
import type { Importer } from "@/lib/configs-import"
import { sendToLibrary } from "@/lib/library-door"
import { fileName, saveToComputer } from "@/lib/configs-save"
import { useStore } from "@/lib/use-store"
import { wordsOf } from "@/lib/storage-words.ts"

/* Check a config: any file, text or loadout, line by line, with what the game would do differently from what is
   written. Fixes are made on a copy. */

const panel = "flex min-h-0 min-w-0 flex-col rounded-panel border border-border bg-card"
const editions = [
  { value: "cod2x", label: "CoD2x" },
  { value: "stock", label: "Original 1.3" },
] as const
const noRules = "none"

const looks: Readonly<
  Record<ConfigCheckMark, { readonly icon: LucideIcon; readonly tone: string; readonly line: string }>
> = {
  broken: { icon: CircleXIcon, tone: "text-negative", line: "bg-negative/9" },
  different: { icon: TriangleAlertIcon, tone: "text-caution", line: "bg-caution/9" },
  note: { icon: InfoIcon, tone: "text-compare", line: "bg-compare/9" },
  removed: { icon: MinusIcon, tone: "text-positive", line: "" },
  changed: { icon: CheckIcon, tone: "text-positive", line: "" },
}

export function CheckerPage({
  checker,
  configs,
  data,
  importer,
}: {
  checker: Checker
  configs: Configs
  data: ConfigsData
  importer: Importer
}) {
  const state = useStore(checker)
  const problem = useStore(checker, () => checker.problem)
  const dialect = useStore(checker, () => checker.dialect)
  const ruleset = useStore(checker, () => checker.ruleset)
  const { running } = useStore(configs)
  const rulesets = data.rules.data.rulesets
    .filter(({ mode }) => mode === dialect)
    .map(({ id, title }) => ({ value: id, label: title }))
  return (
    <>
      <h1 className="sr-only">Check a Config</h1>
      <div className={pageBar}>
        <div className={cn(barPill, "gap-2.5 ps-4 pe-1.5")}>
          <span aria-hidden className="text-control text-muted-foreground">
            Check for
          </span>
          <PopUp
            label="Game version to check for"
            value={dialect}
            options={editions}
            onPick={(value) => checker.choose(value)}
          />
          <PopUp
            label="Server rules to check for"
            value={ruleset ?? noRules}
            options={[...rulesets, { value: noRules, label: "No rules" }]}
            onPick={(value) => checker.choose(dialect, value === noRules ? null : value)}
          />
        </div>
        <div className="flex-1" />
        {state && (
          <Button
            variant="icon"
            className="glass h-11 px-4 text-control text-foreground"
            onClick={() => checker.close()}
          >
            <XIcon aria-hidden />
            <span className="@max-xl/page:sr-only">Check Another</span>
          </Button>
        )}
      </div>
      {state ? (
        <Result
          key={`${state.name} ${state.from}`}
          checker={checker}
          state={state}
          rules={rulesets.find(({ value }) => value === ruleset)?.label ?? null}
          problem={problem}
          importer={importer}
          running={running}
        />
      ) : (
        <Drop checker={checker} configs={configs} problem={problem} />
      )}
    </>
  )
}

const checks: ReadonlyArray<{ readonly icon: LucideIcon; readonly title: string; readonly detail: string }> =
  [
    {
      icon: CircleXIcon,
      title: "Settings that don’t exist",
      detail: "Typos and settings from other games, with the likely fix.",
    },
    {
      icon: GaugeIcon,
      title: "Values outside the limits",
      detail: "Values the game refuses, and the nearest one it takes.",
    },
    { icon: LockIcon, title: "Protected settings", detail: "Read-only, or only changing with cheats on." },
    {
      icon: ShieldCheckIcon,
      title: "What server rules change",
      detail: "Settings that zPAM and other rule sets fix or limit.",
    },
    { icon: CopyIcon, title: "Repeats", detail: "The same setting written twice, and which line wins." },
    {
      icon: KeyRoundIcon,
      title: "Passwords and logins",
      detail: "Pointed out before you share the file, and never shown.",
    },
  ]

function Drop({ checker, configs, problem }: { checker: Checker; configs: Configs; problem: string | null }) {
  const { loadouts } = useStore(configs)
  const picker = useRef<HTMLInputElement>(null)
  const [over, setOver] = useState(false)
  const readable = loadouts.filter((loadout) => loadout.problem === null)

  useEffect(() => {
    const paste = (event: ClipboardEvent) => {
      if (isHtmlElement(event.target) && event.target.matches("input, textarea")) {
        return
      }
      const text = event.clipboardData?.getData("text/plain")
      if (text) {
        checker.checkText(text)
      }
    }
    addEventListener("paste", paste)
    return () => removeEventListener("paste", paste)
  }, [checker])

  const paste = async () => {
    try {
      checker.checkText(await navigator.clipboard.readText())
    } catch {
      checker.fail("Your browser didn’t let the page read the clipboard. Press ⌘V or Ctrl+V here instead.")
    }
  }
  const loadout = async (id: string) => {
    try {
      const { document, metadata } = await configs.peek(id)
      checker.check(`${metadata.displayName} loadout`, "loadout", document.bytes)
    } catch (error) {
      checker.fail(wordsOf(error, "This loadout can’t be read."))
    }
  }

  return (
    <div className="grid min-h-0 flex-1 grid-cols-checker-start gap-5 ps-8 pe-6 pbs-1 pbe-6 max-xl:ps-5 @max-xl/page:auto-rows-max @max-xl/page:grid-cols-1 @max-xl/page:overflow-y-auto">
      <section
        aria-label="Config to check"
        onDragOver={(event) => {
          event.preventDefault()
          event.dataTransfer.dropEffect = "copy"
          setOver(true)
        }}
        onDragLeave={(event) => {
          if (!(isNode(event.relatedTarget) && event.currentTarget.contains(event.relatedTarget))) {
            setOver(false)
          }
        }}
        onDrop={(event) => {
          event.preventDefault()
          setOver(false)
          if (sendToLibrary([...event.dataTransfer.files])) {
            return
          }
          const [file] = event.dataTransfer.files
          if (file) {
            void checker.checkFile(file)
          } else {
            checker.checkText(event.dataTransfer.getData("text/plain"))
          }
        }}
        className={cn(
          panel,
          "items-center justify-center gap-3.5 border-dashed border-input p-5 text-center",
          over && "border-selection-stroke bg-selection"
        )}
      >
        <FileTextIcon aria-hidden strokeWidth={1.2} className="size-11 text-muted-foreground" />
        <h2 className="stencil m-0 text-page text-heading">Drop a config here</h2>
        <p className="t-sub m-0 max-w-110">
          Or paste one. It is read in this browser only: nothing is uploaded, and nothing is added to your
          loadouts unless you ask.
        </p>
        <div className="flex flex-wrap items-center justify-center gap-2.5">
          <Button variant="prominent" onClick={() => picker.current?.click()}>
            Choose a File…
          </Button>
          <Button onClick={() => void paste()}>Paste from Clipboard</Button>
          {readable.length > 0 && (
            <PopUp
              label="Check a loadout"
              placeholder="Check a Loadout"
              value={null}
              options={readable.map(({ id, displayName }) => ({ value: id, label: displayName }))}
              onPick={(id) => void loadout(id)}
            />
          )}
        </div>
        <input
          ref={picker}
          type="file"
          accept=".cfg,.txt,text/plain"
          aria-label="Config file"
          tabIndex={-1}
          className="sr-only"
          onChange={(event) => {
            const file = event.target.files?.[0]
            event.target.value = ""
            if (file) {
              void checker.checkFile(file)
            }
          }}
        />
        {problem && (
          <Banner
            role="alert"
            tone="bad"
            icon={<TriangleAlertIcon aria-hidden />}
            className="max-w-110 text-start"
          >
            {problem}
          </Banner>
        )}
      </section>
      <section aria-label="What is checked" className={cn(panel, "gap-3.5 overflow-y-auto p-5")}>
        <h2 className="t-panel m-0">What gets checked</h2>
        {checks.map(({ icon: Icon, title, detail }) => (
          <div key={title} className="flex items-start gap-3">
            <span
              aria-hidden
              className="flex size-7.5 shrink-0 items-center justify-center rounded-tile bg-selection text-brand [&_svg]:size-4"
            >
              <Icon />
            </span>
            <div className="flex flex-col gap-0.5">
              <span className="text-sm font-semibold">{title}</span>
              <span className="t-sub">{detail}</span>
            </div>
          </div>
        ))}
      </section>
    </div>
  )
}

const places: Readonly<Record<CheckState["from"], string>> = {
  file: "your file wasn’t changed",
  paste: "from the clipboard",
  loadout: "your loadout, unchanged",
}
const plural = (count: number, one: string, many: string): string => `${count} ${count === 1 ? one : many}`

function Result({
  checker,
  state,
  rules,
  problem,
  importer,
  running,
}: {
  checker: Checker
  state: CheckState
  rules: string | null
  problem: string | null
  importer: Importer
  running: boolean
}) {
  const { report } = state
  const fixed = fixedIds(state)
  const [marked, setMarked] = useState(false)
  const [chosen, setChosen] = useState<number | null>(null)
  const [copied, setCopied] = useState(false)
  const line = useRef<HTMLLIElement>(null)
  const lines = useMemo(() => shownLines(report, fixed), [report, fixed])
  const left = report.findings.filter(({ id }) => !fixed.has(id))
  const fixable = fixableFindings(report).filter(({ id }) => !fixed.has(id))
  const shown = marked ? lines.filter(({ mark }) => mark !== null) : lines
  const result = () => applyFixes(report, fixed)
  useEffect(() => {
    void line.current?.scrollIntoView({ block: "nearest" })
  }, [chosen, marked])
  useEffect(() => setCopied(false), [fixed])

  const copy = async () => {
    try {
      await navigator.clipboard.writeText(latin1(result()))
      setCopied(true)
    } catch {
      checker.fail("Your browser didn’t let the page write to the clipboard. Use Save to Computer instead.")
    }
  }
  const actions = (
    <div className="flex flex-wrap gap-2">
      {fixable.length > 0 && (
        <Button variant="prominent" onClick={() => checker.fix(fixable.map(({ id }) => id))}>
          Fix All {fixable.length}
        </Button>
      )}
      <Button
        variant={fixable.length > 0 ? "default" : "prominent"}
        disabled={running}
        onClick={() => void importer.checked(state.name, result())}
      >
        Save as Loadout…
      </Button>
      <Button onClick={() => void copy()}>
        {copied ? "Copied" : fixed.size > 0 ? "Copy Cleaned Config" : "Copy Config"}
      </Button>
      {fixed.size > 0 && (
        <>
          <Button onClick={() => saveToComputer(fileName(state.name, ".cfg"), result())}>
            Save to Computer…
          </Button>
          <Button variant="quiet" onClick={() => checker.undo()}>
            <Undo2Icon aria-hidden />
            Undo
          </Button>
        </>
      )}
    </div>
  )
  const clean = report.findings.length === 0
  const title = clean
    ? "This config is clean"
    : fixed.size > 0
      ? `${fixed.size} fixed, ${left.length === 0 ? "nothing left" : `${left.length} left for you`}`
      : `${plural(left.length, "line needs", "lines need")} a look`
  const detail = clean
    ? "Every line is a setting or key of this game, with a value the game takes."
    : left.length === 0
      ? "What you copy or save has every fix in it. The original wasn’t changed."
      : fixed.size > 0 && left.every(({ kind }) => kind === "note")
        ? "What is left are notes, not faults. The original wasn’t changed."
        : summaryOf(left)

  return (
    <div className="grid min-h-0 flex-1 grid-cols-checker gap-5 ps-8 pe-6 pbs-1 pbe-6 max-xl:grid-cols-checker-small max-xl:ps-5 @max-xl/page:auto-rows-max @max-xl/page:grid-cols-1 @max-xl/page:overflow-y-auto">
      <section
        aria-label="The config, line by line"
        className={cn(panel, "gap-3 overflow-hidden pbs-4.5 @max-xl/page:h-90")}
      >
        <div className="flex items-center justify-between gap-4 px-5">
          <div className="flex min-w-0 flex-col gap-0.75">
            <h2 className="t-panel m-0 truncate">{state.name}</h2>
            <span className="t-help">
              {plural(report.lines.length, "line", "lines")} · {places[state.from]}
            </span>
          </div>
          <Segments
            label="Which lines to show"
            value={marked ? "marked" : "all"}
            options={[
              { value: "all", label: "All Lines" },
              { value: "marked", label: "Only Marked" },
            ]}
            onPick={(value) => setMarked(value === "marked")}
          />
        </div>
        <ol
          aria-label="Config lines"
          tabIndex={0}
          className="mx-3.5 mbs-0 mbe-3.5 min-h-0 flex-1 list-none overflow-auto rounded-well border border-input bg-sunken py-2.5 ps-0 font-mono text-xs leading-none outline-none focus-visible:outline-3 focus-visible:outline-ring/75"
        >
          {shown.map(({ id, text, mark, note }) => {
            const look = mark && looks[mark]
            return (
              <li
                key={id}
                ref={id === chosen ? line : undefined}
                value={id}
                className={cn(
                  "flex min-h-6.5 w-full min-w-max items-center gap-3 px-3.5",
                  look?.line,
                  id === chosen && "bg-selection"
                )}
              >
                <span className="w-7.5 shrink-0 text-end text-tertiary tabular-nums">{id}</span>
                <span className={cn("flex w-3.5 shrink-0", look?.tone)}>
                  {look && <look.icon aria-hidden className="size-3.25" />}
                </span>
                <span
                  className={cn(
                    "whitespace-pre select-text",
                    mark === "removed" && "text-tertiary line-through"
                  )}
                >
                  {text}
                </span>
                {note !== "" && (
                  <span
                    className={cn(
                      "w-0 min-w-0 flex-1 truncate text-end font-sans text-caption leading-interface",
                      look?.tone
                    )}
                    title={note}
                  >
                    {note}
                  </span>
                )}
              </li>
            )
          })}
          {shown.length === 0 && <li className="t-sub px-3.5 py-2 font-sans">No line is marked.</li>}
        </ol>
      </section>

      <section aria-label="Findings" className="flex min-h-0 flex-col gap-3.5">
        <div className={cn(panel, "shrink-0 gap-2.5 p-5")}>
          <div role="status" className="flex items-center gap-3.5">
            <span
              aria-hidden
              className={cn(
                "font-stencil text-display leading-stencil font-extrabold tabular-nums",
                clean || left.length === 0 ? "text-positive" : fixed.size > 0 ? "text-numeral" : "text-brand"
              )}
            >
              {left.length}
            </span>
            <div className="flex flex-col gap-0.75">
              <h2 className="m-0 text-intro font-panel text-heading">{title}</h2>
              <span className="t-sub">{detail}</span>
            </div>
          </div>
          {actions}
          {problem && (
            <p role="alert" className="t-help m-0 text-negative">
              {problem}
            </p>
          )}
        </div>
        {left.length > 0 ? (
          <div className={cn(panel, "flex-1 gap-1 overflow-y-auto px-3 py-3.5")}>
            {checkSeverities.map((kind) => {
              const findings = left.filter((finding) => finding.kind === kind)
              return (
                findings.length > 0 && (
                  <Findings
                    key={kind}
                    kind={kind}
                    findings={findings}
                    chosen={chosen}
                    onChoose={setChosen}
                    onFix={(id) => checker.fix([id])}
                  />
                )
              )
            })}
          </div>
        ) : (
          <div className={cn(panel, "flex-1 gap-3 overflow-y-auto p-5")}>
            <h2 className="t-panel m-0">{clean ? "Nothing to fix" : "Nothing left to fix"}</h2>
            {clean &&
              [
                `${plural(report.commands, "setting or key", "settings and keys")}, all known to ${state.dialect === "cod2x" ? "CoD2x" : "the original game"}`,
                "Every value inside the game’s limits",
                "Nothing that needs cheats",
                "No repeats",
                rules && `Nothing ${rules} would change`,
                "No passwords or logins",
              ]
                .filter(Boolean)
                .map((text) => (
                  <span key={text} className="flex items-center gap-2.5 text-control">
                    <CircleCheckIcon aria-hidden className="size-3.75 shrink-0 text-positive" />
                    {text}
                  </span>
                ))}
            <div className="flex-1" />
            <span className="t-help">A server can still apply rules of its own.</span>
          </div>
        )}
      </section>
    </div>
  )
}

function Findings({
  kind,
  findings,
  chosen,
  onChoose,
  onFix,
}: {
  kind: ConfigCheckSeverity
  findings: ReadonlyArray<ConfigCheckFinding>
  chosen: number | null
  onChoose: (line: number) => void
  onFix: (id: number) => void
}) {
  const { icon: Icon, tone } = looks[kind]
  return (
    <section aria-label={severityWords[kind]} className="contents">
      <h3 className="m-0 flex items-center gap-2 px-2 pbs-2 pbe-1 text-control font-semibold text-heading">
        <Icon aria-hidden className={cn("size-3.5", tone)} />
        {severityWords[kind]}
        <span className="t-help font-normal">{plural(findings.length, "line", "lines")}</span>
      </h3>
      {findings.map(({ id, line, title, detail, fix }) => (
        <div
          key={id}
          className={cn(
            "flex shrink-0 items-start gap-2.5 rounded-well border border-transparent px-2 py-1.75 hover:row-tones hover:bg-hover",
            line === chosen && "border-selection-stroke bg-selection row-tones"
          )}
        >
          <button
            type="button"
            aria-pressed={line === chosen}
            aria-label={`Show line ${line}: ${title}`}
            onClick={() => onChoose(line)}
            className="flex min-w-0 flex-1 cursor-pointer items-start gap-2.5 border-0 bg-transparent p-0 text-start text-foreground outline-none focus-visible:outline-3 focus-visible:outline-ring/75"
          >
            <span aria-hidden className="w-8.5 shrink-0 pbs-0.25 text-end font-mono text-xs text-tertiary">
              {line}
            </span>
            <span className="flex min-w-0 flex-1 flex-col gap-0.5">
              <span className="text-control font-semibold wrap-anywhere">{title}</span>
              <span className="t-help wrap-anywhere">{detail}</span>
            </span>
          </button>
          {fix && (
            <Button
              size="sm"
              className="max-w-32"
              aria-label={`${fix.label}: line ${line}, ${title}`}
              onClick={() => onFix(id)}
            >
              <span className="truncate">{fix.label}</span>
            </Button>
          )}
        </div>
      ))}
    </section>
  )
}
