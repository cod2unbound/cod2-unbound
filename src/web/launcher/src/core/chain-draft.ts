import { parseKey } from "./bindings.ts"
import { ConfigChainError } from "./chains.ts"
import type { ConfigChain, ConfigChainBehavior } from "./chains.ts"
import { keySpelling } from "./config-document.ts"

// What the advanced bind editor holds while the player types.

export type ChainEditorKind = "several" | "toggle" | "cycle"
export type ChainStepKind = "name" | "say" | "team" | "action" | "console"
export interface ChainStep {
  readonly kind: ChainStepKind
  readonly text: string
}

export interface ChainDraft {
  readonly id: string
  readonly name: string
  readonly key: number | null
  readonly kind: ChainEditorKind
  readonly several: ReadonlyArray<ChainStep>
  readonly cycle: ReadonlyArray<ChainStep>
  readonly setting: string
  readonly values: ReadonlyArray<string>
}

const verbs = { name: "name", say: "say", team: "say_team" } as const

/** The command of a step, quoted when its text needs it. */
export function stepCommand({ kind, text }: ChainStep): string {
  const value = text.trim()
  if (kind === "action" || kind === "console") {
    return value
  }
  if (/["\r\n\0]/.test(value) || value.endsWith("\\")) {
    throw new ConfigChainError("unsafeQuotes")
  }
  return /[\s;]/.test(value) ? `${verbs[kind]} "${value}"` : `${verbs[kind]} ${value}`
}

export function commandStep(command: string): ChainStep {
  const split = command.indexOf(" ")
  if (split < 0) {
    return { kind: "action", text: command }
  }
  const verb = command.slice(0, split).toLowerCase()
  const kind = (["name", "say", "team"] as const).find((item) => verbs[item] === verb)
  if (!kind) {
    return { kind: "console", text: command }
  }
  return {
    kind,
    text: command
      .slice(split + 1)
      .trim()
      .replace(/^"(.*)"$/s, "$1"),
  }
}

export function newChainDraft(chains: ReadonlyArray<ConfigChain>): ChainDraft {
  const ids = new Set(chains.map((chain) => chain.id.toLowerCase()))
  let index = ids.size + 1
  while (ids.has(`bind_${index}`)) {
    index++
  }
  return {
    id: `bind_${index}`,
    name: "",
    key: null,
    kind: "several",
    setting: "",
    values: ["0", "1"],
    several: [{ kind: "action", text: "+gostand" }],
    cycle: [
      { kind: "say", text: "" },
      { kind: "say", text: "" },
    ],
  }
}

export function chainDraft({ id, key, name, behavior }: ConfigChain): ChainDraft {
  const draft = { ...newChainDraft([]), id, name: name ?? "", key: parseKey(key) }
  if (behavior.kind === "commands") {
    return { ...draft, several: behavior.steps.map(commandStep) }
  }
  if (behavior.kind === "settingCycle") {
    return { ...draft, kind: "toggle", setting: behavior.setting, values: behavior.values }
  }
  const cycle = behavior.states.map((state): ChainStep =>
    state.length === 1 ? commandStep(state[0]) : { kind: "console", text: state.join("; ") }
  )
  return { ...draft, kind: "cycle", cycle }
}

/** The bind a draft describes. Throws an Error whose message tells the player what is missing. */
export function buildChain({
  id,
  name,
  key,
  kind,
  several,
  cycle,
  setting,
  values,
}: ChainDraft): ConfigChain {
  if (key === null) {
    throw Error("Choose a key for this bind.")
  }
  const commands = (steps: ReadonlyArray<ChainStep>, minimum: number, missing: string): Array<string> => {
    const lines = steps.filter((step) => step.text.trim() !== "").map(stepCommand)
    if (lines.length < minimum) {
      throw Error(missing)
    }
    return lines
  }
  let behavior: ConfigChainBehavior
  if (kind === "several") {
    behavior = { kind: "commands", steps: commands(several, 1, "Add what this key should do.") }
  } else if (kind === "cycle") {
    behavior = {
      kind: "commandCycle",
      states: commands(cycle, 2, "A cycle needs at least two steps.").map((command) => [command]),
    }
  } else {
    if (setting.trim() === "" || values.length < 2 || values.some((value) => value.trim() === "")) {
      throw Error("Choose a setting and enter at least two values.")
    }
    behavior = { kind: "settingCycle", setting, values: values.map((value) => value.trim()) }
  }
  return { id, key: keySpelling(key), behavior, ...(name.trim() === "" ? {} : { name: name.trim() }) }
}
