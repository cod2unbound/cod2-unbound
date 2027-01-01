import { sameBytes } from "../core/bytes.ts"
import type { ConfigDocument } from "../core/config-document.ts"
import type { ConfigTextReview } from "../core/text-check.ts"

// A loadout's text cut into the pieces the editor colours.

export interface TextRun {
  readonly text: string
  readonly tone: "word" | "quiet" | "value" | "comment"
  readonly wrong: boolean
}

export interface TextLine {
  readonly runs: ReadonlyArray<TextRun>
  readonly mark: "broken" | "changed" | null
}

const lineShape = /^(\s*)(seta|sets|setu|set|bind|unbind|unset|reset|exec|vstr)(\s+)("[^"]*"|\S+)(.*)$/i

function split(line: string, wrong: boolean): Array<TextRun> {
  if (/^\s*\/\//.test(line)) {
    return [{ text: line, tone: "comment", wrong }]
  }
  const [, space, verb, gap, name, rest] = lineShape.exec(line) ?? []
  if (verb === undefined) {
    return line === "" ? [] : [{ text: line, tone: "word", wrong }]
  }
  return [
    { text: `${space}${verb}${gap}`, tone: "quiet" as const, wrong: false },
    { text: name ?? "", tone: "word" as const, wrong: wrong && !rest?.trim() },
    { text: rest ?? "", tone: "value" as const, wrong },
  ].filter(({ text }) => text !== "")
}

/** The settings each line sets, in lower case, by line number from 0. */
function settingLines(document: ConfigDocument, starts: ReadonlyArray<number>): Map<number, Array<string>> {
  const lines = new Map<number, Array<string>>()
  let line = 0
  for (const { kind, tokens, span } of document.commands) {
    while (line + 1 < starts.length && starts[line + 1] <= span.start) {
      line++
    }
    const name = kind === "setting" ? tokens[1]?.text.toLowerCase() : undefined
    if (name !== undefined) {
      lines.set(line, [...(lines.get(line) ?? []), name])
    }
  }
  return lines
}

export function configLines(
  text: string,
  { document, issues }: ConfigTextReview,
  changed: ReadonlySet<string>,
  broken: ReadonlySet<string>
): Array<TextLine> {
  const lines = text.split("\n")
  const starts = [0, ...[...text.matchAll(/\n/g)].map(({ index }) => index + 1)]
  const settings = document ? settingLines(document, starts) : new Map<number, Array<string>>()
  const wrong = new Set(issues.filter(({ blocking }) => blocking).map(({ line }) => line - 1))
  return lines.map((line, index) => {
    const names = settings.get(index) ?? []
    const isBroken = wrong.has(index) || names.some((name) => broken.has(name))
    return {
      runs: split(line, isBroken),
      mark: isBroken ? "broken" : names.some((name) => changed.has(name)) ? "changed" : null,
    }
  })
}

export function sameDocument(left: ConfigDocument, right: ConfigDocument) {
  return left === right || (left.dialect === right.dialect && sameBytes(left.bytes, right.bytes))
}

// Revisions typed during a write share the original base. Only a successful
// write from this editor advances it. A refresh in another tab never does.
interface TextSession {
  base: ConfigDocument
  pending?: Promise<boolean>
}

export class TextDraft {
  readonly text: string
  readonly #session: TextSession
  #saving: Promise<boolean> | null = null

  constructor(text: string, from: ConfigDocument | TextDraft) {
    this.text = text
    this.#session = #session in from ? from.#session : { base: from }
  }

  matches(document: ConfigDocument) {
    return sameDocument(this.#session.base, document)
  }

  /** Share one save between the idle timer, blur and cleanup on leaving. */
  save(document: ConfigDocument, write: (base: ConfigDocument) => Promise<void | null>): Promise<boolean> {
    const session = this.#session
    const apply = async () => {
      if ((await write(session.base)) === null) {
        this.#saving = null
        return false
      }
      session.base = document
      return true
    }
    if (!this.#saving) {
      this.#saving = session.pending ? session.pending.then(apply) : apply()
      session.pending = this.#saving
    }
    return this.#saving
  }
}
