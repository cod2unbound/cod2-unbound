import { isSafeFileName } from "./file-name.ts"
import type { JsonValue } from "./json.ts"
import { isObject, parseJson } from "./json.ts"
import {
  addressMark,
  carriesKey,
  filterLogLine,
  hasPrivateWord,
  hideHomes,
  privateMark,
} from "./log-filter.ts"
import type { BlankedCounts } from "./problem-report-words.ts"
import { firstCharacters, patternOf, withoutColors } from "./text.ts"

// Takes out of a report's files what must not leave the computer, line by line. Whatever is blanked here, carriesKey
// has the last word on every file: one that still holds something like a key doesn't go in.

export const nameMark = "[name omitted]"
export const passwordMark = "[password omitted]"

/** Any of the words, in any case, longest first. The game writes a letter outside ASCII as one byte, which a log read
 *  as UTF-8 shows as a replacement mark, so those match too. */
function anyOf(words: ReadonlyArray<string>, wholeWord: (word: string) => boolean): RegExp | null {
  const patterns = [...new Set(words.filter(Boolean))]
    .toSorted((left, right) => right.length - left.length)
    .map((word) => {
      const body = Array.from(word, (letter) =>
        letter <= "\u007f" ? patternOf(letter) : String.raw`(?:${letter}|\ufffd+)`
      ).join("")
      if (!wholeWord(word)) {
        return body
      }
      return `${/^[\p{L}\p{N}]/u.test(word) ? String.raw`(?<![\p{L}\p{N}])` : ""}${body}${/[\p{L}\p{N}]$/u.test(word) ? String.raw`(?![\p{L}\p{N}])` : ""}`
    })
  return patterns.length === 0 ? null : new RegExp(patterns.join("|"), "giu")
}

const found = (pattern: RegExp | null, text: string): boolean => pattern !== null && text.search(pattern) >= 0

const valuesOf = (pattern: RegExp, text: string): ReadonlyArray<string> =>
  [...text.matchAll(pattern)].flatMap(([, ...values]) => values.filter((value) => Boolean(value)))

/** The passwords that a config or the launch options set. */
export const configPasswords = (config: string): ReadonlyArray<string> => [
  ...valuesOf(
    /\bset[asu]?\s+(?:g_password|rcon_password|rconPassword|sv_privatePassword|password)\s+(?:"([^"]*)"|([^\s;"]+))/gi,
    config
  ),
  ...valuesOf(/\brcon\s+login\s+"?([^\s;"]+)/gi, config),
]

/** The names in the game that a config sets, also in a bind. */
export const configNames = (config: string): ReadonlyArray<string> =>
  valuesOf(/\bset[asu]?\s+name\s+(?:"([^"]*)"|([^\s;"]+))/gi, config)

const linkSecret = /(?<=:\/\/)[^/@\s"';]+@|(?<=:\/\/)([^\s"';?#]+)[?#][^\s"';]*/gi

export class ReportBlanker {
  readonly #secrets: RegExp | null
  readonly #names: RegExp | null
  #counts: BlankedCounts = { leftOut: 0, passwords: 0, names: 0, accounts: 0, addresses: 0 }

