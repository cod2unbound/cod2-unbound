import { compareText, concatBytes, latin1, utf8Bytes } from "./bytes.ts"
import { ConfigDocument, combineTokens } from "./config-document.ts"
import type { ConfigCommand, ConfigDialect, ConfigToken } from "./config-document.ts"
import { execPath } from "./config-script.ts"

// Follows what the game's command buffer would run, without running anything: nested
// variables, files, waits and loops, inside fixed limits.

export type ConfigChainProblem =
  | "usesWait"
  | "waitDisabled"
  | "nonYieldingRecursion"
  | "yieldingLoop"
  | "executionLimit"
  | "bufferLimit"
  | "unresolvedVariable"
  | "unresolvedFile"
  | "invalidTokens"
  | "negativeWait"
  | "releaseTail"
  | "heldActionWithoutRelease"
  | "symbolicSetting"
  | "vstrTooLong"

export interface ConfigChainIssue {
  readonly problem: ConfigChainProblem
  readonly name: string | null
}

export interface ConfigChainTrace {
  readonly commands: ReadonlyArray<ReadonlyArray<ConfigToken>>
  readonly issues: ReadonlyArray<ConfigChainIssue>
  /** False when part of what would run is not known. */
  readonly complete: boolean
}

const blocking: ReadonlySet<ConfigChainProblem> = new Set([
  "nonYieldingRecursion",
  "yieldingLoop",
  "executionLimit",
  "bufferLimit",
  "invalidTokens",
  "negativeWait",
  "vstrTooLong",
])
export const blocksCompilation = (issue: ConfigChainIssue): boolean => blocking.has(issue.problem)

const bufferLimit = 65_536
const plus = 43

interface Frame {
  readonly commands: ReadonlyArray<ConfigCommand>
  readonly length: number
  readonly label: string | null
  readonly state: string
  readonly epoch: number
  index: number
}

const unread = (frame: Frame): number =>
  frame.length - (frame.index === 0 ? 0 : frame.commands[frame.index - 1].separator.end)

function waitCount(text: string): number {
  // The engine skips every byte up to and including the space, then reads digits.
  let start = 0
  while (start < text.length && text.charCodeAt(start) <= 32) {
    start++
  }
  const match = /^([+-]?)(\d*)/.exec(text.slice(start))
  const number = Math.min(1_000_000, Number(match?.[2] || 0))
  return match?.[1] === "-" ? -number : number
}

export class ConfigChainMachine {
  readonly #dialect: ConfigDialect
  readonly #files: ReadonlyMap<string, Uint8Array>
  readonly #waitDisabled: boolean
  readonly #variables = new Map<string, Uint8Array>()
  readonly #referenced = new Set<string>()
  readonly #archived = new Set<string>()
  readonly #unsafeArchived = new Set<string>()

  constructor(
    dialect: ConfigDialect,
    options: { files?: ReadonlyMap<string, Uint8Array>; waitDisabled?: boolean } = {}
  ) {
    this.#dialect = dialect
    this.#files = options.files ?? new Map()
    this.#waitDisabled = options.waitDisabled ?? false
  }

  get referencedVariables(): ReadonlySet<string> {
    return this.#referenced
  }

  /** Saved variables whose text the game cannot write back and read again. */
  get unsafeArchivedVariables(): ReadonlySet<string> {
    return this.#unsafeArchived
  }

  keyEvent(binding: Uint8Array, key: number, down: boolean, time: number): ConfigChainTrace {
    const held = binding[0] === plus
    if (binding.length === 0 || (!down && !held)) {
      return { commands: [], issues: [], complete: true }
    }
    let text: Uint8Array
    if (held) {
      text = concatBytes(binding, utf8Bytes(` ${key} ${time | 0}\n`)).slice(0, 1023)
      if (!down) {
        text[0] = 45
      }
    } else {
      text = concatBytes(binding, [10])
    }
    const trace = this.execute(text)
    const issues = [...trace.issues]
    if (held && binding.includes(59)) {
      issues.push({ problem: "releaseTail", name: null })
    }
    if (trace.commands.slice(held ? 1 : 0).some((tokens) => tokens[0].value[0] === plus)) {
      issues.push({ problem: "heldActionWithoutRelease", name: null })
    }
    return { ...trace, issues }
  }

