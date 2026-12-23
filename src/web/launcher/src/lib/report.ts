// What Report a Problem and Copy Version Info show: the same lines, never the CD key, the player's name or a server.

export interface ReportFacts {
  readonly version: string
  readonly editions: readonly string[]
  readonly browser: string
  readonly system: string
  readonly graphics: string
  readonly window: string
  /** Only a saved report and usage data say it. */
  readonly display: string
}

interface BrowserFacts {
  readonly userAgent: string
}

/** The browser and its version, from what it says about itself. */
export function browserName({ userAgent }: BrowserFacts): string {
  const known: readonly (readonly [string, RegExp])[] = [
    ["Edge", /\bEdg\/(\d+)/], ["Opera", /\bOPR\/(\d+)/], ["Firefox", /\bFirefox\/(\d+)/],
    ["Chrome", /\bChrome\/(\d+)/], ["Safari", /\bVersion\/(\d+(?:\.\d+)?).*\bSafari\//],
  ]
  for (const [name, pattern] of known) {
    const version = pattern.exec(userAgent)?.[1]
    if (version !== undefined) return `${name} ${version}`
  }
  return "Unknown browser"
}

export const systemName = ({ userAgent }: BrowserFacts): string =>
  /Windows/.test(userAgent) ? "Windows"
    : /Macintosh/.test(userAgent) ? "macOS"
      : /CrOS/.test(userAgent) ? "ChromeOS"
        : /Linux/.test(userAgent) ? "Linux" : "Unknown system"

export const graphicsName = (renderer: string): "DirectX 7" | "Direct3D 9" => renderer === "dx7" ? "DirectX 7" : "Direct3D 9"

export const reportLines = (facts: ReportFacts): string[] => [
  `CoD2 Unbound ${facts.version}, in the browser`,
  facts.editions.join(" · "),
  `${facts.browser} · ${facts.system}`,
  `Graphics: ${facts.graphics} · Window: ${facts.window}`,
]

/** A new issue on the project's browser form with these lines filled in. The person decides whether to post it. */
export function issueAddress(facts: ReportFacts): string {
  const address = new URL("https://github.com/cod2unbound/cod2-unbound/issues/new")
  address.search = new URLSearchParams({
    template: "browser_bug_report.yml",
    version: facts.version,
    game_versions: facts.editions.join(" · "),
    browser: facts.browser,
    system: facts.system,
    graphics_display: `Graphics: ${facts.graphics}\nWindow: ${facts.window}`,
  }).toString()
  return address.href
}

/** The display in its own pixels. */
export const displaySize = ({ screen, devicePixelRatio }: Pick<Window, "devicePixelRatio"> & { readonly screen: Pick<Screen, "width" | "height"> }) =>
  ({ width: Math.round(screen.width * devicePixelRatio), height: Math.round(screen.height * devicePixelRatio) })
