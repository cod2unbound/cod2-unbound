import { utf8Bytes } from "./bytes.ts"
import type { GameEdition } from "./game-settings.ts"
import { isObject, member, parseJson } from "./json.ts"
import type { JsonValue } from "./json.ts"
import { capitalized } from "./text.ts"

// A server the player hosts, as the launchers save it, and the choices its form offers.

/** Whom the server tells about itself: players it is given to, or everyone through the public list. */
export type HostedReach = "network" | "listed"
export type HostedRules = "public" | "zpam"

export interface HostedServer {
  readonly id: string
  readonly name: string
  readonly engine: GameEdition
  readonly reach: HostedReach
  readonly players: number
  readonly joinPassword: string
  readonly adminPassword: string
  readonly rules: HostedRules
  readonly gameType: string
  readonly friendlyFire: boolean
  /** zPAM's game type and format, such as sd:comp_mr15. */
  readonly matchMode: string
  readonly maps: ReadonlyArray<string>
  readonly port: number
  /** The mod's folder, empty for none. */
  readonly mod: string
  readonly voiceChat: boolean
  readonly allowDownload: boolean
  readonly downloadAddress: string
}

export const defaultServerPort = 28_960

export const newHostedServer = (
  id: string = crypto.randomUUID(),
  engine: GameEdition = "cod2x"
): HostedServer => ({
  id,
  name: "My Server",
  engine,
  reach: "network",
  players: 12,
  joinPassword: "",
  adminPassword: randomPassword(),
  rules: "public",
  gameType: "tdm",
  friendlyFire: false,
  matchMode: "sd:comp",
  maps: ["mp_toujane", "mp_carentan", "mp_burgundy"],
  port: defaultServerPort,
  mod: "",
  voiceChat: false,
  allowDownload: true,
  downloadAddress: "",
})

/** Sixteen characters without the ones that look alike. */
export function randomPassword(): string {
  const alphabet = "abcdefghjkmnpqrstuvwxyz23456789"
  let password = ""
  while (password.length < 16) {
    for (const value of crypto.getRandomValues(new Uint8Array(32))) {
      // Values past the last whole round of the alphabet would favor its first letters.
      if (value < 248 && password.length < 16) {
        password += alphabet.charAt(value % alphabet.length)
      }
    }
  }
  return password
}

/** The last port that the game's own search of a local network asks. */
export const lastListedPort = (server: HostedServer): number => (server.engine === "cod2x" ? 28_991 : 28_963)

function serverFrom(value: JsonValue): HostedServer | null {
  const text = (name: string): string | null => {
    const found = member(value, name)
    return typeof found === "string" ? found : null
  }
  const whole = (name: string): number | null => {
    const found = member(value, name)
    return typeof found === "number" && Number.isInteger(found) ? found : null
  }
  if (!isObject(value)) {
    return null
  }
  const [id, name, joinPassword, adminPassword] = [
    text("id"),
    text("name"),
    text("joinPassword"),
    text("adminPassword"),
  ]
  const [gameType, matchMode, players, port] = [
    text("gameType"),
    text("matchMode"),
    whole("players"),
    whole("port"),
  ]
  const [engine, reach, rules] = [text("engine"), text("reach"), text("rules")]
  const [friendlyFire, maps, allowDownload] = [
    member(value, "friendlyFire"),
    member(value, "maps"),
    member(value, "allowDownload") ?? true,
  ]
  if (
    !id ||
    name === null ||
    joinPassword === null ||
    adminPassword === null ||
    gameType === null ||
    matchMode === null
  ) {
    return null
  }
  if (
    players === null ||
    port === null ||
    typeof friendlyFire !== "boolean" ||
    typeof allowDownload !== "boolean"
  ) {
    return null
  }
  const voiceChat = member(value, "voiceChat") ?? false
  if (typeof voiceChat !== "boolean") {
    return null
  }
  if (engine !== "original" && engine !== "cod2x") {
    return null
  }
  if (reach !== "network" && reach !== "listed") {
    return null
  }
  if (rules !== "public" && rules !== "zpam") {
    return null
  }
  if (!Array.isArray(maps) || !maps.every((map: JsonValue) => typeof map === "string")) {
    return null
  }
  // Older lists have neither the voice setting nor the custom file options.
  return {
    id,
    name,
    engine,
    reach,
    players,
    joinPassword,
    adminPassword,
    rules,
    gameType,
    friendlyFire,
    matchMode,
    maps,
    port,
    voiceChat,
    mod: text("mod") ?? "",
    allowDownload,
    downloadAddress: text("downloadAddress") ?? "",
  }
}

/** The saved list. Throws when it cannot be read, so that a damaged list is never taken for an empty one. */
export function readHostedServers(data: Uint8Array): ReadonlyArray<HostedServer> {
  const list = parseJson(data)
  const servers = Array.isArray(list) ? list.map(serverFrom) : [null]
  if (!servers.every((server) => server !== null)) {
    throw new SyntaxError("The hosted server list is invalid.")
  }
  return servers
}

export const writeHostedServers = (servers: ReadonlyArray<HostedServer>): Uint8Array =>
  utf8Bytes(JSON.stringify(servers))

export interface HostingChoice {
  readonly id: string
  readonly title: string
}

const choices = (list: Readonly<Record<string, string>>): ReadonlyArray<HostingChoice> =>
  Object.entries(list).map(([id, title]) => ({ id, title }))

export const gameTypes = choices({
  tdm: "Team Deathmatch",
  dm: "Deathmatch",
  sd: "Search & Destroy",
  ctf: "Capture the Flag",
  hq: "Headquarters",
})

export const matchModes = choices({
  "sd:comp": "Search & Destroy · match",
  "sd:comp_mr15": "Search & Destroy · first to 16",
  "sd:comp_mr10": "Search & Destroy · first to 11",
  "sd:comp_2v2": "Search & Destroy · 2 v 2",
  "sd:comp_rifle": "Search & Destroy · rifles only",
  "sd:comp_lan": "Search & Destroy · LAN",
  "tdm:comp": "Team Deathmatch · match",
  "dm:comp": "Deathmatch · match",
  "ctf:comp": "Capture the Flag · match",
  "hq:comp": "Headquarters · match",
  "sd:pub": "Search & Destroy · public rules",
})

export const hostedMaps: ReadonlyArray<string> = [
  "breakout",
  "brecourt",
  "burgundy",
  "carentan",
  "dawnville",
  "decoy",
  "downtown",
  "farmhouse",
  "harbor",
  "leningrad",
  "matmata",
  "railyard",
  "rhine",
  "toujane",
  "trainstation",
].map((map) => `mp_${map}`)

/** zPAM brings its own copies of the game's maps, named mp_toujane_fix. */
export const stockMap = (map: string): string => map.replace(/_fix$/, "")

export const matchModeTitle = (id: string): string => matchModes.find((mode) => mode.id === id)?.title ?? id

/** A folder's or file's name as a title: old_mill.iwd is Old Mill, and a short one such as awe is AWE. */
export function tidyName(name: string): string {
  const plain = name.replace(/\.iwd$/, "")
  if (plain.length <= 4 && !plain.includes("_")) {
    return plain.toUpperCase()
  }
  return plain.split(/[_-]/).filter(Boolean).map(capitalized).join(" ")
}

export const gameTypeTitle = (id: string): string =>
  gameTypes.find((type) => type.id === id)?.title ?? tidyName(id)
