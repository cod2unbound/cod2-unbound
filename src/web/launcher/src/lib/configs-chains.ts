import type { ConfigBindings } from "../core/bindings.ts"
import { parseKey } from "../core/bindings.ts"
import { latin1, sameBytes } from "../core/bytes.ts"
import { buildChain, newChainDraft } from "../core/chain-draft.ts"
import type { ChainDraft, ChainEditorKind, ChainStep, ChainStepKind } from "../core/chain-draft.ts"
import type { ConfigChainIssue } from "../core/chain-machine.ts"
import { previewChain } from "../core/chain-preview.ts"
import type { ConfigChainPreview } from "../core/chain-preview.ts"
import {
  ConfigChainError,
  chainEditVersion,
  confirmChains,
  ownedChains,
  prepareChains,
} from "../core/chains.ts"
import type { ConfigChain, ConfigChainEdit, ConfigChainFailure } from "../core/chains.ts"
import type { ConfigCatalog } from "../core/config-catalog.ts"
import { ConfigDocument } from "../core/config-document.ts"
import type { ConfigDialect } from "../core/config-document.ts"
import { displaySetting } from "../core/config-values.ts"
import type { ConfigSettingSpec } from "../core/config-values.ts"
import { riskSummaries } from "../core/import-review.ts"
import type { ConfigProfileRead } from "../core/profile.ts"
import type { ConfigSettingsList } from "../core/settings-list.ts"
import { keyName } from "./configs-binds.ts"
import type { ConfigEdit } from "./configs.ts"
import type { Change } from "./configs-settings.ts"
import { wordsOf } from "./storage-words.ts"

// Advanced binds: one key that does more than one thing. This is what the page says about them, and the changes it makes.

export const chainKinds: ReadonlyArray<{
  readonly value: ChainEditorKind
  readonly label: string
  readonly detail: string
}> = [
  { value: "several", label: "Several", detail: "These run together on one press, top to bottom." },
  { value: "toggle", label: "Toggle", detail: "Each press turns one thing on, the next press turns it off." },
  { value: "cycle", label: "Cycle", detail: "Each press moves to the next step, then back to the start." },
]
export const kindName = (kind: ChainEditorKind): string =>
  chainKinds.find(({ value }) => value === kind)?.label ?? kind

export const stepKinds: ReadonlyArray<{ readonly value: ChainStepKind; readonly label: string }> = [
  { value: "name", label: "Set my name to" },
  { value: "say", label: "Say to everyone" },
  { value: "team", label: "Say to team" },
  { value: "action", label: "Do an action" },
  { value: "console", label: "Run a console command" },
]

/** The rules' refusals in the words of this page, each saying what to change. */
const refusals: Readonly<Partial<Record<ConfigChainFailure, string>>> = {
  helperTooLong: "This step is too long for the game. Split it into shorter steps.",
  heldActionInCycle:
    "A cycle can’t hold an action down, like Fire or Lean. Use Several, starting with that action.",
  invalidCommands: "Each step needs a complete command that fits on one game line.",
  unsafeExecution: "This bind would keep running by itself. Remove the step that starts it again.",
  duplicateKey: "Another advanced bind already uses this key. Choose a different key.",
  invalidIdentity: "This bind’s internal name isn’t valid. Delete it and make it again.",
  opaqueOwnedFile: "This loadout’s advanced binds were changed outside this page. They are left as they are.",
}

export function chainProblem(error: unknown, dialect: ConfigDialect): string {
  if (error instanceof ConfigChainError && error.failure === "unsafeQuotes") {
    return dialect === "stock"
      ? "The original game drops quote marks when it loads a bind, so text with spaces or quote marks can’t be saved here. Use single words, or play with CoD2x."
      : "A step has quote marks inside it, which the game would read differently. Remove them."
  }
  if (error instanceof ConfigChainError) {
    return refusals[error.failure] ?? error.message
  }
  return wordsOf(error, "This bind can’t be saved.")
}

