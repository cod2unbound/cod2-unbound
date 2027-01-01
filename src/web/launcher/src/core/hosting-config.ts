import type { CustomMap, HostedContent } from "./hosted-content.ts"
import {
  activeMod,
  checkDownloadAddress,
  customMaps,
  hostedFileTitle,
  mapArchivesOf,
  serverGameTypes,
} from "./hosted-content.ts"
import type { HostedServer } from "./hosted-server.ts"
import {
  defaultServerPort,
  gameTypeTitle,
  hostedMaps,
  lastListedPort,
  matchModeTitle,
  stockMap,
} from "./hosted-server.ts"
import type { ZpamRelease } from "./zpam-release.ts"
import { zpamProjectUrl } from "./zpam-release.ts"

// The config a hosted server runs, and the files to run the same server on another computer.

/** The game looks for a config in the mod's folder before main, and many mods carry a sample server.cfg: a name of
 *  the launcher's own keeps the host's settings the ones the server runs. */
export const serverConfigName = "unbound_server.cfg"

/** A port next to a taken one: first those that a search of a local network finds. */
export function otherPort(server: HostedServer, free: (port: number) => boolean): number {
  for (let port = defaultServerPort; port <= lastListedPort(server); port++) {
    if (port !== server.port && free(port)) {
      return port
    }
  }
  const current = Math.min(Math.max(server.port, 1025), 65_535)
  for (let port = current + 1; port <= Math.min(current + 50, 65_535); port++) {
    if (free(port)) {
      return port
    }
  }
  return current < 65_535 ? current + 1 : defaultServerPort
}

