import { compareText, concatBytes, hex, latin1, utf8Bytes, utf8Text } from "./bytes.ts"
import { cleanConfig, isHostingSetting } from "./config-clean.ts"
import { keyNumber, maxConfigBytes, validSettingName } from "./config-document.ts"
import type { ConfigDialect } from "./config-document.ts"
import type { ConfigNames } from "./config-script.ts"
import { isDigest } from "./directory-index.ts"
import { riskSummaries } from "./import-review.ts"
import { member, parseJson } from "./json.ts"
import type { JsonValue } from "./json.ts"
import type { ConfigProfileRead } from "./profile.ts"
import { sha256 } from "./sha256.ts"

// Sharing a loadout to Player Setups: what is sent, what stays behind and why, and what the
// server answers. The server takes one plain command per line, so that is checked here too.

export type ConfigShareProblem = "nothingToShare" | "tooLarge"

export interface ConfigShareLeftOut {
  readonly shown: string
  readonly reasons: ReadonlyArray<string>
  readonly because: string
  /** The key is shared with its main action only. */
  readonly shortened: boolean
}

export interface ConfigSharePrepared {
  readonly bytes: Uint8Array
  readonly digest: string
  readonly lines: number
  readonly settings: number
  readonly binds: number
  readonly leftOut: ReadonlyArray<ConfigShareLeftOut>
  readonly reasons: ReadonlyArray<string>
  readonly problem: ConfigShareProblem | null
}

export interface ConfigShareRequest {
  readonly v: 1
  readonly name: string
  readonly config: string
  readonly game: ConfigDialect
  readonly app: string
  readonly left: { readonly lines: number; readonly reasons: ReadonlyArray<string> }
}

const minimumLines = 10
const maximumLines = 3000
const maximumLineBytes = 1024
const settingVerbs: ReadonlySet<string> = new Set(["set", "seta", "sets", "setu"])

const reasonWords = {
  identity: "Your name or who you are in the game",
  credential: "A password, key or login",
  chat: "Chat or a message to other players",
  connect: "Joins or leaves a server",
  remoteConsole: "A command for a server’s admin",
  filesystemPath: "A file path on your computer",
  hosting: "A setting for hosting a server",
  macro: "A key that runs timed steps",
  quit: "Closes the game",
  unresolvedExec: "Runs another file",
  unresolvedVariable: "Runs text that can’t be read ahead",
  cycle: "Runs itself in a loop",
  negativeWait: "Can stall the game",
  protectedSetting: "A setting the game protects",
  inertName: "Does nothing in CoD2",
  unknownSetting: "A helper or a setting CoD2 doesn’t have",
  malformed: "The game can’t read it reliably",
  limit: "Too long for the game",
  looseCommand: "Not a setting or a key bind",
  notAccepted: "Player Setups takes only settings and key binds",
  notImportable: "The import review doesn’t take it",
} as const

function reasonText(reasons: ReadonlyArray<string>): string {
  for (const [reason, words] of [...Object.entries(reasonWords), ...Object.entries(riskSummaries)]) {
    if (reasons.includes(reason)) {
      return words
    }
  }
  return reasonWords.notImportable
}

/** A loadout as one text: its config and the helper file its binds run. */
export function loadoutText({ version: { config, chain } }: ConfigProfileRead): Uint8Array {
  if (!chain || chain.length === 0) {
    return config
  }
  const last = config.at(-1)
  return last === undefined || last === 10 || last === 13
    ? concatBytes(config, chain)
    : concatBytes(config, [10], chain)
}

/** Throws ConfigImportError for text that is not a config or too large to read. */
export function prepareShare(source: Uint8Array, names: ConfigNames): ConfigSharePrepared {
  const clean = cleanConfig(source, names)
  const rows = [
    ...clean.leftOut.map((row) => ({ row, shortened: false })),
    ...clean.shortened.map((row) => ({ row, shortened: true })),
  ].sort((left, right) => left.row.span.start - right.row.span.start)
  const leftOut = rows.map(({ row, shortened }): ConfigShareLeftOut => ({
    shown: shownLine(row.text, row.tokens, row.reasons),
    reasons: row.reasons,
    shortened,
    because: shortened ? "Keeps only its main action" : reasonText(row.reasons),
  }))

  const kept: Array<Uint8Array> = []
  let lines = 0
  let settings = 0
  let binds = 0
  let start = 0
  for (let end = clean.bytes.indexOf(10); end >= 0; end = clean.bytes.indexOf(10, start)) {
    const line = clean.bytes.subarray(start, end)
    start = end + 1
    const { refusal, tokens } = reviewLine(latin1(line))
    if (refusal) {
      leftOut.push({
        shown: shownLine(line, tokens, [refusal]),
        reasons: [refusal],
        because: reasonText([refusal]),
        shortened: false,
      })
      continue
    }
    kept.push(line, Uint8Array.of(10))
    lines++
    const verb = tokens[0]?.toLowerCase() ?? ""
    if (settingVerbs.has(verb)) {
      settings++
    }
    if (verb === "bind") {
      binds++
    }
  }
  const bytes = concatBytes(...kept)
  return {
    bytes,
    lines,
    settings,
    binds,
    leftOut,
    digest: hex(sha256(bytes)),
    reasons: [...new Set(leftOut.flatMap((line) => line.reasons))].sort(compareText),
    problem:
      lines < minimumLines
        ? "nothingToShare"
        : bytes.length > maxConfigBytes || lines > maximumLines
          ? "tooLarge"
          : null,
  }
}

