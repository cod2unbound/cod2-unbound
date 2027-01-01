import { compareText, concatBytes, utf8Bytes } from "./bytes.ts"
import { ConfigDocument, keyNumber } from "./config-document.ts"
import type { ByteSpan, ConfigCommand } from "./config-document.ts"
import { bindingWasTruncated, commandBinding } from "./config-script.ts"
import type { ConfigNames } from "./config-script.ts"
import type { ConfigImportCandidate, ConfigImportRisk } from "./import-review.ts"
import { reviewImport } from "./import-safety.ts"
import { pastedConfig } from "./import-source.ts"

// The part of a config that anyone can use: settings and simple binds, without the
// player's name, passwords, chat, server settings or scripts. Sharing sends only this.

export interface ConfigCleanLine {
  readonly span: ByteSpan
  readonly text: Uint8Array
  readonly reasons: ReadonlyArray<string>
  readonly tokens: ReadonlyArray<string>
}

export interface ConfigCleanResult {
  readonly bytes: Uint8Array
  readonly settingLines: number
  readonly binds: number
  readonly kept: number
  readonly comments: number
  readonly leftOut: ReadonlyArray<ConfigCleanLine>
  /** Binds that kept only their main action. */
  readonly shortened: ReadonlyArray<ConfigCleanLine>
  readonly settings: ReadonlyMap<string, string>
  /** How many lines each reason left out. */
  readonly reasons: ReadonlyMap<string, number>
}

const leftOutRisks: ReadonlySet<ConfigImportRisk> = new Set([
  "identity",
  "chat",
  "credential",
  "filesystemPath",
  "remoteConsole",
  "connect",
  "quit",
  "unknownSetting",
  "inertName",
  "protectedSetting",
  "malformed",
  "limit",
  "cycle",
  "negativeWait",
  "unresolvedExec",
  "unresolvedVariable",
])
const keptKinds: ReadonlySet<string> = new Set(["setting", "bind", "unbind", "unbindall"])
/** What a key does in the match: no release, no chat and nothing that takes a value. */
const mainActions: ReadonlySet<string> = new Set([
  "+activate",
  "+attack",
  "+back",
  "+binoculars",
  "+breath_binoculars",
  "+forward",
  "+frag",
  "+gostand",
  "+holdbreath",
  "+leanleft",
  "+leanright",
  "+left",
  "+lookdown",
  "+lookup",
  "+melee",
  "+melee_breath",
  "+mlook",
  "+movedown",
  "+moveleft",
  "+moveright",
  "+moveup",
  "+prone",
  "+reload",
  "+right",
  "+scores",
  "+smoke",
  "+speed",
  "+stance",
  "+strafe",
  "+usereload",
  "gocrouch",
  "goprone",
  "mp_quickmessage",
  "toggleads",
  "togglecrouch",
  "toggleprone",
  "weapnext",
  "weapprev",
])

/** A setting that belongs to whoever runs the server. */
export const isHostingSetting = (name: string): boolean => /^(sv_|g_|scr_|ui_|net_socks|rcon)/i.test(name)

interface Verdict {
  readonly span: ByteSpan
  readonly command: ConfigCommand
  readonly reasons: Set<string>
  keep: boolean
  mainAction: string | null
}