  execute(bytes: Uint8Array): ConfigChainTrace {
    const refused = (problem: ConfigChainProblem): ConfigChainTrace => ({
      commands: [],
      issues: [{ problem, name: null }],
      complete: false,
    })
    if (bytes.includes(0)) {
      return refused("invalidTokens")
    }
    if (bytes.length >= bufferLimit) {
      return refused("bufferLimit")
    }

    const commands: Array<ReadonlyArray<ConfigToken>> = []
    const issues: Array<ConfigChainIssue> = []
    let complete = true
    const flag = (problem: ConfigChainProblem, name: string | null = null, unresolved = false) => {
      const issue = { problem, name }
      if (!issues.some((known) => known.problem === problem && known.name === name)) {
        issues.push(issue)
      }
      if (blocksCompilation(issue) || unresolved) {
        complete = false
      }
    }

    let epoch = 0
    let budget = 8192
    const frames: Array<Frame> = [this.#frame(bytes, null, "", epoch)]
    for (let frame = frames.at(-1); frame; frame = frames.at(-1)) {
      if (frame.index === frame.commands.length) {
        frames.pop()
        continue
      }
      if (budget-- === 0 || frames.length > 64) {
        flag("executionLimit")
        break
      }
      const command = frame.commands[frame.index++]
      if (command.failure || command.splitAtLimit) {
        flag("invalidTokens")
        break
      }
      const { tokens, name } = command
      if (tokens.length === 0) {
        continue
      }
      const argument = tokens[1]?.text.toLowerCase() ?? ""
      let expansion: { label: string; text: Uint8Array } | null = null

      if (name === "vstr" && tokens.length === 2) {
        this.#referenced.add(argument)
        const value = this.#variables.get(argument)
        if (!value) {
          flag("unresolvedVariable", argument, true)
        } else if (value.length > 1022) {
          flag("vstrTooLong", argument)
          break
        } else {
          expansion = { label: `vstr:${argument}`, text: concatBytes(value, [10, 10]) }
        }
      } else if (name === "exec" && tokens.length === 2) {
        const path = execPath(tokens[1].value)
        const file = path === null ? undefined : this.#files.get(path)
        if (!file) {
          flag("unresolvedFile", tokens[1].text, true)
        } else if (file.length >= bufferLimit) {
          flag("bufferLimit")
          break
        } else {
          expansion = { label: `exec:${path}`, text: concatBytes(file, [10]) }
        }
      } else {
        commands.push(tokens)
        if (command.kind === "setting" && tokens.length >= 3) {
          this.#variables.set(argument, combineTokens(tokens, 2, false))
          if (name === "seta") {
            this.#archived.add(argument)
          }
        } else if ((name === "toggle" || name === "togglep") && tokens.length >= 3) {
          const current = latin1(this.#variables.get(argument) ?? new Uint8Array()).toLowerCase()
          const values = tokens.slice(2)
          const at = values.slice(0, -1).findIndex((token) => token.text.toLowerCase() === current)
          this.#variables.set(argument, values[at + 1].value)
          flag("symbolicSetting", argument)
        } else if (name === "setfromdvar" && tokens.length === 3) {
          const source = tokens[2].text.toLowerCase()
          this.#referenced.add(source)
          const value = this.#variables.get(source)
          if (value) {
            this.#variables.set(argument, value)
          } else {
            flag("unresolvedVariable", source, true)
          }
        } else if (name === "wait") {
          flag("usesWait")
          if (this.#waitDisabled && this.#dialect === "cod2x") {
            flag("waitDisabled")
          } else {
            const count = tokens.length === 2 ? waitCount(tokens[1].text) : 1
            if (count < 0) {
              flag("negativeWait")
              break
            }
            if (count > 0) {
              epoch++
              this.#recordArchivedValues()
            }
          }
        } else if (tokens.length > 1 && this.#variables.has(name)) {
          this.#variables.set(name, combineTokens(tokens, 1, false))
        }
      }

      if (!expansion) {
        continue
      }
      const { label, text } = expansion
      const state = this.state()
      const previous = frames.findLast((candidate) => candidate.label === label && candidate.state === state)
      if (previous) {
        flag(previous.epoch === epoch ? "nonYieldingRecursion" : "yieldingLoop")
        break
      }
      if (frames.reduce((size, candidate) => size + unread(candidate), 0) + text.length > bufferLimit) {
        flag("bufferLimit")
        break
      }
      frames.push(this.#frame(text, label, state, epoch))
    }
    this.#recordArchivedValues()
    return { commands, issues, complete }
  }

  /** Every variable and its value in one string, to notice when a cycle is back where it started. */
  state(includeArchived = false): string {
    const names = [...this.#variables.keys()].sort(compareText)
    const values = names
      .map((name) => {
        const value = latin1(this.#variables.get(name)!)
        return `${name.length}:${name}${value.length}:${value}`
      })
      .join("")
    if (!includeArchived) {
      return values
    }
    return `${values}|${[...this.#archived]
      .sort(compareText)
      .map((name) => `${name.length}:${name}`)
      .join("")}`
  }

  #frame(bytes: Uint8Array, label: string | null, state: string, epoch: number): Frame {
    return {
      commands: new ConfigDocument(bytes, this.#dialect).commands,
      length: bytes.length,
      label,
      state,
      epoch,
      index: 0,
    }
  }

  #recordArchivedValues(): void {
    for (const name of this.#archived) {
      const value = this.#variables.get(name)
      if (value && (value.includes(34) || value.at(-1) === 92)) {
        this.#unsafeArchived.add(name)
      }
    }
  }
}