function shownLine(bytes: Uint8Array, tokens: ReadonlyArray<string>, reasons: ReadonlyArray<string>): string {
  if (reasons.includes("credential")) {
    const [verb = "", name] = [tokens[0]?.toLowerCase(), tokens[1]]
    if (
      name !== undefined &&
      ((settingVerbs.has(verb) && validSettingName(name)) || (verb === "bind" && keyNumber(name) !== null))
    ) {
      return `${verb} ${name} …`
    }
    return validSettingName(verb) ? `${verb} …` : "…"
  }
  const line = utf8Text(bytes).replaceAll("\r", "").replaceAll("\n", " ")
  const characters = [...new Intl.Segmenter().segment(line)]
  return characters.length <= 200 ? line : `${line.slice(0, characters[200].index)}…`
}

interface LineReview {
  readonly refusal: string | null
  readonly tokens: ReadonlyArray<string>
}

const refuse = (tokens: ReadonlyArray<string> = []): LineReview => ({ refusal: "notAccepted", tokens })

/** The server's own rules for one line. */
function reviewLine(given: string): LineReview {
  const line = given.replace(/\r$/, "")

  if (line.length > maximumLineBytes || /[^\t\u0020-\u007e]/.test(line)) {
    return refuse()
  }
  if (line.trim() === "") {
    return { refusal: null, tokens: [] }
  }
  const tokens = lineTokens(line)
  if (!tokens || tokens.length === 0) {
    return refuse()
  }
  const [verb, name = ""] = [tokens[0].toLowerCase(), tokens[1]]
  const isKey = /^[!-~]{1,32}$/.test(name)
  if (settingVerbs.has(verb) && tokens.length >= 3 && validSettingName(name)) {
    return { refusal: settingRefusal(name) ?? scriptRefusal(tokens.slice(2).join(" ")), tokens }
  }
  if (verb === "bind" && isKey) {
    return { refusal: scriptRefusal(tokens.slice(2).join(" ")), tokens }
  }
  return (verb === "unbind" && tokens.length === 2 && isKey) || (verb === "unbindall" && tokens.length === 1)
    ? { refusal: null, tokens }
    : refuse(tokens)
}

/** Null for an open quote, a comment or a second command. */
function lineTokens(line: string): Array<string> | null {
  const tokens: Array<string> = []
  for (let rest = line.trimStart(); rest !== ""; rest = rest.trimStart()) {
    const [whole, quoted, bare] = /^(?:"([^"]*)"|((?:(?!\/[/*])[^\s";])+))/.exec(rest) ?? []
    if (whole === undefined) {
      return null
    }
    tokens.push(quoted ?? bare)
    rest = rest.slice(whole.length)
  }
  return tokens
}

function settingRefusal(name: string): string | null {
  const lower = name.toLowerCase()
  if (isHostingSetting(lower)) {
    return "hosting"
  }
  if (lower === "name" || lower === "cl_guid") {
    return "identity"
  }
  return /password|cdkey/.test(lower) || lower.split("_").some((word) => word === "key" || word === "keys")
    ? "credential"
    : null
}

const refusedWords: ReadonlyMap<string, string> = new Map([
  ["say", "chat"],
  ["say_team", "chat"],
  ["sayteam", "chat"],
  ["connect", "connect"],
  ["reconnect", "connect"],
  ["wait", "macro"],
  ["exec", "unresolvedExec"],
  ["quit", "quit"],
])

function scriptRefusal(text: string): string | null {
  for (const [word] of text.toLowerCase().matchAll(/[a-z0-9_]+/g)) {
    const reason =
      refusedWords.get(word) ?? (word.startsWith("rcon") ? "remoteConsole" : settingRefusal(word))
    if (reason) {
      return reason
    }
  }
  return null
}

