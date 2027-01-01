import { concatBytes, latin1, latin1Bytes, utf8Bytes } from "./bytes.ts"
import type { ConfigCatalog, ConfigCatalogFact } from "./config-catalog.ts"
import { settingDefault, settingMaximum, settingMinimum } from "./config-catalog.ts"
import { validSettingName } from "./config-document.ts"
import type { ByteSpan, ConfigCommand, ConfigDialect } from "./config-document.ts"
import { ruleNumber, sameValues } from "./config-rules.ts"
import type { ConfigRules } from "./config-rules.ts"
import { catalogNames } from "./config-script.ts"
import { formatDigits, literalNumber } from "./config-values.ts"
import { isCredentialName } from "./credentials.ts"
import { reviewImport } from "./import-safety.ts"
import { pastedConfig } from "./import-source.ts"

// Reads any config line by line and says what the game would do differently from what is
// written. Fixes change only the lines they name. Passwords never reach the text it shows.

export type ConfigCheckSeverity = "broken" | "different" | "note"
export type ConfigCheckMark = ConfigCheckSeverity | "removed" | "changed"
export const checkSeverities: ReadonlyArray<ConfigCheckSeverity> = ["broken", "different", "note"]

export interface ConfigCheckFinding {
  /** Where the command starts, which names the finding. */
  readonly id: number
  readonly range: ByteSpan
  readonly line: number
  readonly kind: ConfigCheckSeverity
  readonly title: string
  readonly detail: string
  readonly note: string
  /** The text that replaces the command, or null to remove it. */
  readonly fix: { readonly replacement: string | null; readonly label: string } | null
}

interface Replacement {
  readonly span: ByteSpan
  readonly text: string | null
}

export interface ConfigCheckLine {
  readonly id: number
  readonly range: ByteSpan
  readonly text: string
  readonly redactions: ReadonlyArray<Replacement>
}

export interface ConfigCheckShownLine {
  readonly id: number
  readonly text: string
  readonly mark: ConfigCheckMark | null
  readonly note: string
}

export interface ConfigCheckReport {
  readonly bytes: Uint8Array
  readonly lines: ReadonlyArray<ConfigCheckLine>
  readonly findings: ReadonlyArray<ConfigCheckFinding>
  readonly commands: number
}

const mask = '"••••••••"'
const overlaps = (left: ByteSpan, right: ByteSpan): boolean =>
  left.start < right.end && right.start < left.end
const isBlank = (content: Uint8Array): boolean =>
  content.every((value) => value === 9 || value === 13 || value === 32 || value === 59)

const assignmentOf = ({ kind, tokens }: ConfigCommand): { name: string; value: string } | null =>
  kind === "setting" && tokens.length > 2
    ? {
        name: tokens[1].text,
        value: tokens
          .slice(2)
          .map((token) => token.text)
          .join(" "),
      }
    : null

/** The findings Fix All applies. */
export const fixableFindings = (report: ConfigCheckReport): Array<ConfigCheckFinding> =>
  report.findings.filter(({ kind, fix }) => kind !== "note" && fix)