  constructor(secrets: ReadonlyArray<string>, names: ReadonlyArray<string>) {
    // One or two letters would take half a log with them and give nothing away; up to five count as a whole word.
    this.#secrets = anyOf(
      secrets.filter((secret) => secret.length > 2),
      (secret) => secret.length < 6
    )
    // Names always as whole words: “Al” must not empty every “Allies”.
    this.#names = anyOf(
      names.map((name) => withoutColors(name).trim()),
      () => true
    )
  }

  get counts(): BlankedCounts {
    return this.#counts
  }

  /** A log of the game or a server: the log filter first, then the passwords and names it doesn't know. */
  log(text: string): string {
    return lines(text, (line) => {
      if (line === "" || line === privateMark) {
        return line
      }
      const filtered = this.#hasSecret(line) ? privateMark : filterLogLine(line)
      // The filter empties a line that holds the game's command line.
      if (filtered === "" || filtered === privateMark) {
        return this.#leaveOut(privateMark)
      }
      const marks = (value: string): number => value.split(addressMark).length
      if (marks(filtered) > marks(line)) {
        this.#count("addresses")
      }
      if (withoutAccounts(line) !== line) {
        this.#count("accounts")
      }
      return this.#withoutName(withoutAccounts(filtered))
    })
  }

  /** Text that isn't a log: folder paths, the names, and what a web address carries besides its place. */
  text(text: string): string {
    return lines(text, (line) => this.#scrub(line))
  }

  /** A loadout's config: a line about a password, remote control or a key goes; so does the name's value. */
  config(text: string): string {
    return lines(text, (line) =>
      this.#isPrivate(line) ? this.#leaveOut(`// ${privateMark}`) : this.#scrub(line)
    )
  }

  /** The config the launcher writes for a hosted server: the value of each password goes, and the setting stays. */
  serverConfig(text: string): string {
    return lines(text, (line) => {
      const blanked = line.replaceAll(
        /\b(set[asu]?\s+\w*(?:password|passwd|secret|token)\w*\s+)(?:"[^"]+"|[^\s;"]+)/gi,
        `$1"${passwordMark}"`
      )
      if (blanked !== line) {
        this.#count("passwords")
      }
      // The launcher's comments name the passwords; what isn't a comment and still does is dropped.
      const command = blanked
        .replaceAll(/\bset[asu]?\s+\w+\s+"(?:\[password omitted\])?"(?=\s|;|$)/gi, "")
        .split("//", 1)[0]
      return carriesKey(blanked) || hasPrivateWord(command) || this.#hasSecret(blanked)
        ? this.#leaveOut(`// ${privateMark}`)
        : this.#scrub(blanked)
    })
  }

  /** The launcher's own JSON, blanked value by value, so it stays JSON. Throws SyntaxError. */
  json(data: Uint8Array): string {
    return `${JSON.stringify(this.#jsonValue(parseJson(data), ""), null, 2)}\n`
  }

  #jsonValue(value: JsonValue, key: string): JsonValue {
    if (Array.isArray(value)) {
      return value.map((item: JsonValue) => this.#jsonValue(item, key))
    }
    if (isObject(value)) {
      return Object.fromEntries(
        Object.entries(value).map(([name, item]) => [name, this.#jsonValue(item, name)])
      )
    }
    if (typeof value !== "string" || value === "") {
      return value
    }
    if (/password|token|secret/i.test(key)) {
      this.#count("passwords")
      return passwordMark
    }
    // A name such as “No password” is only words; a launch option that sets one is not.
    return lines(value, (line) =>
      (key === "advanced" && hasPrivateWord(line)) || carriesKey(line) || this.#hasSecret(line)
        ? this.#leaveOut(privateMark)
        : this.#scrub(line)
    )
  }

  /** A server's or loadout's name as one folder name in the ZIP. One that gives something away is blanked like a line. */
  folderName(name: string, fallback: string): string {
    if (this.#isPrivate(name)) {
      return fallback
    }
    const counts = this.#counts
    const safe = this.#scrub(name).replaceAll(/[\p{Cc}/\\:*?"<>|]/gu, "-")
    this.#counts = counts
    const trimmed = (text: string): string => text.replaceAll(/^[ .]+|[ .]+$/g, "")
    const folder = trimmed(firstCharacters(trimmed(safe), 64))
    return isSafeFileName(folder) ? folder : fallback
  }

  #count(kind: keyof BlankedCounts): void {
    this.#counts = { ...this.#counts, [kind]: this.#counts[kind] + 1 }
  }

  #leaveOut(mark: string): string {
    this.#count("leftOut")
    return mark
  }

  #hasSecret(line: string): boolean {
    return found(this.#secrets, line) || found(this.#secrets, withoutColors(line))
  }

  #isPrivate(line: string): boolean {
    return hasPrivateWord(line) || carriesKey(line) || this.#hasSecret(line)
  }

  #scrub(line: string): string {
    let text = line
    if (line.includes("://")) {
      // The first match may be the sign-in part, with the rest of the same address after it.
      text = line.replaceAll(linkSecret, "$1").replaceAll(linkSecret, "$1")
      if (text !== line) {
        this.#count("passwords")
      }
    }
    const blanked = withoutAccounts(text)
    if (blanked !== text) {
      this.#count("accounts")
    }
    return this.#withoutName(blanked)
  }

  #withoutName(line: string): string {
    const plain = withoutColors(line)
    if (this.#names === null || !found(this.#names, plain)) {
      return line
    }
    this.#count("names")
    return plain.replaceAll(this.#names, nameMark)
  }
}

const lines = (text: string, blank: (line: string) => string): string =>
  text.split("\n").map(blank).join("\n")

/** The page can't know whose computer it runs on, so every account's folder goes. The browser build's own home folder
 *  has the same name on every computer. */
const withoutAccounts = (line: string): string =>
  hideHomes(line).replaceAll(/\/(?:Users|home)\/(?!web_user\b)[^/\s"'<>:]+/gi, "~")
