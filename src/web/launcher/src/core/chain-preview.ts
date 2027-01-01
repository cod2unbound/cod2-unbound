import { concatBytes, latin1 } from "./bytes.ts"
import { ConfigBindings, parseKey } from "./bindings.ts"
import { buildChain } from "./chain-draft.ts"
import type { ChainDraft } from "./chain-draft.ts"
import { ownedChains, prepareChains } from "./chains.ts"
import type { ConfigChainEdit } from "./chains.ts"
import type { ConfigCatalog } from "./config-catalog.ts"
import { ConfigDocument } from "./config-document.ts"
import type { ConfigCommand } from "./config-document.ts"
import { catalogNames } from "./config-script.ts"
import { riskSummaries } from "./import-review.ts"
import { reviewImport } from "./import-safety.ts"
import type { ConfigProfileRead } from "./profile.ts"

export interface ConfigChainPreview {
  readonly edit: ConfigChainEdit
  /** What the key does, in words. */
  readonly description: string
  /** What is written into the loadout. */
  readonly lines: string
  readonly blocked: boolean
  readonly risks: ReadonlyArray<string>
  readonly needsApproval: boolean
}

/** What an advanced bind will do and write, before it is saved. Throws what `buildChain` and `prepareChains` throw. */
export function previewChain(
  draft: ChainDraft,
  read: ConfigProfileRead,
  catalog: ConfigCatalog
): ConfigChainPreview {
  const chain = buildChain(draft)
  const others = ownedChains(read)
  const edit = prepareChains(
    others.some((other) => other.id === chain.id)
      ? others.map((other) => (other.id === chain.id ? chain : other))
      : [...others, chain],
    read
  )
  const { document, script } = edit
  const bindsKey = ({ kind, tokens }: ConfigCommand): boolean =>
    kind === "bind" && tokens.length >= 2 && parseKey(tokens[1].text) === draft.key

  const path = "profile.cfg"
  const whole = new ConfigDocument(concatBytes(document.bytes, [10], script), document.dialect)
  const { candidates } = reviewImport(
    { source: { kind: "paste" }, entryPath: path, files: [{ path, document: whole }], unresolved: [] },
    catalogNames(catalog)
  )
  const relevant = candidates.filter(
    ({ location, command }) => location.span.start > document.bytes.length || bindsKey(command)
  )
  const reasons = relevant
    .filter(({ classification }) => classification !== "safe")
    .flatMap((candidate) => [...candidate.reasons, ...candidate.effects.flatMap((effect) => effect.reasons)])
    .filter((reason) => reason !== "script" && reason !== "unknownSetting")
  const risks = [...new Set(reasons)].map((reason) => riskSummaries[reason])

  const bind = document.commands.findLast(bindsKey)
  const helper = latin1(script).replace(/[\r\n]+$/, "")
  const lines = [bind ? latin1(document.bytes.subarray(bind.span.start, bind.span.end)) : "", helper]
    .filter(Boolean)
    .join("\n\n")
  const { actions } = new ConfigBindings(read.document, catalog)
  const describe = (command: string): string =>
    actions.find((action) => action.name === command)?.title ?? command
  const { behavior } = chain
  const description =
    behavior.kind === "commands"
      ? `One press: ${behavior.steps.map(describe).join(", then ")}`
      : behavior.kind === "settingCycle"
        ? `Each press changes ${catalog.setting(behavior.setting)?.title ?? behavior.setting}: ${behavior.values.join(" → ")}`
        : `Each press: ${behavior.states.map((state) => state.map(describe).join(", then ")).join(" → ")}`
  return {
    edit,
    description,
    lines,
    risks,
    blocked: relevant.some(({ classification }) => classification === "blocked"),
    needsApproval: edit.conflictingKeys.length > 0 || risks.length > 0,
  }
}