export function checkConfig(
  input: Uint8Array,
  dialect: ConfigDialect,
  ruleset: string | null,
  catalog: ConfigCatalog,
  rules: ConfigRules | null
): ConfigCheckReport {
  const names = catalogNames(catalog)
  const bundle = pastedConfig(input, dialect, names)
  const { document } = bundle.files[0]
  const { bytes } = document
  const [game, other] = dialect === "cod2x" ? ["CoD2x", "the original 1.3"] : ["the original 1.3", "CoD2x"]

  const ranges: Array<ByteSpan> = []
  let start = 0
  for (let end = bytes.indexOf(10); end >= 0; end = bytes.indexOf(10, start)) {
    ranges.push({ start, end })
    start = end + 1
  }
  if (start < bytes.length) {
    ranges.push({ start, end: bytes.length })
  }
  const lineOf = (offset: number): number => ranges.findLastIndex((range) => range.start <= offset) + 1

  const candidates = reviewImport(bundle, names)
    .candidates.filter(({ command }) => command.tokens.length > 0)
    .map((candidate) => ({
      ...candidate,
      set: assignmentOf(candidate.command),
      line: lineOf(candidate.location.span.start),
    }))
  const references = new Set<string>()
  const last = new Map<string, number>()
  for (const { command, set, location } of candidates) {
    const from = command.kind === "setting" ? 2 : command.kind === "unknown" ? 0 : 1
    for (const token of command.tokens.slice(from)) {
      for (const [word] of token.text.matchAll(/\w+/g)) {
        references.add(word.toLowerCase())
      }
    }
    if (set) {
      last.set(set.name.toLowerCase(), location.span.start)
    }
  }

  const policy = ruleset === null ? null : (rules?.ruleset(ruleset) ?? null)
  const constraints = policy && rules ? rules.rulesOf(policy.id) : []
  const findings: Array<ConfigCheckFinding> = []
  const secrets = new Map<number, Array<Replacement>>()
  // A plain number with an open quote can be shown. Any other text that cannot be read may hide a script or a password.
  const maskedLines = new Set(
    candidates
      .filter(
        ({ command, set }) =>
          command.splitAtLimit ||
          command.failure ||
          (command.tokens.some((token) => !token.closed) && (!set || ruleNumber(set.value) === null))
      )
      .map(({ line }) => line)
  )
  if (document.ignoredSuffix) {
    for (let line = lineOf(document.ignoredSuffix.start); line <= ranges.length; line++) {
      maskedLines.add(line)
    }
  }

  for (const { command, location, reasons, set, line } of candidates) {
    const range = location.span
    const lastStart = set ? last.get(set.name.toLowerCase()) : undefined
    const verb = command.tokens[0].text
    const has = (reason: (typeof reasons)[number]): boolean => reasons.includes(reason)
    // A value that a script runs is code. Changing it here could change what the script does.
    const isScript = set !== null && has("script")
    const add = (
      kind: ConfigCheckSeverity,
      title: string,
      detail: string,
      note: string,
      removable = true
    ) => {
      const fix = removable && !isScript ? { replacement: null, label: "Remove" } : null
      findings.push({ id: range.start, range, line, kind, title, detail, note, fix })
    }
    const change = (
      kind: ConfigCheckSeverity,
      title: string,
      detail: string,
      note: string,
      value: string | null,
      rename?: string
    ) => {
      const safe =
        !isScript &&
        value !== null &&
        !/["\r\n\0]/.test(value) &&
        latin1Bytes(value) !== null &&
        !has("credential")
      const fix =
        safe && set
          ? {
              replacement: `${verb} ${rename ?? set.name} "${value}"`,
              label: rename === undefined ? `Set to ${value}` : "Rename",
            }
          : null
      findings.push({ id: range.start, range, line, kind, title, detail, note, fix })
    }

    const known = set && catalog.setting(set.name)
    const variant = known?.variants[dialect]
    if (has("credential")) {
      const redactions = secrets.get(line) ?? []
      secrets.set(line, [...redactions, { span: range, text: credentialPreview(verb, set?.name ?? null) }])
      add(
        "note",
        "A password is stored on this line",
        "Anyone you share this file with would see it.",
        "Contains a password",
        false
      )
    } else if (set && (has("unknownSetting") || has("inertName") || !variant)) {
      const { name, value } = set
      if (references.has(name.toLowerCase())) {
        continue
      }
      if (maskedLines.has(line) || has("malformed")) {
        add(
          "note",
          "The game can’t read this setting reliably",
          "Review this line before editing it.",
          "Can’t be read",
          false
        )
      } else if (known && Object.keys(known.variants).length > 0 && !variant) {
        add(
          "note",
          `“${name}” isn’t built into ${game}`,
          `Only ${other} has this built-in setting. A mod may still use it.`,
          `Not in ${dialect === "cod2x" ? "CoD2x" : "1.3"}`
        )
      } else {
        const near = nearestSetting(name, catalog, dialect)
        if (near !== null) {
          change(
            "note",
            `Unknown setting “${name}”`,
            `This could be a custom variable. If it’s a typo, ${near} is a setting of this game.`,
            `Unknown setting. Did you mean ${near}?`,
            value,
            near
          )
        } else {
          add(
            "note",
            `“${name}” isn’t a built-in Call of Duty 2 setting`,
            "It may be a custom variable or belong to a mod.",
            "Unknown setting"
          )
        }
      }
    } else if (maskedLines.has(line) || has("malformed")) {
      add(
        "broken",
        "The game can’t read this line",
        "A quote is left open or the line is too long, so the game would read something else than what is written.",
        "Can’t be read"
      )
    } else if (set && lastStart !== undefined && lastStart !== range.start) {
      const winner = lineOf(lastStart)
      add(
        "different",
        `${set.name} is set twice`,
        `Line ${winner} sets it again and the later line wins, so this one changes nothing.`,
        `Set again on line ${winner}`
      )
    } else if (set && variant) {
      const { name, value } = set
      const flags = new Set(variant.flagNames)
      const number = ruleNumber(value)
      const minimum = literalNumber(settingMinimum(variant))
      const maximum = literalNumber(settingMaximum(variant))
      const standard = standardText(settingDefault(variant))
      const below = number !== null && minimum !== null && number < minimum
      const limit = below ? minimum : number !== null && maximum !== null && number > maximum ? maximum : null
      const rule = constraints.find(
        (item) =>
          !item.advisory &&
          item.constraint.kind !== "ownership" &&
          item.setting.toLowerCase() === name.toLowerCase()
      )
      if (!flags.has("archive") && (flags.has("readOnly") || flags.has("writeProtected"))) {
        add(
          "different",
          `The game sets ${name} itself`,
          "It is read-only, so the game ignores this line.",
          "Read-only"
        )
      } else if (flags.has("cheatProtected") && standard !== null && !sameValues(standard, value)) {
        add(
          "different",
          `${name} only changes with cheats on`,
          `On a server with cheats off the game puts it back to ${standard}.`,
          "Only works with cheats on"
        )
      } else if (limit !== null) {
        const bound = numberText(limit)
        change(
          "different",
          `${name} is ${below ? "below" : "above"} the limit`,
          `${name} takes ${spanText(minimum, maximum, false)}. The game refuses a value outside that and keeps the one it had.`,
          `${below ? "Below" : "Above"} the limit of ${bound}`,
          bound
        )
      } else if (
        policy &&
        rules &&
        rule &&
        rules.evaluate(name, value, [policy.id], dialect).status === "violation"
      ) {
        const { constraint } = rule
        const title = policy.title.split(" / ").at(-1) ?? policy.title
        if (constraint.kind === "range") {
          const [low, high] = [constraint.minimum ?? null, constraint.maximum ?? null]
          const target =
            number === null
              ? null
              : Math.min(Math.max(number, low ?? number), high ?? Number.POSITIVE_INFINITY)
          const span = spanText(low, high, true)
          change(
            "note",
            `${title} limits ${name}`,
            `Those rules keep it ${span}. Yours is ${value}.`,
            `${title} keeps this ${span}`,
            target === null ? null : numberText(target)
          )
        } else if (constraint.kind === "exact") {
          change(
            "note",
            `${title} sets ${name}`,
            `Those rules need ${constraint.value ?? "their own value"}. Yours is ${value}.`,
            `${title} needs ${constraint.value ?? "its own value"}`,
            constraint.value ?? null
          )
        } else {
          const reset = constraint.resetValue ?? null
          change(
            "note",
            `${title} doesn’t allow this value`,
            `Yours is ${value}.${reset === null ? "" : ` A server with those rules uses ${reset}.`}`,
            `${title} doesn’t allow ${value}`,
            reset
          )
        }
      }
    }
  }

  const lines = ranges.map((range, index): ConfigCheckLine => {
    const id = index + 1
    const redactions = maskedLines.has(id) ? [{ span: range, text: mask }] : (secrets.get(id) ?? [])
    return { id, range, redactions, text: shownText(bytes, range, redactions) }
  })
  return {
    bytes,
    lines,
    findings: findings.sort((left, right) => left.id - right.id),
    commands: candidates.filter(({ command }) => command.kind === "setting" || command.kind === "bind")
      .length,
  }
}

/** The config with the chosen fixes. Every other byte stays. */
export function applyFixes(report: ConfigCheckReport, ids: ReadonlySet<number>): Uint8Array {
  if (ids.size === 0) {
    return report.bytes
  }
  const parts = report.lines.map((line) => {
    const fixes = lineFixes(report, line, ids)
    if (fixes.length === 0) {
      return report.bytes.subarray(line.range.start, line.range.end + 1)
    }
    const edited = editedLine(report.bytes, line, fixes)
    return isBlank(edited)
      ? new Uint8Array()
      : concatBytes(edited, report.bytes.subarray(line.range.end, line.range.end + 1))
  })
  return concatBytes(...parts)
}

/** The lines as the checker shows them, with the chosen fixes in place and passwords still hidden. */
export function shownLines(report: ConfigCheckReport, ids: ReadonlySet<number>): Array<ConfigCheckShownLine> {
  return report.lines.map((line) => {
    const fixes = lineFixes(report, line, ids)
    if (fixes.length === 0) {
      const here = report.findings.filter((finding) => finding.line === line.id)
      const worst = checkSeverities.flatMap((kind) => here.find((finding) => finding.kind === kind) ?? [])[0]
      return { id: line.id, text: line.text, mark: worst?.kind ?? null, note: worst?.note ?? "" }
    }
    if (isBlank(editedLine(report.bytes, line, fixes))) {
      return { id: line.id, text: line.text, mark: "removed", note: "Removed" }
    }
    const label = fixes.length === 1 ? fixes[0].fix.label : ""
    const note = label.startsWith("Set to ")
      ? `Changed to ${label.slice(7)}`
      : label === "Rename"
        ? "Renamed"
        : "Changed"
    const visible = fixes
      .filter(({ range }) => !line.redactions.some(({ span }) => overlaps(span, range)))
      .map(({ range, fix }) => ({ span: range, text: fix.replacement }))
    return {
      id: line.id,
      text: shownText(report.bytes, line.range, [...visible, ...line.redactions]),
      mark: "changed",
      note,
    }
  })
}

type LineFix = ConfigCheckFinding & { readonly fix: NonNullable<ConfigCheckFinding["fix"]> }

const lineFixes = (
  { findings }: ConfigCheckReport,
  { range }: ConfigCheckLine,
  ids: ReadonlySet<number>
): Array<LineFix> =>
  findings.filter(
    (finding): finding is LineFix =>
      finding.fix !== null &&
      ids.has(finding.id) &&
      range.start <= finding.range.start &&
      range.end >= finding.range.end
  )

const inOrder = (edits: ReadonlyArray<Replacement>): Array<Replacement> =>
  [...edits].sort((left, right) => left.span.start - right.span.start)

function editedLine(
  bytes: Uint8Array,
  { range }: ConfigCheckLine,
  fixes: ReadonlyArray<LineFix>
): Uint8Array {
  const parts: Array<Uint8Array> = []
  let cursor = range.start
  for (const { span, text } of inOrder(
    fixes.map(({ range: at, fix }) => ({ span: at, text: fix.replacement }))
  )) {
    const replacement = latin1Bytes(text ?? "")
    if (!replacement) {
      throw new TypeError("The replacement does not fit in a config file.")
    }
    parts.push(bytes.subarray(cursor, span.start), replacement)
    cursor = span.end
  }
  return concatBytes(...parts, bytes.subarray(cursor, range.end))
}

function shownText(bytes: Uint8Array, range: ByteSpan, edits: ReadonlyArray<Replacement>): string {
  let text = ""
  let cursor = range.start
  for (const edit of inOrder(edits)) {
    text += latin1(bytes.subarray(cursor, edit.span.start)) + (edit.text ?? "")
    cursor = edit.span.end
  }
  return (text + latin1(bytes.subarray(cursor, range.end))).replace(/\r+$/, "").replaceAll("\t", "    ")
}

function credentialPreview(verb: string, name: string | null): string {
  const word = verb.toLowerCase()
  if (!validSettingName(word)) {
    return mask
  }
  return name !== null && validSettingName(name) && isCredentialName(name.toLowerCase())
    ? `${word} ${name} ${mask}`
    : `${word} ${mask}`
}

const numberText = (value: number): string =>
  Number.isInteger(value) && Math.abs(value) < 1e15 ? String(value) : formatDigits(value)

function standardText(fact: ConfigCatalogFact | null): string | null {
  const value = fact?.status === "literal" ? fact.value : null
  if (typeof value === "number") {
    return numberText(value)
  }
  if (typeof value === "boolean") {
    return value ? "1" : "0"
  }
  return typeof value === "string" ? value : null
}

function spanText(low: number | null, high: number | null, policy: boolean): string {
  if (low !== null && high !== null) {
    return policy
      ? `between ${numberText(low)} and ${numberText(high)}`
      : `${numberText(low)} to ${numberText(high)}`
  }
  const at = policy ? "at " : ""
  if (low !== null) {
    return `${at}${numberText(low)} or more`
  }
  return high === null ? "in its own range" : `${at}${numberText(high)} or less`
}

/** The one setting a mistyped name is closest to, or null when none or several are as close. */
export function nearestSetting(name: string, catalog: ConfigCatalog, dialect: ConfigDialect): string | null {
  const typed = utf8Bytes(name.toLowerCase())
  if (typed.length < 4) {
    return null
  }
  const allowed = typed.length < 7 ? 1 : 2
  let bestDistance = allowed + 1
  let best: string | null = null
  for (const setting of catalog.data.settings) {
    if (!setting.variants[dialect]) {
      continue
    }
    const other = utf8Bytes(setting.name.toLowerCase())
    if (Math.abs(other.length - typed.length) > allowed) {
      continue
    }
    const distance = editDistance(typed, other, allowed)
    if (distance < bestDistance) {
      best = setting.name
      bestDistance = distance
    } else if (distance === bestDistance) {
      best = null
    }
  }
  return bestDistance > 0 && bestDistance <= allowed ? best : null
}

/** Letters added, removed, replaced or swapped with their neighbour, up to `limit`. */
function editDistance(typed: Uint8Array, other: Uint8Array, limit: number): number {
  let beforeLast: Array<number> = []
  let previous = Array.from({ length: other.length + 1 }, (_, index) => index)
  for (let row = 1; row <= typed.length; row++) {
    const current = [row]
    for (let column = 1; column <= other.length; column++) {
      const cost = typed[row - 1] === other[column - 1] ? 0 : 1
      let distance = Math.min(previous[column - 1] + cost, previous[column] + 1, current[column - 1] + 1)
      if (
        row > 1 &&
        column > 1 &&
        typed[row - 1] === other[column - 2] &&
        typed[row - 2] === other[column - 1]
      ) {
        distance = Math.min(distance, beforeLast[column - 2] + 1)
      }
      current.push(distance)
    }
    if (Math.min(...current) > limit) {
      return limit + 1
    }
    beforeLast = previous
    previous = current
  }
  return previous.at(-1) ?? limit + 1
}
