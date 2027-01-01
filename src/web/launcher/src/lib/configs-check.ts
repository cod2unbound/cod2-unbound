import { checkConfig } from "../core/checker.ts"
import type { ConfigCheckReport, ConfigCheckSeverity } from "../core/checker.ts"
import { encodeConfigText } from "../core/config-document.ts"
import type { ConfigDialect } from "../core/config-document.ts"
import { ConfigImportError } from "../core/import-review.ts"
import { checkImportText, importLimits } from "../core/import-source.ts"
import type { CountConfigs } from "./usage-events.ts"
import type { ConfigsData } from "./configs-data.ts"
import { wordsOf } from "./storage-words.ts"

// The config being checked. It stays in this page: it is never sent, and never saved unless the player asks.

export interface CheckState {
  readonly name: string
  readonly from: "file" | "paste" | "loadout"
  readonly bytes: Uint8Array
  readonly dialect: ConfigDialect
  readonly ruleset: string | null
  readonly report: ConfigCheckReport
  /** The findings fixed so far, one set for each press of a button. */
  readonly fixes: ReadonlyArray<ReadonlySet<number>>
}

export const fixedIds = ({ fixes }: CheckState): ReadonlySet<number> => fixes.at(-1) ?? new Set()

export const severityWords: Readonly<Record<ConfigCheckSeverity, string>> = {
  broken: "Won’t work",
  different: "Won’t do what it says",
  note: "Worth knowing",
}

/** "2 won’t work, 3 won’t do what they say, 2 are worth knowing." */
export function summaryOf(findings: ConfigCheckReport["findings"]): string {
  const count = (kind: ConfigCheckSeverity) => findings.filter((finding) => finding.kind === kind).length
  const [broken, different, notes] = [count("broken"), count("different"), count("note")]
  const parts = [
    broken > 0 ? `${broken} won’t work` : null,
    different > 0 ? `${different} won’t do what ${different === 1 ? "it says" : "they say"}` : null,
    notes > 0 ? `${notes} ${notes === 1 ? "is" : "are"} worth knowing` : null,
  ].filter((part) => part !== null)
  return `${parts.join(", ")}.`
}

export class Checker {
  readonly #data: ConfigsData
  readonly #listeners = new Set<() => void>()
  /** The version and rules to check for, also before there is a config. */
  dialect: ConfigDialect
  ruleset: string | null
  state: CheckState | null = null
  problem: string | null = null
  /** Tells usage data that a check was run. Without a yes it does nothing. */
  count: CountConfigs = () => undefined

  constructor(data: ConfigsData, dialect: ConfigDialect) {
    this.#data = data
    this.dialect = dialect
    this.ruleset = this.#firstRuleset(dialect)
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  check(name: string, from: CheckState["from"], bytes: Uint8Array): void {
    this.#try(() => {
      checkImportText(bytes)
      this.state = this.#report(name, from, bytes)
      this.count("check run", {})
    })
  }

  async checkFile(file: File): Promise<void> {
    try {
      if (file.size > importLimits.maximumFileBytes) {
        throw new ConfigImportError("tooLarge")
      }
      this.check(file.name, "file", new Uint8Array(await file.arrayBuffer()))
    } catch (error) {
      this.#fail(error)
    }
  }

  checkText(text: string): void {
    this.#try(() => {
      if (text.trim() === "") {
        throw Error("The clipboard has no text. Copy a config first.")
      }
      this.check("Pasted config", "paste", encodeConfigText(text))
    })
  }

  choose(dialect: ConfigDialect, ruleset: string | null = this.#firstRuleset(dialect)): void {
    this.dialect = dialect
    this.ruleset = ruleset
    const { state } = this
    this.#try(() => {
      if (state) {
        this.state = this.#report(state.name, state.from, state.bytes)
      }
    })
  }

  fix(ids: ReadonlyArray<number>): void {
    if (!this.state) {
      return
    }
    this.state = { ...this.state, fixes: [...this.state.fixes, new Set([...fixedIds(this.state), ...ids])] }
    this.#tell()
  }

  undo(): void {
    if (!this.state) {
      return
    }
    this.state = { ...this.state, fixes: this.state.fixes.slice(0, -1) }
    this.#tell()
  }

  close(): void {
    this.state = null
    this.problem = null
    this.#tell()
  }

  fail(message: string): void {
    this.count("error shown", { kind: "a config could not be checked" })
    this.problem = message
    this.#tell()
  }

  #firstRuleset(dialect: ConfigDialect): string | null {
    return this.#data.rules.data.rulesets.find(({ mode }) => mode === dialect)?.id ?? null
  }

  #report(name: string, from: CheckState["from"], bytes: Uint8Array): CheckState {
    const { dialect, ruleset } = this
    return {
      name,
      from,
      bytes,
      dialect,
      ruleset,
      fixes: [],
      report: checkConfig(bytes, dialect, ruleset, this.#data.catalog, this.#data.rules),
    }
  }

  #try(action: () => void): void {
    try {
      this.problem = null
      action()
      this.#tell()
    } catch (error) {
      this.#fail(error)
    }
  }

  #fail(error: unknown): void {
    this.fail(wordsOf(error, "This config can’t be read."))
  }

  #tell(): void {
    for (const listener of this.#listeners) {
      listener()
    }
  }
}