type LoadoutChains = {
  readonly chains: ReadonlyArray<ConfigChain>
  readonly problem: string | null
}

/** A loadout's advanced binds, or why they can't be changed here. */
export function readChains(read: ConfigProfileRead): LoadoutChains {
  try {
    return { chains: ownedChains(read), problem: null }
  } catch (error) {
    if (!(error instanceof Error)) {
      throw error
    }
    return { chains: [], problem: chainProblem(error, read.document.dialect) }
  }
}

/** The advanced bind that a key runs, when the key still does what the bind says. */
export function chainOn(
  key: number,
  { chains }: ReturnType<typeof readChains>,
  read: ConfigProfileRead
): ConfigChain | null {
  const chain = chains.find((item) => parseKey(item.key) === key)
  return chain && isBound(chain, read) ? chain : null
}

export function isBound(chain: ConfigChain, read: ConfigProfileRead): boolean {
  try {
    const { document, conflictingKeys } = prepareChains(ownedChains(read), read)
    return (
      !conflictingKeys.includes(chain.key) &&
      sameBytes(document.effectiveBindBytes(chain.key), read.document.effectiveBindBytes(chain.key))
    )
  } catch {
    return false
  }
}

// Words

/** "Connection graph" for the setting "Show connection graph". */
export function thing({ setting: { title } }: ConfigSettingSpec): string {
  const name = title.replace(/^Show /, "")
  return name.charAt(0).toUpperCase() + name.slice(1)
}

/** What a key can turn on and off: switches and menus the loadout owns, the everyday ones first. */
export function toggleSettings(list: ConfigSettingsList): Array<ConfigSettingSpec> {
  return list.specs
    .filter(
      ({ type, choices, launcherOwned }) =>
        !launcherOwned && (type === "bool" || (type === "enum" && choices.length > 1))
    )
    .toSorted(
      (left, right) =>
        Number(right.setting.guided) - Number(left.setting.guided) || thing(left).localeCompare(thing(right))
    )
}
export const toggleValues = ({ type, choices }: ConfigSettingSpec): ReadonlyArray<string> =>
  type === "bool" ? ["1", "0"] : choices

export function newDraft(
  chains: ReadonlyArray<ConfigChain>,
  settings: ReadonlyArray<ConfigSettingSpec>
): ChainDraft {
  const first = settings.find(({ setting }) => setting.name === "cg_drawLagometer") ?? settings[0]
  const draft = newChainDraft(chains)
  return first ? { ...draft, setting: first.setting.name, values: toggleValues(first) } : draft
}

export interface ChainWords {
  readonly bindings: ConfigBindings
  readonly settings: ConfigSettingsList
}

function stepWords({ kind, text }: ChainStep, { bindings }: ChainWords, short = false): string {
  const said = text.trim()
  if (said === "") {
    return "…"
  }
  if (kind === "action") {
    return bindings.action(said)?.title ?? said
  }
  if (short || kind === "name" || kind === "console") {
    return said
  }
  return kind === "say" ? `Say “${said}”` : `Say to team “${said}”`
}
const specOf = (name: string, { settings }: ChainWords): ConfigSettingSpec | null =>
  settings.specs.find(({ setting }) => setting.name.toLowerCase() === name.toLowerCase()) ?? null

type PressDescription = {
  readonly lead: string
  readonly parts: ReadonlyArray<string>
  readonly joiner: string
}

