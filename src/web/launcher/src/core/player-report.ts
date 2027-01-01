import { z } from "zod"

import { addressMark, carriesKey, hideAddresses, hideHomes } from "./log-filter.ts"
import { firstCharacters } from "./text.ts"
import { validKey } from "../lib/key.ts"

// The report a player sends from the form, and the public issue it becomes. The page and the service on
// cod2unbound.com run this same file: the page cleans before anything leaves it and shows the issue as it will read,
// the service cleans and checks again and posts exactly that. Cleaning a clean text changes nothing.
//
// The service keeps a copy of this file and of the three it imports. tests/browser/launcher_player_report.mjs holds
// their checksums; after a change copy them to the website and write the new checksums on both sides.

// The page's content policy runs no code made from text, and zod would try to.
z.config({ jitless: true })

const places = z.enum(["setup", "servers", "joining", "game", "library", "configs", "hosting", "other"])
const frequencies = z.enum(["always", "sometimes", "once"])
export type Place = z.infer<typeof places>
export type Often = z.infer<typeof frequencies>

export const placeNames = {
  setup: "Setup",
  servers: "Servers",
  joining: "Joining a server",
  game: "In the game",
  library: "Library",
  configs: "Configs",
  hosting: "Hosting",
  other: "Something else",
} as const satisfies Record<Place, string>
export const oftenNames = {
  always: "Always",
  sometimes: "Sometimes",
  once: "Once",
} as const satisfies Record<Often, string>

export const wordLimits = { what: 2000, before: 2000, expected: 1000 } as const
/** The most a request may weigh, in bytes. */
export const requestBytes = 32 * 1024
/** Nobody fills in the form faster. */
export const shortestSeconds = 5

export const marks = {
  key: "[CD key omitted]",
  password: "[password omitted]",
  id: "[ID omitted]",
  email: "[e-mail address omitted]",
} as const

