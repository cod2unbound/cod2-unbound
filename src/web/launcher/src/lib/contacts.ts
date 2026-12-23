// Settings › Privacy: every address this page or the game talks to, and when. Each line is a promise. A part that
// starts talking to someone new adds its line here, and one that stops takes it away.

export interface Contact {
  readonly who: string
  readonly when: string
}

/** `crash` and `usage` say whether this build has a service to send reports and usage data to. */
export const contacts = ({ crash, usage }: { readonly crash: boolean; readonly usage: boolean }): readonly Contact[] => [
  { who: "This site", when: "This page and its files." },
  { who: "cod2unbound.com", when: "The news on Home, asked for once when this page opens." },
  { who: "The CoD2 Unbound relay", when: "A browser cannot send the game’s own kind of traffic, so everything the game sends goes through the relay, which passes it on. It sees where each message is going. It keeps no record of your key, your name or the servers you join. For CoD2x servers it works out an ID from your CD key to check it, and forgets it after 15 minutes." },
  { who: "Master servers", when: "Through the relay: Activision’s and the CoD2x project’s, asked for server addresses when the server list refreshes, on the Servers page or in the game." },
  { who: "Activision’s key server", when: "Through the relay, when the game checks your key for online play, as the original game does: your CD key, a hash of it and your anonymous-play setting." },
  { who: "Game servers", when: "Through the relay. Servers in the list are asked for their status when it refreshes. A server you join gets your player name, a hash of your CD key, game settings and a server password if used. A CoD2x server also gets an ID worked out from your CD key, which its bans go by. It also shows that you play in a browser. It sees the relay’s network address, not yours." },
  { who: "Addresses a server names", when: "A server can name a web address for the game to download maps and mods from. These are fetched through the relay as well." },
  { who: "zPAM’s and CoD2x’s downloads", when: "Through this site, which gets them from their projects’ releases on GitHub. It looks up the newest zPAM when a server you host has competitive rules. zPAM, and CoD2x’s menus and icons, are fetched only when you choose to get them. GitHub sees this site’s network address, not yours." },
  { who: "GitHub", when: "Only when you choose Report a Problem. It opens a GitHub form in a new tab with the page and game versions, your browser, your system, your graphics choice and the size of the window already filled in." },
  ...(crash ? [{ who: "Crash reports", when: "Only with the crash reports switch above on, when the game crashed. They go to Sentry, hosted in the EU." }] : []),
  ...(usage ? [{ who: "PostHog, in the EU", when: "While you use this page, only if usage data is on. What you open and use, never who you are." }] : []),
]