/** What one press after the other does. */
export function presses(draft: ChainDraft, words: ChainWords): PressDescription {
  const filled = (steps: ReadonlyArray<ChainStep>) =>
    steps.flatMap((step) => (step.text.trim() === "" ? [] : [stepWords(step, words)]))
  if (draft.kind === "several") {
    return { lead: "One press:", parts: filled(draft.several), joiner: "then" }
  }
  if (draft.kind === "cycle") {
    return { lead: "Each press:", parts: [...filled(draft.cycle), "back to the start"], joiner: "→" }
  }
  const spec = specOf(draft.setting, words)
  if (!spec) {
    return { lead: "Each press:", parts: [draft.setting, ...draft.values], joiner: "→" }
  }
  const [first = "", ...rest] = draft.values.map((value) => displaySetting(spec, value))
  return spec.type === "bool"
    ? {
        lead: "Each press:",
        parts: [`${thing(spec)} ${first.toLowerCase()}`, ...rest.map((value) => value.toLowerCase())],
        joiner: "↔",
      }
    : { lead: "Each press:", parts: [`${thing(spec)}: ${first}`, ...rest], joiner: "→" }
}

/** The second line of a bind in the list. */
export function chainSummary(draft: ChainDraft, words: ChainWords): string {
  if (draft.kind === "several") {
    return draft.several.map((step) => stepWords(step, words)).join(", then ")
  }
  if (draft.kind === "cycle") {
    return `Each press: ${draft.cycle.map((step) => stepWords(step, words, true)).join(" → ")}`
  }
  const spec = specOf(draft.setting, words)
  if (spec?.type === "bool") {
    return `${thing(spec)} on or off`
  }
  return `${spec ? thing(spec) : draft.setting}: ${draft.values.map((value) => (spec ? displaySetting(spec, value) : value)).join(" → ")}`
}
export function chainTitle(draft: ChainDraft, words: ChainWords): string {
  if (draft.name.trim() !== "") {
    return draft.name.trim()
  }
  if (draft.kind === "cycle") {
    return `Cycle of ${draft.cycle.length}`
  }
  const spec = draft.kind === "toggle" ? specOf(draft.setting, words) : null
  return spec ? thing(spec) : chainSummary(draft, words)
}

type ChainDetails = { readonly lines: string; readonly issues: ReadonlyArray<ConfigChainIssue> }

/**
 * What one bind adds by itself: the lines it writes, and what the game does with them. A preview tells both for all of a
 * loadout's advanced binds together.
 */
export function ownPart(draft: ChainDraft, read: ConfigProfileRead): ChainDetails {
  const document = new ConfigDocument(new Uint8Array(), read.document.dialect)
  const metadata = { ...read.metadata, chainDefinitions: null, locks: [] }
  const edit = prepareChains([buildChain(draft)], {
    ...read,
    document,
    metadata,
    version: { ...read.version, chain: null },
  })
  return {
    lines: [edit.document.bytes, edit.script]
      .flatMap((bytes) => {
        const text = latin1(bytes).trim()
        return text ? [text] : []
      })
      .join("\n\n"),
    issues: edit.issues,
  }
}

/** What the game does with a bind that the player might not expect. */
export function chainNotes(issues: ReadonlyArray<ConfigChainIssue>, dialect: ConfigDialect): Array<string> {
  const found = new Set(issues.map(({ problem }) => problem))
  const waits = found.has("waitDisabled") || (found.has("usesWait") && dialect === "cod2x")
  return [
    waits
      ? "Competitive CoD2x servers turn off wait, so there everything in this bind happens in the same frame."
      : found.has("usesWait")
        ? "This bind waits between commands."
        : null,
    found.has("heldActionWithoutRelease")
      ? "Only the first held action is let go when you release the key. Later ones keep running."
      : null,
    found.has("releaseTail") ? "Some commands run again when you let go of the key." : null,
    ...issues.map(({ problem, name }) =>
      name === null
        ? null
        : problem === "unresolvedFile"
          ? `Runs ${name}, which isn’t part of this loadout, so its effect can’t be shown.`
          : problem === "unresolvedVariable"
            ? `Uses ${name}, which isn’t set in this loadout, so its effect can’t be shown.`
            : null
    ),
  ].filter((note) => note !== null)
}

// Saving

