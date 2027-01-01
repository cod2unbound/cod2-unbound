import { validKey } from "../lib/key.ts"
import { firstCharacters, patternOf, withoutColors } from "./text.ts"

// What must not be read in a log or a report: keys, passwords, addresses, account names and the computer's own numbers.
// The desktop launchers have the same patterns in the same order.

export const privateMark = "[Private connection or key details omitted]"
export const addressMark = "[address omitted]"

const privateWords = [
  "password",
  "passwd",
  "cdkey",
  "cd_key",
  "codkey",
  "cd key",
  "cd-key",
  "rcon",
  "login",
  "token",
  "secret",
  "cl_hwid",
  "apikey",
  "api_key",
  "authorization",
  "getkeyauthorize",
  "getchallenge",
  "userinfo",
  "cod2x://",
  "cod2://",
]
const identifiers = /\b(hwid\d*|serial(?:[ _-]*number)?|machine[ _-]*guid)\b/i

/** Whether a text holds a CD key: one with the right checksum, in groups or not. */
export function containsKey(text: string): boolean {
  if (/codkey/i.test(text)) {
    return true
  }
  // Looked for from every place, so that letters in front cannot hide a key.
  return [
    ...text.matchAll(/(?<![A-Za-z0-9])(?=((?:[A-Za-z0-9]{4}[- ]?){4}[A-Fa-f0-9]{4})(?![A-Za-z0-9]))/g),
  ].some(([, key = ""]) => validKey(key))
}

/** The same with color codes inside the key. */
export const carriesKey = (text: string): boolean => containsKey(text) || containsKey(withoutColors(text))

export function hasPrivateWord(line: string): boolean {
  const plain = withoutColors(line)
  return privateWords.some((word) => plain.toLowerCase().includes(word)) || identifiers.test(plain)
}

function isPrivate(line: string, secrets: ReadonlyArray<string>): boolean {
  const plain = withoutColors(line)
  return (
    hasPrivateWord(line) ||
    carriesKey(line) ||
    secrets.some((secret) => secret !== "" && (line.includes(secret) || plain.includes(secret)))
  )
}

const addresses: ReadonlyArray<RegExp> = [
  /[A-Za-z][A-Za-z0-9+.-]*:\/\/[^\s"'<>]+/g,
  /^[^\s]+(?= resolved to )/g,
  /\[[0-9A-Fa-f:.]*:[0-9A-Fa-f:.]*(?:%[A-Za-z0-9]+)?\](?::[0-9]{1,5})?/g,
  /(?<![0-9A-Za-z.])[0-9]{1,3}(?:\.[0-9]{1,3}){3}:[0-9]{1,5}(?![0-9])/g,
  // Four single digits (CoD2x 1.4.6.8) are a version number, not an address.
  /(?<![0-9A-Za-z.])(?![0-9]\.[0-9]\.[0-9]\.[0-9](?!\.?[0-9]))[0-9]{1,3}(?:\.[0-9]{1,3}){3}(?!\.?[0-9])/g,
  // An IPv6 address without brackets: eight groups, or fewer around a "::" with a digit somewhere. A time of day is neither.
  /(?<![\w:])(?:(?:[0-9A-Fa-f]{1,4}:){7}[0-9A-Fa-f]{1,4}|(?=[0-9A-Fa-f:]*[0-9])(?:[0-9A-Fa-f]{1,4}:){1,7}:(?:[0-9A-Fa-f]{1,4}(?::[0-9A-Fa-f]{1,4}){0,6})?)(?:%[A-Za-z0-9]+)?(?![\w:])/g,
]

/** The line stays, so a join or a map change can still be followed. One with an address split by color codes loses them. */
export function hideAddresses(line: string): string {
  const plain = withoutColors(line)
  const hidden = addresses.reduce((text, pattern) => text.replaceAll(pattern, addressMark), plain)
  return hidden === plain ? line : hidden
}

/** Every account's folder on Windows as ~, and the home folder when one is given. */
export function hideHomes(text: string, home = ""): string {
  const shorter = home.length > 3 ? text.replaceAll(new RegExp(patternOf(home), "gi"), "~") : text
  return shorter.replaceAll(/(?:[A-Z]:|\\\\[^\\/\s]+[\\/][^\\/\s]+)[\\/]+Users[\\/]+[^\\/\r\n"'<>:]+/gi, "~")
}

/** A report as it may leave the computer, or null when something in it looks like a CD key. Lines with the game's
 *  command line, a password or the computer's own numbers go. */
export function redactReport(text: string, home = ""): string | null {
  if (carriesKey(text)) {
    return null
  }
  const shorter = home !== "" && home !== "/" ? text.replaceAll(home, "~") : text
  const redacted = shorter
    .replaceAll(/\/Users\/[^/\s"'<>:]+/gi, "~")
    .split("\n")
    .filter(
      (line) =>
        !/^\s*(command|command ?line|cmdline|arguments|argv|args)\s*[:=]/i.test(line) &&
        !/\+(set|seta|exec|connect|password|demo)\b/i.test(line) &&
        !hasPrivateWord(line)
    )
    .map(hideAddresses)
    .join("\n")
  return containsKey(redacted) ? null : redacted
}

/** A line of a log as it may be kept. */
export function filterLogLine(line: string, secrets: ReadonlyArray<string> = [], home = ""): string {
  if (isPrivate(line, secrets)) {
    return privateMark
  }
  return redactReport(hideHomes(line, home)) ?? "[Private details omitted]"
}

const passwordName = "(?:g_password|rcon_password|rconPassword|sv_privatePassword|password)"
const passwordValue = String.raw`(?:"([^"]*)"|([^\s;"][^;"]*))`
const passwordPatterns: ReadonlyArray<RegExp> = [
  new RegExp(`\\bset[asu]?\\s+${passwordName}\\s+${passwordValue}`, "gi"),
  /\brcon\s+login\s+(?:"([^"]*)"|([^\s;"]+))/gi,
  // What the player types follows a "]"; the setting's name alone is a command.
  new RegExp(`(?:^\\]|^\\].*?[;"])\\s*[/\\\\]?${passwordName}\\s+${passwordValue}`, "gi"),
  // What the game answers when only the name is typed.
  new RegExp(`"${passwordName}" is:\\s*"(.*?)(?:\\^7)?" default:`, "gi"),
]

/** The passwords that a log's lines set or show. */
export const passwordsIn = (log: string): ReadonlyArray<string> =>
  log
    .split("\n")
    .filter((line) => /password|login/i.test(line))
    .flatMap((line) => passwordPatterns.flatMap((pattern) => [...line.matchAll(pattern)]))
    .flatMap(([, ...values]) => values.map((value) => (value ?? "").trim()))
    .filter((value) => value !== "")

/** What a crash report says went wrong. */
export function crashReason(text: string, name: string): string {
  for (const line of text.split("\n")) {
    const [, key = "", reason = ""] = /^([^:]+):[ \t]*(.*?)[ \t]*$/.exec(line) ?? []
    if (/^(crash|reason|signal)$/i.test(key.trim()) && reason !== "") {
      return firstCharacters(reason, 200)
    }
  }
  return name.includes("freeze") ? "The game stopped responding" : "The game crashed"
}
