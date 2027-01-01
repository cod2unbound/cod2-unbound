// What Report a Problem and Copy Version Info show: the same lines, never the CD key, the player's name or a server.

import type { PlayerReport, ReportFactName } from "../core/player-report.ts"

export interface ReportFacts {
  readonly version: string
  readonly editions: ReadonlyArray<string>
  readonly browser: string
  readonly system: string
  readonly graphics: string
  readonly window: string
  /** Only a saved report says it, where the browser tells it. */
  readonly display: string
}

interface BrowserFacts {
  readonly userAgent: string
  /** Only Brave has it. */
  readonly brave?: object
}

/** The browser and its version, from what it says about itself. Brave calls itself Chrome there, with Chrome's version. */
export function browserName({ userAgent, brave }: BrowserFacts): string {
  const known: ReadonlyArray<readonly [string, RegExp]> = [
    ["Edge", /\bEdg\/(\d+)/],
    ["Opera", /\bOPR\/(\d+)/],
    ["Firefox", /\bFirefox\/(\d+)/],
    ["Chrome", /\bChrome\/(\d+)/],
    ["Safari", /\bVersion\/(\d+(?:\.\d+)?).*\bSafari\//],
  ]
  for (const [name, pattern] of known) {
    const version = pattern.exec(userAgent)?.[1]
    if (version !== undefined) {
      return `${name === "Chrome" && brave ? "Brave" : name} ${version}`
    }
  }
  return "Unknown browser"
}

export const systemName = ({ userAgent }: BrowserFacts): string =>
  /Windows/.test(userAgent)
    ? "Windows"
    : /Macintosh/.test(userAgent)
      ? "macOS"
      : /CrOS/.test(userAgent)
        ? "ChromeOS"
        : /Linux/.test(userAgent)
          ? "Linux"
          : "Unknown system"

export const graphicsName = (renderer: string): "DirectX 7" | "Direct3D 9" =>
  renderer === "dx7" ? "DirectX 7" : "Direct3D 9"

export const reportLines = (facts: ReportFacts): Array<string> => [
  `CoD2 Unbound ${facts.version}, in the browser`,
  facts.editions.join(" · "),
  `${facts.browser} · ${facts.system}`,
  `Graphics: ${facts.graphics} · Picture: ${facts.window}`,
]

/** The details as the report form sends them, each one a line the player can leave out. */
export function formFacts(facts: ReportFacts): Readonly<Record<ReportFactName, string>> {
  const tidy = (text: string): string =>
    text
      .replaceAll(/[^\p{L}\p{N} .,()×·+/-]/gu, " ")
      .trim()
      .slice(0, 80)
  return {
    app: tidy(`${facts.version}, in the browser`),
    games: tidy(facts.editions.join(" · ")),
    browser: tidy(facts.browser),
    system: tidy(facts.system),
    graphics: tidy(facts.graphics),
    window: tidy(facts.window),
  }
}

const githubForm = (fields: Readonly<Record<string, string>>): string => {
  const address = new URL("https://github.com/cod2unbound/cod2-unbound/issues/new")
  address.search = new URLSearchParams({
    template: "browser_bug_report.yml",
    ...Object.fromEntries(Object.entries(fields).filter(([, text]) => text !== "")),
  }).toString()
  return address.href
}
const graphicsLines = (graphics: string | null, size: string | null): string =>
  [
    ...(graphics === null ? [] : [`Graphics: ${graphics}`]),
    ...(size === null ? [] : [`Picture: ${size}`]),
  ].join("\n")

/** A new issue on the project's browser form with these lines filled in. The person decides whether to post it. */
export const issueAddress = (facts: ReportFacts): string =>
  githubForm({
    version: facts.version,
    game_versions: facts.editions.join(" · "),
    browser: facts.browser,
    system: facts.system,
    graphics_display: graphicsLines(facts.graphics, facts.window),
  })

// GitHub answers nothing for an address much longer than this.
const longestAddress = 6000

/** The same with what the player wrote. `whole` is false when that is too long for an address and was left out. */
export function writtenIssueAddress({
  what,
  before,
  expected,
  facts,
}: Pick<PlayerReport, "what" | "before" | "expected" | "facts">): {
  readonly address: string
  readonly whole: boolean
} {
  const details = {
    version: facts.app ?? "",
    game_versions: facts.games ?? "",
    browser: facts.browser ?? "",
    system: facts.system ?? "",
    graphics_display: graphicsLines(facts.graphics, facts.window),
  }
  const address = githubForm({
    ...details,
    steps: before,
    expected: [what, expected && `Expected: ${expected}`].filter(Boolean).join("\n\n"),
  })
  return address.length <= longestAddress
    ? { address, whole: true }
    : { address: githubForm(details), whole: false }
}

interface DisplayFacts {
  readonly devicePixelRatio: number
  readonly screen: Pick<Screen, "width" | "height">
  readonly navigator: BrowserFacts
}

/** The display in its own pixels, or null in Brave, which tells every site a made-up one. */
export const displaySize = ({ screen, devicePixelRatio, navigator }: DisplayFacts) =>
  navigator.brave
    ? null
    : {
        width: Math.round(screen.width * devicePixelRatio),
        height: Math.round(screen.height * devicePixelRatio),
      }