export type ChainStanding =
  /** Something is missing or not possible, so nothing is saved. */
  | { readonly phase: "missing"; readonly reason: string }
  /** The rules refuse it. */
  | {
      readonly phase: "blocked"
      readonly preview: ConfigChainPreview
      readonly reasons: ReadonlyArray<string>
    }
  /** The player has to say yes first. */
  | { readonly phase: "ask"; readonly preview: ConfigChainPreview; readonly reasons: ReadonlyArray<string> }
  | { readonly phase: "ready" | "saved"; readonly preview: ConfigChainPreview }

export interface ChainPlace {
  readonly read: ConfigProfileRead
  readonly catalog: ConfigCatalog
  readonly bindings: ConfigBindings
  readonly mac: boolean
  /** What the player said yes to for this bind already. */
  readonly accepted: ReadonlySet<string>
}

/** What needs a yes. A name to take or a line to say was asked for by choosing that step, and a note tells what a key does when it is let go. */
function risksOf(preview: ConfigChainPreview, { kind, several, cycle }: ChainDraft): Array<string> {
  const steps = kind === "several" ? several : kind === "cycle" ? cycle : []
  const expected = new Set<string>([riskSummaries.keyRelease])
  if (steps.some((step) => step.kind === "name")) {
    expected.add(riskSummaries.identity)
  }
  if (steps.some((step) => step.kind === "say" || step.kind === "team")) {
    expected.add(riskSummaries.chat)
  }
  return preview.risks.filter((risk) => !expected.has(risk))
}

const sameChain = (left: ConfigChain | undefined, right: ConfigChain): boolean =>
  left !== undefined && JSON.stringify(left) === JSON.stringify(right)

export function chainStanding(
  draft: ChainDraft,
  { read, catalog, bindings, mac, accepted }: ChainPlace
): ChainStanding {
  let preview: ConfigChainPreview
  try {
    preview = previewChain(draft, read, catalog)
  } catch (error) {
    if (!(error instanceof Error)) {
      throw error
    }
    return { phase: "missing", reason: chainProblem(error, read.document.dialect) }
  }
  const before = ownedChains(read).find(({ id }) => id === draft.id)
  const chain = buildChain(draft)
  if (
    sameChain(before, chain) &&
    preview.edit.conflictingKeys.length === 0 &&
    sameBytes(preview.edit.document.bytes, read.document.bytes)
  ) {
    return { phase: "saved", preview }
  }
  if (preview.blocked) {
    return { phase: "blocked", preview, reasons: preview.risks }
  }
  const entry = draft.key === null ? null : bindings.entry(draft.key)
  const replaces =
    entry && (entry.fromGame || preview.edit.conflictingKeys.length > 0)
      ? [
          `${keyName(entry.key, mac)} already does “${bindings.titleOf(entry)}”${entry.fromGame ? ", which the game set by itself" : ""}. Saving replaces it.`,
        ]
      : []
  const reasons = [
    ...replaces,
    ...risksOf(preview, draft)
      .filter((risk) => !accepted.has(risk))
      .map((risk) => `${risk}.`),
  ]
  return reasons.length > 0 ? { phase: "ask", preview, reasons } : { phase: "ready", preview }
}

function saved(edit: ConfigChainEdit): ConfigEdit {
  const { document, metadata } = edit
  return { document, metadata, chain: chainEditVersion(edit).chain }
}

export const saveChain = (draft: ChainDraft, name: string, catalog: ConfigCatalog): Change => ({
  summary: `Changed the advanced bind ${name}`,
  editor: (now) => saved(confirmChains(previewChain(draft, now, catalog).edit, now, true)),
})

export const deleteChain = (id: string, name: string): Change => ({
  summary: `Deleted the advanced bind ${name}`,
  editor: (now) =>
    saved(
      prepareChains(
        ownedChains(now).filter((chain) => chain.id !== id),
        now
      )
    ),
})
