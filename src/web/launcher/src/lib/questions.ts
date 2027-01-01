// What the two questions say, in Setup, in the sheet that asks once, and in See What's Sent.

export interface QuestionRow {
  readonly symbol: "doc" | "lock" | "globe"
  readonly title: string
  readonly detail: string
}

export interface QuestionText {
  readonly title: string
  readonly text: string
  readonly rows: ReadonlyArray<QuestionRow>
  readonly later: string
  readonly yes: string
  readonly no: string
}

const later = "Either answer can be changed any time in Settings › Privacy."

export const crashQuestion = {
  title: "Send crash reports to CoD2 Unbound?",
  text: "If the game crashes, this page can send the project a report of what went wrong. The choice is yours.",
  rows: [
    {
      symbol: "doc",
      title: "What a report holds",
      detail:
        "What failed and when, which game version crashed, this page’s version, your browser and its version, your system, and where in the program it stopped.",
    },
    {
      symbol: "lock",
      title: "What is removed",
      detail:
        "Your name in the game, server addresses and extra launch options are removed. A report that may contain a CD key stays in this browser. The service is asked to leave out your network address.",
    },
    {
      symbol: "globe",
      title: "Where it goes",
      detail:
        "To this project’s report service, Sentry, hosted in the EU. Nothing is sent unless the game crashes. Each report is sent once at most.",
    },
  ],
  later,
  yes: "Send Crash Reports",
  no: "Don’t Send",
} as const satisfies QuestionText

export const usageQuestion = {
  title: "Send usage data to CoD2 Unbound?",
  text: "This page can send the project a record of how it is used, so the parts players rely on get fixed first and Player Setups can show the setups players use most. Saying yes during setup includes steps you’ve already reached or skipped.",
  rows: [
    {
      symbol: "doc",
      title: "What is sent",
      detail:
        "That you opened this page, which screens you open and what you use there, such as setup steps, the games you start (game version and graphics) and how long they ran, asking the game to join a server, the player setups you view or import, and the settings you change, with the choice you pick from a set list. With the time to the minute, this page’s version, your browser and its version, your system, your display, your browser’s language and the country you connect from.",
    },
    {
      symbol: "lock",
      title: "What never is",
      detail:
        "Your name, your CD key, server names and addresses, chat, what is in your configs, file paths, or anything you type. Your network address is used once to work out your country and continent, then discarded; nothing finer than the country is kept.",
    },
    {
      symbol: "globe",
      title: "Where it goes",
      detail:
        "To PostHog, a service hosted in the EU, where only this project can see it. A random visitor number made in this browser links your visits; turning this off forgets it.",
    },
  ],
  later,
  yes: "Send Usage Data",
  no: "Don’t Send",
} as const satisfies QuestionText

export interface PreviewRow {
  readonly title: string
  readonly detail: string
}

/** What a crash report carries, with this browser's own values. */
export const crashPreview = ({
  release,
  browser,
  system,
}: {
  readonly release: string
  readonly browser: string
  readonly system: string
}): ReadonlyArray<PreviewRow> => [
  {
    title: "What failed",
    detail: "The reason the browser or the game gave, such as “memory access out of bounds”.",
  },
  { title: "When", detail: "The time the game crashed, and the time the report was sent." },
  { title: "Report number", detail: "Made at random for this report." },
  { title: "CoD2 Unbound", detail: `${release}, in the browser` },
  { title: "Game version", detail: "CoD2x or Original 1.3, whichever crashed." },
  { title: "Browser", detail: browser },
  { title: "System", detail: system },
  {
    title: "The report",
    detail:
      "The reason, the game version, the time, and the places in the program where it stopped, as numbers. The game’s log is not in it.",
  },
  {
    title: "Never",
    detail: "Your name, your CD key, passwords, server names and addresses, or your configs.",
  },
]

export const usagePreview: ReadonlyArray<PreviewRow> = [
  {
    title: "Screens",
    detail:
      "Which screens you open, such as Servers or Settings › Display. Opening this page is counted at most once a day.",
  },
  {
    title: "Setup",
    detail: "Steps you reach or skip, including earlier steps if you say yes during this setup.",
  },
  {
    title: "Games",
    detail:
      "Each game you start, with its game version (CoD2x or Original 1.3), graphics (Direct3D 9 or DirectX 7) and whether it opened in full screen or in the tab. When the page can tell, how the game ended (closed normally or crashed) and how many minutes it ran.",
  },
  {
    title: "Servers",
    detail:
      "Refreshing the list, and which tab: All, Favorites or Recent. Asking the game to join a server: how (from the list, a favorite, a link or a typed address) and its game version when known, never which server.",
  },
  {
    title: "Player setups",
    detail:
      "The public catalogue ID of each player setup you view, try or import, such as “harrow”. That you made a loadout, checked a config, or shared or withdrew a setup, nothing more.",
  },
  {
    title: "Hosting",
    detail: "Starting a server: for people with the address or for the internet, and its game version.",
  },
  { title: "Updates", detail: "When this page was updated, with the version you had and the new one." },
  {
    title: "Settings",
    detail:
      "Which settings you change, by name. For a setting with a set list of choices, such as a switch, the game version, appearance, how the game opens or the graphics, also the choice you pick. Never what you type into a field.",
  },
  { title: "Problems", detail: "Errors this page shows you, by kind, such as “the game couldn’t start”." },
  {
    title: "Browser, your country",
    detail:
      "This page’s version, your browser and its version, your system (Windows, macOS, ChromeOS or Linux), your display’s size, your browser’s language, and the country and continent your connection comes from (worked out from your network address, which is then discarded).",
  },
  {
    title: "With every event",
    detail:
      "The time, to the minute; a random number for the event; and the visitor number. When you say yes, also where: in setup, in the question or in Settings. Each event also says it comes from the browser version and asks PostHog not to build a person profile from it.",
  },
  {
    title: "Never",
    detail:
      "Your name, your CD key, server names and addresses, chat, what is in your configs, file paths, or anything you type.",
  },
]
