import type { ConfigCatalog } from "./config-catalog.ts"
import { isEditable } from "./config-catalog.ts"
import { ConfigDocument, encodeConfigText } from "./config-document.ts"
import type { ByteSpan, ConfigDiagnostic, ConfigDialect } from "./config-document.ts"

// Checks a config while the player edits it as text.

export interface ConfigTextIssue {
  readonly line: number
  readonly column: number
  readonly message: string
  readonly excerpt: string
  /** The text cannot be saved while this is in it. */
  readonly blocking: boolean
  readonly range: ByteSpan
}

export interface ConfigTextReview {
  readonly document: ConfigDocument | null
  readonly issues: ReadonlyArray<ConfigTextIssue>
  readonly canApply: boolean
}

function diagnosticMessage({ kind, failure }: ConfigDiagnostic): string | null {
  switch (kind) {
    case "unterminatedQuote":
      return "This value opens a quote but never closes it."
    case "lineLimit":
      return "This line is longer than the 4,095 characters the game reads."
    case "tokenizationFailure":
      return failure === "tooManyTokens"
        ? "This line has more than 512 words, so the game skips it."
        : "This line is too long for the game to read."
    case "commandBufferOverflow":
      return "The config is longer than the 65,535 characters the game reads."
    case "ignoredNulSuffix":
      return "The game stops reading at an invisible NUL character here."
    default:
      return null
  }
}

export function checkConfigText(
  text: string,
  dialect: ConfigDialect,
  catalog: ConfigCatalog | null
): ConfigTextReview {
  const lineStarts = [0, ...[...text.matchAll(/\r\n|\r|\n/g)].map((match) => match.index + match[0].length)]
  const issues: Array<ConfigTextIssue> = []
  const add = (range: ByteSpan, message: string, blocking: boolean) => {
    const line = lineStarts.findLastIndex((start) => start <= range.start)
    const end = Math.min(text.length, Math.max(range.start + 1, Math.min(range.end, range.start + 60)))
    issues.push({
      line: line + 1,
      column: range.start - lineStarts[line] + 1,
      message,
      blocking,
      range,
      excerpt: text.slice(range.start, end).trim(),
    })
  }
  const wide = /[^\0-\u00ff]/u.exec(text)
  if (wide) {
    add(
      { start: wide.index, end: wide.index + wide[0].length },
      "The game stores single-byte text, so this character can’t be saved.",
      true
    )
    return { document: null, issues, canApply: false }
  }

  const document = new ConfigDocument(encodeConfigText(text), dialect)
  for (const diagnostic of document.diagnostics) {
    const message = diagnosticMessage(diagnostic)
    if (message) {
      add(
        diagnostic.span ?? { start: 65_535, end: Math.min(text.length, 65_536) },
        message,
        diagnostic.kind !== "ignoredNulSuffix"
      )
    }
  }
  if (catalog) {
    for (const { kind, tokens } of document.commands) {
      if (kind !== "setting" || tokens.length < 3) {
        continue
      }
      const { text: name, span } = tokens[1]
      const setting = catalog.setting(name)
      if (!setting) {
        add(
          span,
          "The game doesn’t register this setting. It keeps the line, but nothing reads it unless a mod does.",
          false
        )
      } else if (
        setting.availability === "registered" &&
        setting.variants[dialect] &&
        !isEditable(setting, dialect)
      ) {
        add(
          span,
          `The game protects ${setting.title.toLowerCase()} and normally refuses it from a config.`,
          false
        )
      }
    }
  }
  issues.sort((left, right) => left.line - right.line || left.column - right.column)
  return { document, issues, canApply: !issues.some((issue) => issue.blocking) }
}