/** Throws ConfigImportError for text that is not a config. */
export function cleanConfig(source: Uint8Array, names: ConfigNames): ConfigCleanResult {
  // The two editions read comments differently. A line stays only when both read it the same way.
  const verdicts = new Map<number, Verdict>()
  for (const dialect of ["stock", "cod2x"] as const) {
    const bundle = pastedConfig(source, dialect, names)
    const { document } = bundle.files[0]
    for (const candidate of reviewImport(bundle, names).candidates) {
      const {
        command,
        location: { span },
      } = candidate
      const mainAction = command.kind === "bind" ? firstMainAction(command, document) : null
      let verdict = verdicts.get(span.start)
      if (!verdict) {
        verdicts.set(span.start, (verdict = { span, command, reasons: new Set(), keep: true, mainAction }))
      }
      if (verdict.mainAction !== mainAction) {
        verdict.mainAction = null
      }
      judge(candidate, verdict)
    }
  }

  const lines: Array<Uint8Array> = []
  const leftOut: Array<ConfigCleanLine> = []
  const shortened: Array<ConfigCleanLine> = []
  const reasonCounts = new Map<string, number>()
  const settingNames = new Set<string>()
  let settingLines = 0
  let binds = 0
  let comments = 0
  for (const { span, command, reasons, keep, mainAction } of [...verdicts.values()].sort(
    (left, right) => left.span.start - right.span.start
  )) {
    const { tokens, kind } = command
    const text = source.slice(span.start, span.end)
    if (tokens.length === 0) {
      comments++
      continue
    }
    if (!keep) {
      const rejected = reasons.size === 0 ? ["notImportable"] : [...reasons].sort(compareText)
      const line = { span, text, reasons: rejected, tokens: tokens.map((token) => token.text) }
      if (mainAction === null) {
        leftOut.push(line)
        for (const reason of rejected) {
          reasonCounts.set(reason, (reasonCounts.get(reason) ?? 0) + 1)
        }
        continue
      }
      shortened.push(line)
      const key = tokens[1].span
      lines.push(
        concatBytes(utf8Bytes("bind "), source.subarray(key.start, key.end), utf8Bytes(` "${mainAction}"\n`))
      )
      binds++
      continue
    }
    lines.push(concatBytes(text, [10]))
    if (kind === "bind") {
      binds++
    }
    if (kind !== "setting") {
      continue
    }
    settingLines++
    if (tokens.length > 1) {
      settingNames.add(tokens[1].text.toLowerCase())
    }
  }

  const bytes = concatBytes(...lines)
  // Read the values from the cleaned text, so that a line left out cannot bring its value back.
  const cleaned = new ConfigDocument(bytes, "stock")
  const settings = new Map(
    [...settingNames].flatMap((name): Array<[string, string]> => {
      const value = cleaned.effectiveSetting(name)
      return value === null ? [] : [[name, value]]
    })
  )
  return {
    bytes,
    settingLines,
    binds,
    kept: lines.length,
    comments,
    leftOut,
    shortened,
    settings,
    reasons: reasonCounts,
  }
}

/** The first main action of a key's script. Null when the bind runs one plain action, none, or cannot be read. */
function firstMainAction(command: ConfigCommand, document: ConfigDocument): string | null {
  if (
    document.ignoredSuffix ||
    command.splitAtLimit ||
    command.failure ||
    command.tokens.some((token) => !token.closed) ||
    command.tokens.length < 3 ||
    keyNumber(command.tokens[1].text) === null ||
    bindingWasTruncated(command)
  ) {
    return null
  }
  const script = commandBinding(command, document)
  if (!script) {
    return null
  }
  const steps = new ConfigDocument(script, document.dialect).commands.filter(
    ({ tokens }) => tokens.length > 0
  )
  if (steps.length === 1 && steps[0].tokens.length === 1) {
    return null
  }
  return steps.find(({ name }) => mainActions.has(name))?.name ?? null
}

function judge(
  { command, classification, importable, reasons }: ConfigImportCandidate,
  verdict: Verdict
): void {
  const { kind, tokens } = command
  const leaveOut = (reason: string) => {
    verdict.keep = false
    verdict.reasons.add(reason)
  }
  if (tokens.length === 0) {
    verdict.keep = false
  } else if (!keptKinds.has(kind)) {
    leaveOut("looseCommand")
  }
  if (classification === "blocked" || !importable || reasons.some((reason) => leftOutRisks.has(reason))) {
    verdict.keep = false
  }
  for (const reason of reasons) {
    verdict.reasons.add(reason)
  }

  if (kind === "setting" && tokens.length > 1 && isHostingSetting(tokens[1].text)) {
    leaveOut("hosting")
  }
  if (kind !== "bind") {
    return
  }
  const words: ReadonlyArray<string> =
    tokens
      .at(-1)!
      .text.toLowerCase()
      .match(/[\p{L}\p{N}_]+/gu) ?? []
  if (words.some(isHostingSetting)) {
    leaveOut("hosting")
  }
  if (words.includes("wait")) {
    leaveOut("macro")
  }
}