// Nothing that turns text around, hides in it or can't be seen, and no fence that a reader could take for the end of
// the block it stands in.
const plain = (text: string): string =>
  text
    .replaceAll(/\r\n?|[\u0085\u2028\u2029]/g, "\n")
    .replaceAll(/[\t\p{Zs}]/gu, " ")
    .replaceAll(/(?!\n)[\p{Cc}\p{Cf}\p{Co}\p{Cs}\p{Default_Ignorable_Code_Point}]/gu, "")
    .normalize("NFC")
    .replaceAll(/(\p{M}{4})\p{M}+/gu, "$1")
    .replaceAll(/`{3,}/g, "''")
    .replaceAll(/~{3,}/g, "--")
    .replaceAll(/ +$/gm, "")
    .replaceAll(/\n{3,}/g, "\n\n")
    .trim()

const separators = /[-‐‑‒–—_. ]/g
const keyShaped = /(?<![A-Za-z0-9])(?=((?:[A-Za-z0-9]{4}[-‐‑‒–—_. ]?){4}[A-Za-z0-9]{4})(?![A-Za-z0-9]))/g

/** A key with a typing mistake is still nearly a key, so its shape is enough unless it reads as five words. */
const isKey = (text: string): boolean =>
  validKey(text.replaceAll(separators, "")) ||
  (text.match(/[-‐‑‒–—_.]/g)?.length ?? 0) >= 4 ||
  (text === text.toUpperCase() && /\d/.test(text) && /[A-Z]/.test(text))

function withoutKeys(line: string): string {
  let result = ""
  let end = 0
  // Looked for from every place, so that a word in front can't hide a key.
  for (const { index, 1: key = "" } of line.matchAll(keyShaped)) {
    if (index < end || !isKey(key)) {
      continue
    }
    result += line.slice(end, index) + marks.key
    end = index + key.length
  }
  return result + line.slice(end)
}

const setting = /[_\\]|privatePassword|rconPassword|\s+login/i
const passwords = new RegExp(
  String.raw`(?<![\p{L}\p{N}])(g_password|sv_privatePassword|rcon[_ ]?password|rcon\s+login|rcon|password|passwd|passcode|pw)` +
    String.raw`("?\s*[:=]\s*|"?\\|\s+(?:is|was)\s+|"?\s+)(?!\[[^\]\n]* omitted\])("[^"\n]*"|“[^”\n]*”|'[^'\n]+'(?!\p{L})|[^\s]+)`,
  "giu"
)
const ordinary = new Set(
  (
    "a again already always and asked at but by correct different empty enabled for from gone good if in incorrect invalid it kept missing " +
    "needed never no not off on ok or remembered required right saved set short shown still that the there this to too unknown visible when with wrong"
  ).split(" ")
)

/** What follows the word is a password when it is written like one: after a sign, in quotes, after the game's own
 *  setting, or with a digit or a sign in it. “The password isn’t kept” stays as it is. */
function withoutPasswords(line: string): string {
  return line.replaceAll(passwords, (whole: string, name: string, between: string, value: string) => {
    const word = value.replaceAll(/^[\p{P}\p{S}]+|[\p{P}\p{S}]+$/gu, "")
    const said = /[:=\\]/.test(between) || /^["“]/.test(value) || setting.test(name)
    const looksIt =
      /[^\p{L}\p{M}'’-]/u.test(word) ||
      (/\s(?:is|was)\s/i.test(between) && word !== "" && !ordinary.has(word.toLowerCase()))
    return said || looksIt ? `${name}${between}${marks.password}` : whole
  })
}

const digest = /(?<![0-9A-Za-z])(?:0x)?[0-9A-Fa-f]{32,}(?![0-9A-Za-z])/g
const numbered =
  /\b(hwid\d*|guid|serial(?: number)?)("?(?:\s+is\s+|\s*[:=#]\s*|\s+)"?)(?=[^\s";,]*\d)[^\s";,[\]]{4,}/gi
const email = /[^\s@<>()[\]{}"',;:]{1,64}@[^\s@<>()[\]{}"',;:]{1,190}\.\p{L}{2,24}/gu
// The log filter leaves an address alone that touches a letter. In a player's own words it may: “IP203.0.113.9”.
const gluedAddresses = [
  /(?<![\d.])(?!\d\.\d\.\d\.\d(?!\.?\d))\d{1,3}(?:\.\d{1,3}){3}(?::\d{1,5})?(?!\.?\d)/g,
  /(?:[0-9A-Fa-f]{1,4}:){7}[0-9A-Fa-f]{1,4}|(?=[0-9A-Fa-f:]*\d)(?:[0-9A-Fa-f]{1,4}:){1,7}:(?:[0-9A-Fa-f]{1,4}(?::[0-9A-Fa-f]{1,4}){0,6})?/g,
]
const homes = /\/(?:Users|home)\/[^/\s"'<>:]+/gi

const withoutAddresses = (line: string): string =>
  gluedAddresses.reduce((text, pattern) => text.replaceAll(pattern, addressMark), hideAddresses(line))

const blankedLine = (line: string): string => {
  const blanked = withoutPasswords(withoutKeys(withoutAddresses(hideHomes(line).replaceAll(homes, "~"))))
    .replaceAll(digest, marks.id)
    .replaceAll(numbered, `$1$2${marks.id}`)
    .replaceAll(email, marks.email)
  // The log filter has the last word on keys: it also sees one with color codes in it.
  return carriesKey(blanked) ? marks.key : blanked
}

/** A player's words as everybody may read them. */
export function cleanWords(text: string): string {
  let clean = plain(text)
  // What is blanked can uncover the edge of something else, so it is done until nothing changes.
  for (let pass = 0; pass < 8; pass++) {
    const next = plain(clean.split("\n").map(blankedLine).join("\n"))
    if (next === clean) {
      break
    }
    clean = next
  }
  return clean
}

const tooLong = "That’s too long. Shorten it a little."
const words = (limit: number) =>
  z
    .string()
    .max(limit, tooLong)
    .transform(cleanWords)
    .refine((text) => text.length <= limit, tooLong)
/** One detail the launcher filled in: a name and a version, nothing that would have to be blanked. */
const fact = z
  .string()
  .regex(/^[\p{L}\p{N} .,()×·+/-]{1,80}$/u)
  .refine((text) => cleanWords(text) === text)
  .nullable()

export const reportSchema = z.strictObject({
  what: words(wordLimits.what).refine(
    (text) => (text.match(/[\p{L}\p{N}]/gu)?.length ?? 0) >= 3,
    "Say in a few words what went wrong."
  ),
  before: words(wordLimits.before),
  expected: words(wordLimits.expected),
  place: places.nullable(),
  often: frequencies.nullable(),
  /** Null for each one the player left out. */
  facts: z.strictObject({
    app: fact,
    games: fact,
    browser: fact,
    system: fact,
    graphics: fact,
    window: fact,
  }),
})
export type PlayerReport = z.output<typeof reportSchema>
export const reportFactKeys = reportSchema.shape.facts.keyof().options
export type ReportFactName = keyof PlayerReport["facts"]

export const requestSchema = reportSchema.extend({
  v: z.literal(1),
  /** From GET, so that the service knows when the form was opened. */
  ticket: z.string().max(100),
  /** The field people don't see. */
  subject: z.literal(""),
})

export const factNames: Readonly<Record<ReportFactName, string>> = {
  app: "CoD2 Unbound",
  games: "Game versions",
  browser: "Browser",
  system: "System",
  graphics: "Graphics",
  window: "Picture",
}

export interface PublicIssue {
  readonly title: string
  readonly intro: string
  readonly parts: ReadonlyArray<{ readonly title: string; readonly text: string }>
}

const titleLetters = 70

/** The first words, without the signs that mean something on GitHub. */
function shortTitle(what: string): string {
  const line = what
    .replaceAll("[", "(")
    .replaceAll("]", ")")
    .replaceAll(/[^\p{L}\p{M}\p{N} .,'’!?:;%+()-]/gu, " ")
    .replaceAll(/ {2,}/g, " ")
    .trim()
  const start = firstCharacters(line, titleLetters)
  return start === line ? line : `${start.replace(/ [^ ]*$/, "").replace(/[ .,:;(-]+$/, "")}…`
}

/** The whole issue. What the page shows as public is this. */
export function publicIssue({ what, before, expected, place, often, facts }: PlayerReport): PublicIssue {
  const details = [
    ...(place ? [`Where: ${placeNames[place]}`] : []),
    ...(often ? [`How often: ${oftenNames[often]}`] : []),
    ...reportFactKeys.flatMap((name) => (facts[name] === null ? [] : [`${factNames[name]}: ${facts[name]}`])),
  ]
  const from =
    place && place !== "other"
      ? `From a player, ${placeNames[place].charAt(0).toLowerCase()}${placeNames[place].slice(1)}`
      : "From a player"
  return {
    title: `${from}: ${shortTitle(what)}`,
    intro:
      "Sent by a player with the form in CoD2 Unbound, without a GitHub account. The blocks hold the player’s own words, with keys, passwords and addresses blanked.",
    parts: [
      { title: "What happened", text: what },
      { title: "Just before", text: before },
      { title: "What the player expected", text: expected },
      { title: "Details", text: details.join("\n") },
    ].filter(({ text }) => text !== ""),
  }
}

/** The issue's text for GitHub. A block's fence is longer than any inside it, so the text can't leave its block, and
 *  nothing in a block is a link, a picture or a name that reaches anybody. */
export const issueBody = ({ intro, parts }: PublicIssue): string =>
  [
    intro,
    ...parts.map(({ title, text }) => {
      const longest = Math.max(0, ...(text.match(/`+/g) ?? []).map((run) => run.length))
      const fence = "`".repeat(Math.max(3, longest + 1))
      return `### ${title}\n\n${fence}text\n${text}\n${fence}`
    }),
  ].join("\n\n") + "\n"

const common = new Set(
  (
    "about after again also been before could does doesn from game have into just like more only page says server something than that " +
    "their them then there they this very want what when where which while will with would your"
  ).split(" ")
)

/** The words an open issue about the same thing could have in its title, for GitHub's search. */
export const searchWords = (what: string): ReadonlyArray<string> =>
  [
    ...new Set(
      cleanWords(what)
        .replaceAll(/\[[^\]\n]* omitted\]/g, " ")
        .toLowerCase()
        .match(/\p{L}{4,24}/gu) ?? []
    ),
  ]
    .filter((word) => !common.has(word))
    .slice(0, 5)
