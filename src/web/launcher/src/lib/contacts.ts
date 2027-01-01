// Settings › Privacy: every address this page or the game talks to, and when. Each line is a promise. A part that
// starts talking to someone new adds its line here, and one that stops takes it away.

import { tips } from "./tips.ts"

export interface Contact {
  readonly who: string
  readonly when: string
}

/** `crash` and `usage` say whether this build has a service to send reports and usage data to, `steam` whether setup can offer a download from Steam. */
export const contacts = ({
  crash,
  usage,
  steam = false,
}: {
  readonly crash: boolean
  readonly usage: boolean
  readonly steam?: boolean
}): ReadonlyArray<Contact> => [
  { who: "This site", when: "This page and its files." },
  {
    who: "cod2unbound.com",
    when: "The news on Home, asked for once when this page opens. The list of player setups and how often each is used, when GitHub doesn’t answer. When you share a loadout, it gets the loadout’s settings and binds without your name or passwords, the player name you type for it, how many lines were left out and why, the game version and this page’s version. Stop Sharing asks it to take that back.",
  },
  {
    who: "The CoD2 Unbound relay",
    when: "A browser cannot send the game’s own kind of traffic, so everything the game sends goes through the relay, which passes it on. It sees your network address, which it uses to limit how much one connection can ask for, and where each message is going. It keeps no record of your name or the servers you join, and never keeps your CD key itself. It works out an ID and a hash from the key, to check what your game tells a server, and keeps both in memory for up to 12 hours after you last play. While you play, it also holds your game’s goodbye in memory, and sends it to the server if this page closes. In a match that someone hosts in a browser, it gives the host’s game a number made from your ID, so that a kick or ban meets only you. The match keeps that number and the hash until it ends.",
  },
  {
    who: "Master servers",
    when: "Through the relay: Activision’s and the CoD2x project’s, asked for server addresses when the server list refreshes, on the Servers page or in the game. This browser keeps the last list, without the players on it, and shows it with its age until you refresh.",
  },
  {
    who: "Activision’s key server",
    when: "Through the relay, when the game checks your key for online play, as the original game does: your CD key, a hash of it and your anonymous-play setting. When you host, your game also asks it about each player who joins, with the network address they come from and the hash of their CD key, if their game sent one. For a player in a browser that address is the relay’s.",
  },
  ...(steam
    ? [
        {
          who: "Steam",
          when: "Only when you choose Download from Steam in setup. Your sign-in is sealed between this page and Steam; our server only passes it on and can’t read it. The game’s files come through it too, and it keeps none of them. It counts how much your network address fetches, in memory for up to a day and a half. Steam sees our server’s network address, not yours.",
        },
      ]
    : []),
  {
    who: "Game servers",
    when: "Through the relay. Servers in the list are asked for their status while someone looks at the list and for a minute after. The relay shares their answers with everyone who looks, and keeps them for 45 seconds, without the players’ names. The server you select and the ones you saved are asked for you alone. A server you join gets your player name, a hash of your CD key, game settings and a server password if used. A CoD2x server also gets an ID worked out from your CD key, which its bans go by. It also shows that you play in a browser. It sees the relay’s network address, not yours.",
  },
  {
    who: "Addresses a server names",
    when: "A server can name a web address for the game to download maps and mods from. These are fetched through the relay as well.",
  },
  {
    who: "Servers you host",
    when: "Only while one runs. Players reach it through the relay, at an address that the relay gives it. Set to The Internet, the relay lists it on Activision’s master servers, and a CoD2x server on the CoD2x project’s too, with its settings and the names, scores and pings of the players on it. Maps and mods that you add to a server go to players who join without them, unless you turn player downloads off.",
  },
  {
    who: "zPAM’s and CoD2x’s downloads",
    when: "Through this site, which gets them from their projects’ releases on GitHub. It looks up the newest zPAM when a server you host has competitive rules. zPAM, and CoD2x’s menus and icons, are fetched only when you choose to get them. GitHub sees this site’s network address, not yours.",
  },
  {
    who: "cod2unbound.com, for reports",
    when: "When you open Report a Problem, to learn whether it takes reports, and when you send one: what you wrote and the details you left ticked, with keys, passwords and addresses blanked. It posts them as a public issue on GitHub. It counts reports under a scrambled code for your connection, by the hour and by the day, and doesn’t keep your network address. It also keeps a checksum of the text, so that the same report isn’t posted twice. Both go a day after the last report.",
  },
  {
    who: "GitHub",
    when: "The list of player setups, how often each is used and the setup you look at, when you open Player Setups, Saved or a setup in Configs. In Report a Problem, only when you press a button: Look on GitHub asks it for issues with up to five words of what you wrote, and Open GitHub opens its own form in a new tab, with your report and the same details filled in. GitHub sees your network address.",
  },
  {
    who: "An address you type",
    when: "Only when you import a config from a link in Configs. The server at that address is asked for the file and sees your network address.",
  },
  ...(tips.page === null ? [] : [tips.contact]),
  ...(crash
    ? [
        {
          who: "Crash reports",
          when: "Only with the crash reports switch above on, when the game crashed. They go to Sentry, hosted in the EU.",
        },
      ]
    : []),
  ...(usage
    ? [
        {
          who: "PostHog, in the EU",
          when: "While you use this page, only if usage data is on. What you open and use, never who you are.",
        },
      ]
    : []),
]