/** A value that cannot leave its quotes or start a command of its own, in letters the game has. */
export function safeValue(value: string, limit = 128): string {
  const text = value.replaceAll(/[^ !#-:<-~\u0080-\u00ff]/g, "").replaceAll(/\/+/g, "/")
  return text
    .replaceAll(/^[\s\u0085]+|[\s\u0085]+$/g, "")
    .slice(0, limit)
    .replace(/\\+$/, "")
}

export const safePassword = (value: string): string =>
  safeValue(value, 32).replaceAll(" ", "").replace(/\\+$/, "")

export const isMapName = (name: string): boolean => /^[A-Za-z0-9_]{1,64}$/.test(name)

/** The maps a server starts with. One that no file brings any more is left out when the files are known. */
export function serverMaps(
  server: HostedServer,
  content: HostedContent | null = null
): ReadonlyArray<string> {
  const known = new Set([
    ...hostedMaps,
    ...(content === null ? [] : customMaps(server, content)).map(({ map }: CustomMap) => map.toLowerCase()),
  ])
  const maps = server.maps.filter(
    (map) =>
      isMapName(map) &&
      (content === null || known.has(map.toLowerCase()) || known.has(stockMap(map.toLowerCase())))
  )
  return maps.length === 0 ? ["mp_toujane"] : maps
}

const matchParts = (server: HostedServer): ReadonlyArray<string> =>
  server.matchMode.split(":").filter(Boolean)

export function serverGameType(server: HostedServer, content: HostedContent = []): string {
  const type = server.rules === "zpam" ? (matchParts(server)[0] ?? "sd") : server.gameType
  return serverGameTypes(server, content).some(({ id }) => id === type) ? type : "tdm"
}

function matchFormat(server: HostedServer): string {
  const format = matchParts(server)[1] ?? "comp"
  return /^[A-Za-z0-9_]+$/.test(format) ? format : "comp"
}

interface ConfigLine {
  readonly name: string
  readonly value: string
  readonly comment: string
}

function configLines(
  server: HostedServer,
  passwords: boolean,
  content: HostedContent
): ReadonlyArray<ConfigLine> {
  const lines: Array<ConfigLine> = []
  const add = (name: string, value: string, comment: string): void =>
    void lines.push({ name, value, comment })
  const type = serverGameType(server, content)
  const join = safePassword(server.joinPassword)
  const zpam = server.rules === "zpam"
  const addDownloads = (): void =>
    server.allowDownload
      ? add("sv_allowDownload", "1", "Players who lack this server’s custom files download them from it")
      : add("sv_allowDownload", "0", "The server doesn’t send its custom files to players")

  add("sv_hostname", safeValue(server.name, 64), "The name players see in the server list")
  add(
    "sv_maxclients",
    String(Math.min(Math.max(server.players, 2), 64)),
    "How many players can be on the server at once"
  )
  add(
    "sv_voice",
    server.engine === "original" && server.voiceChat ? "1" : "0",
    "Voice chat for Original 1.3 players"
  )
  add(
    "g_password",
    join !== "" && !passwords ? "CHANGE_ME" : join,
    "Password to join, empty for an open server"
  )
  add(
    "rcon_password",
    passwords ? safePassword(server.adminPassword) : "CHANGE_ME",
    "Admin password, for controlling the server from inside the game. Empty turns that off"
  )
  add("g_gametype", type, `Game type: ${gameTypeTitle(type)}`)
  if (zpam) {
    add("pam_mode", matchFormat(server), `zPAM’s match format: ${matchModeTitle(server.matchMode)}`)
    add("sv_wwwDownload", "1", "Players’ games fetch zPAM and its maps over the web")
    add("sv_wwwBaseURL", "http://cod2x.me/zpam", "Where they fetch them from, zPAM’s own default")
    if (content.length > 0) {
      addDownloads()
    }
  } else {
    add("scr_friendlyfire", server.friendlyFire ? "1" : "0", "Friendly fire: 1 on, 0 off")
    add("sv_pure", "1", "Players must have the same game files as the server")
    if (content.length === 0) {
      add("sv_allowDownload", "0", "The server doesn’t send files to players")
    } else {
      addDownloads()
      const { address } = checkDownloadAddress(server.downloadAddress)
      if (!server.allowDownload) {
        add("sv_wwwDownload", "0", "Nor does it send players to a web address for them")
      } else if (address === null) {
        add("sv_wwwDownload", "0", "The server sends the custom files itself")
      } else {
        add("sv_wwwDownload", "1", "Players’ games fetch the custom files from a web address")
        add(
          "sv_wwwBaseURL",
          address,
          "The address. Each file is under it in its own folder, as main/name.iwd"
        )
      }
    }
  }
  add(
    "sv_maprotation",
    serverMaps(server, content)
      .map((map) => (zpam ? `map ${map}` : `gametype ${type} map ${map}`))
      .join(" "),
    "Maps, in order"
  )
  add("g_log", "games_mp.log", "The game’s own log of joins, kills and rounds")
  return lines
}

/** Players have to learn from the server's answer whether it sends files, so that setting is published too. */
const setCommand = (name: string, command = "set"): string => (name === "sv_allowDownload" ? "sets" : command)

export interface ConfigOptions {
  /** zPAM's own server.cfg, which match rules fill in. */
  readonly template?: string | null
  /** False writes CHANGE_ME in the place of each password. */
  readonly passwords?: boolean
  readonly content?: HostedContent
}

export function serverConfig(
  server: HostedServer,
  { template = null, passwords = true, content = [] }: ConfigOptions = {}
): string {
  const lines = configLines(server, passwords, content)
  if (template !== null && server.rules === "zpam") {
    return filledTemplate(template, lines)
  }
  return [
    `// ${safeValue(server.name, 64)}: written by CoD2 Unbound. Lines starting with // are comments.`,
    ...lines.flatMap(({ name, value, comment }) => [
      `// ${comment}`,
      `${setCommand(name)} ${name} "${value}"`,
    ]),
    "// Start on the first map of the rotation",
    "map_rotate",
    "",
  ].join("\n")
}

function filledTemplate(template: string, lines: ReadonlyArray<ConfigLine>): string {
  const managed = new Map(lines.map((line) => [line.name.toLowerCase(), line]))
  const written = new Set<string>()
  const output: Array<string> = []
  const render = ({ name, value, comment }: ConfigLine, command?: string): string =>
    `${setCommand(name, command)} ${name} "${value}"  // ${comment}`
  let started = false
  for (const line of template.split("\n").map((raw) => raw.replace(/\r$/, ""))) {
    const words = line.split(/[ \t]+/).filter(Boolean)
    const [command = "", name = ""] = words
    const replacement = /^set[as]?$/i.test(command) ? managed.get(name.toLowerCase()) : undefined
    if (replacement !== undefined) {
      // A second line for the same setting could still hold zPAM's sample password.
      if (!written.has(replacement.name)) {
        output.push(render(replacement, command))
      }
      written.add(replacement.name)
    } else if (words.length === 2 && command.toLowerCase() === "map") {
      if (!started) {
        output.push("map_rotate")
      }
      started = true
    } else {
      output.push(line)
    }
  }
  const extra = lines.filter((line) => !written.has(line.name)).map((line) => render(line))
  const start = output.lastIndexOf("map_rotate")
  output.splice(start < 0 ? output.length : start, 0, ...extra)
  if (!started) {
    output.push("map_rotate")
  }
  return output.join("\n") + (output.at(-1) === "" ? "" : "\n")
}

/** The name of an exported folder, from the server's name. */
export const exportName = (server: Pick<HostedServer, "name">): string =>
  server.name
    .toLowerCase()
    .split(/[^a-z0-9]+/)
    .filter(Boolean)
    .join("-")
    .slice(0, 48) || "cod2-server"

export interface ExportOptions {
  readonly template: string | null
  readonly release: ZpamRelease | null
  readonly passwords: boolean
  /** False gives a server with match rules the game's own rules. */
  readonly matchSettings: boolean
  readonly content?: HostedContent
}

/** The files to run this server from a game folder on another computer, by name. */
export function exportServer(
  saved: HostedServer,
  { template, release, passwords, matchSettings, content = [] }: ExportOptions
): ReadonlyMap<string, string> {
  const server: HostedServer =
    saved.rules === "zpam" && !matchSettings
      ? { ...saved, rules: "public", gameType: serverGameType(saved) }
      : saved
  const name = serverConfigName
  const listed = server.reach === "listed"
  const mod = activeMod(server, content)
  const options = `+set net_port ${server.port} +set dedicated ${listed ? 2 : 1}${mod === null ? "" : ` +set fs_game ${mod.name}`} +exec ${name}`
  const note = listed
    ? ""
    : '# The Linux server lists itself on the public master servers whatever "dedicated" says. README.txt has the way round it.\n'
  return new Map([
    [name, serverConfig(server, { template, passwords, content })],
    [
      "start-linux.sh",
      `#!/bin/sh\n# Run from the game folder, beside main/. ${name} goes into main/.\n${note}./cod2_lnxded ${options}\n`,
    ],
    [
      "start-windows.bat",
      `@echo off\r\nrem Run from the game folder, beside main\\. ${name} goes into main\\.\r\nCoD2MP_s.exe ${options}\r\n`,
    ],
    ["README.txt", readMe(server, content, release, passwords)],
  ])
}

function readMe(
  server: HostedServer,
  content: HostedContent,
  release: ZpamRelease | null,
  passwords: boolean
): string {
  const name = serverConfigName
  const cod2x = server.engine === "cod2x"
  const parts = [
    `${safeValue(server.name, 64)}: server files written by CoD2 Unbound\n\n` +
      `1. Copy ${name} into the main folder of a Call of Duty 2 install on the server, patched to 1.3${cod2x ? " with CoD2x installed (https://github.com/callofduty2x/CoD2x)" : ""}.\n` +
      "2. Start the server with start-linux.sh or start-windows.bat from the game folder.\n" +
      `3. Open UDP port ${server.port} to the server.\n\nGame files are not included: use your own licensed copy.\n`,
  ]
  if (cod2x) {
    parts.push(
      "Who can join is decided by the CoD2x on that machine: a CoD2x server takes players on its own version or a newer one.\n\n"
    )
  }
  if (!passwords) {
    parts.push(`Passwords are not included. Replace every CHANGE_ME in ${name} before starting.\n\n`)
  }
  if (content.length > 0) {
    const archives = mapArchivesOf(content)
    const mod = activeMod(server, content)
    if (archives.length > 0) {
      parts.push(
        `Custom maps, not included: copy ${archives.map((file) => file.name).join(", ")} into main/ beside ${name}.\n`
      )
    }
    if (mod !== null) {
      parts.push(
        `The mod ${hostedFileTitle(mod)}, not included: copy its folder ${mod.name} beside main/, with ${mod.archives.join(", ")} in it. The start commands load it.\n`
      )
    }
    parts.push(
      server.allowDownload
        ? "Players who lack these files download them from the server. Keep them on that machine as they are here.\n\n"
        : "Players need these files already to join.\n\n"
    )
  }
  if (server.rules === "zpam") {
    parts.push(
      `This server uses zPAM${release === null ? "" : ` ${release.version}`}, which is not included. Download ${release?.asset ?? "its archive"} from ${zpamProjectUrl}/releases and copy its .iwd files into main/ beside ${name}.\n`,
      "A zPAM server asks CoD2x’s update service for newer versions, and players’ games fetch zPAM’s maps from cod2x.me.\n\n"
    )
  }
  parts.push(
    server.reach === "listed"
      ? "The server lists itself on the public master servers. On Windows, change dedicated to 1 in start-windows.bat to keep it unlisted. A Linux server always lists itself: see below.\n\n"
      : "On Windows this server stays unlisted: nothing is announced.\n\n"
  )
  parts.push(
    "On Linux the game's server program ignores the dedicated setting and always reports to the public master server, so the server shows in everyone's server list. To keep a Linux server unlisted, add this line to /etc/hosts on that machine before you start it:\n\n127.0.0.1 cod2master.activision.com\n\n"
  )
  if (cod2x) {
    parts.push("A CoD2x server also reports to CoD2x's own master, master.cod2x.me.\n")
  }
  return parts.join("")
}