const nameProblem = "A name can hold letters, digits, spaces and - _ . | [ ] ( ) ! ^ ~ * ' + =."
const cleanedName = (name: string): string => name.normalize().split(" ").filter(Boolean).join(" ")

/** What is wrong with the name a setup is credited to, or null. An empty one has no problem yet. */
export function shareNameProblem(name: string): string | null {
  const cleaned = cleanedName(name)
  if (Array.from(cleaned).length > 32) {
    return "A name can be up to 32 characters."
  }
  return /^[\p{L}\p{N} \-_.|[\]()!^~*'+=]*$/u.test(cleaned) ? null : nameProblem
}

/** The name as it is sent, or null when it cannot be. */
export const shareName = (name: string): string | null =>
  cleanedName(name) !== "" && !shareNameProblem(name) ? cleanedName(name) : null

/** A version of three plain numbers. Anything else is sent as 0.0.0. */
export function appVersion(version: string): string {
  const parts = version
    .split(".")
    .filter(Boolean)
    .slice(0, 3)
    .map((part) => /^\d+/.exec(part)?.[0] ?? "")
  return parts.length === 3 && parts.every((part) => part.length >= 1 && part.length <= 4)
    ? parts.join(".")
    : "0.0.0"
}

export const shareRequest = (
  prepared: ConfigSharePrepared,
  name: string,
  dialect: ConfigDialect,
  app: string
): ConfigShareRequest => ({
  v: 1,
  name,
  config: utf8Text(prepared.bytes),
  game: dialect,
  app: appVersion(app),
  left: { lines: Math.min(prepared.leftOut.length, 5000), reasons: prepared.reasons.slice(0, 16) },
})

export interface ConfigShareReceipt {
  readonly request: number
  readonly url: string
  /** What takes the setup back. It stays in the saved records and never reaches the screen. */
  readonly token: string
}

export type ConfigShareReply =
  | { readonly kind: "sent"; readonly receipt: ConfigShareReceipt }
  | { readonly kind: "already" | "network" | "day" | "tooLarge" | "unreachable" }
export type ConfigWithdrawReply =
  | { readonly kind: "removal"; readonly url: string }
  | { readonly kind: "withdrawn" | "forbidden" | "unreachable" }

export const maximumReplyBytes = 16_384
const requests = "https://github.com/cod2unbound/cod2-configs/pull/"

/** Whether an address is a request in our own list, and the one with this number when it is given. */
export function isShareUrl(url: string, number: number | null = null): boolean {
  const digits = url.startsWith(requests) ? url.slice(requests.length) : ""
  return /^[1-9]\d{0,15}$/.test(digits) && (number === null || digits === String(number))
}

function replyReader(body: Uint8Array): (name: string) => JsonValue | undefined {
  let value: JsonValue = null
  try {
    if (body.length <= maximumReplyBytes) {
      value = parseJson(body)
    }
  } catch {
    // An answer that is not JSON says nothing, which is what an empty one says.
  }
  return (name) => member(value, name)
}

export function shareReply(status: number, body: Uint8Array): ConfigShareReply {
  const read = replyReader(body)
  if (status === 201) {
    const [request, url, id, token] = ["request", "url", "id", "token"].map(read)
    if (
      typeof request === "number" &&
      Number.isSafeInteger(request) &&
      request > 0 &&
      typeof url === "string" &&
      isShareUrl(url, request) &&
      typeof id === "string" &&
      id !== "" &&
      typeof token === "string" &&
      isDigest(token)
    ) {
      return { kind: "sent", receipt: { request, url, token } }
    }
  }
  if (status === 409 && read("error") === "already") {
    return { kind: "already" }
  }
  if (status === 413) {
    return { kind: "tooLarge" }
  }
  const scope = status === 429 && read("error") === "limit" ? read("scope") : null
  return { kind: scope === "day" || scope === "network" ? scope : "unreachable" }
}

export function withdrawReply(status: number, body: Uint8Array): ConfigWithdrawReply {
  const read = replyReader(body)
  const url = read("url")
  if (status === 200 && read("state") === "withdrawn") {
    return { kind: "withdrawn" }
  }
  if (status === 200 && read("state") === "removal" && typeof url === "string" && isShareUrl(url)) {
    return { kind: "removal", url }
  }
  return { kind: status === 403 && read("error") === "forbidden" ? "forbidden" : "unreachable" }
}

/** Sends JSON to the share service, without cookies and without following a redirect. Throws when there is no answer. */
export type ConfigShareTransport = (
  method: "share" | "withdraw",
  payload: Uint8Array
) => Promise<{ readonly status: number; readonly body: Uint8Array }>

export const encodeShareRequest = (request: ConfigShareRequest): Uint8Array =>
  utf8Bytes(JSON.stringify(request))
