// Every word of Save Problem Report…, and the text about the report inside it. The desktop launchers say the same,
// except where a page has something else: one log of the game instead of ten, and no account name to blank.

export const reportWords = {
  action: "Save Problem Report…",
  title: "Save a problem report",
  message: "One file for whoever is helping you. CoD2 Unbound sends it nowhere; you choose who gets it.",
  inTitle: "What goes in",
  outTitle: "Left out or blanked",
  save: "Save…",
  staysIn:
    "Stays in: the names of servers you joined, and other players’ names and chat in the logs. Addresses in the logs are blanked.",
  savingTitle: "Saving the problem report…",
  savingMessage: "Gathering the logs and settings, then checking the saved file. This takes a few seconds.",
  savedTitle: "Problem report saved",
  done: "Done",
  failedTitle: "The problem report couldn’t be saved",
  tryAgain: "Try Again…",
  rowTitle: "Logs and settings",
  rowDetail: "Save a problem report, then attach the file to the issue.",
  aboutName: "about-this-report.txt",
}

export interface ReportRow {
  readonly title: string
  readonly detail: string
}

export interface ReportRows {
  readonly goesIn: ReadonlyArray<ReportRow>
  readonly staysOut: ReadonlyArray<ReportRow>
}

/** `release` is “CoD2 Unbound 0.6.0”, `system` the browser and what it runs on, “Safari 27 on macOS”. */
export const reportRows = (release: string, system: string): ReportRows => ({
  goesIn: [
    {
      title: "Logs",
      detail:
        "The last game’s log, what led up to the game’s last 5 errors or crashes, your hosted servers’ last sessions, and any crash reports.",
    },
    {
      title: "Settings",
      detail: "The settings of this page, each loadout’s game config, and the settings of servers you host.",
    },
    {
      title: "Graphics",
      detail:
        "Direct3D 9 or DirectX 7, render scale, the size of your display, how the game is opened, and what the browser says about your graphics.",
    },
    {
      title: "Game files",
      detail: "Checked as you save: which of the 16 game archives are in this browser, and their sizes.",
    },
    { title: "Versions", detail: `${release}, both game versions and ${system}.` },
  ],
  staysOut: [
    { title: "CD key", detail: "Never read. A line that looks like a key is left out." },
    {
      title: "Passwords",
      detail: "Server passwords, and the join and admin passwords of servers you host, are blanked.",
    },
    {
      title: "Your name",
      detail:
        "Your name in the game is blanked. A web page never learns the name you sign in to your computer with.",
    },
  ],
})

const steps = [
  "Gathering the logs",
  "Gathering the settings",
  "Blanking passwords and names in the logs",
  "Saving the file",
  "Checking the saved file",
]

export const reportSteps: ReadonlyArray<string> = steps.map(
  (step, index) => `${step} · ${index + 1} of ${steps.length}`
)

/** “2026-12-19 14.02” on the player's own clock: a colon can't be in a file name. */
export const reportStamp = (time: Date, minutesBehindUtc = time.getTimezoneOffset()): string =>
  new Date(time.getTime() - minutesBehindUtc * 60_000)
    .toISOString()
    .slice(0, 16)
    .replace("T", " ")
    .replace(":", ".")

export const reportFileName = (stamp: string): string => `CoD2 Unbound problem report ${stamp}.zip`

/** How many lines were blanked, by kind. A line can count under more than one. */
export interface BlankedCounts {
  readonly leftOut: number
  readonly passwords: number
  readonly names: number
  readonly accounts: number
  readonly addresses: number
}

export interface ReportContents {
  readonly blanked: BlankedCounts
  /** Paths in the ZIP. */
  readonly files: ReadonlyArray<string>
  /** Logs of which only the end went in. */
  readonly shortened: ReadonlyArray<string>
  readonly unread: ReadonlyArray<string>
  /** Left out because something in them still looked like a CD key. */
  readonly withheld: ReadonlyArray<string>
}

export function aboutReport(stamp: string, rows: ReportRows, contents: ReportContents): string {
  const { blanked } = contents
  const said = (list: ReadonlyArray<ReportRow>): ReadonlyArray<string> =>
    list.map(({ title, detail }) => `${title}: ${detail}`)
  const listed = (title: string, files: ReadonlyArray<string>): ReadonlyArray<string> =>
    files.length === 0 ? [] : ["", title, ...files]
  return [
    `CoD2 Unbound problem report, ${stamp}`,
    reportWords.message,
    "",
    reportWords.inTitle,
    ...said(rows.goesIn),
    "",
    reportWords.outTitle,
    ...said(rows.staysOut),
    "",
    reportWords.staysIn,
    "",
    "Lines blanked in this report",
    `Left out, for a possible key, password or command line: ${blanked.leftOut}`,
    `Password blanked: ${blanked.passwords}`,
    `Your name in the game blanked: ${blanked.names}`,
    `Your account name in a folder path blanked: ${blanked.accounts}`,
    `Address blanked: ${blanked.addresses}`,
    "",
    "Files in this report",
    ...contents.files,
    ...listed("Only the end of these logs is in this report", contents.shortened),
    ...listed("Couldn’t be read", contents.unread),
    ...listed("Left out, because something in it still looked like a CD key", contents.withheld),
    "",
  ].join("\n")
}
