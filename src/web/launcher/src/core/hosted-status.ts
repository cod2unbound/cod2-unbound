import type { HostedServer } from "./hosted-server.ts"
import { gameTypeTitle, stockMap } from "./hosted-server.ts"
import { safeValue, serverGameType } from "./hosting-config.ts"
import { mapName } from "./maps.ts"
import { firstCharacters, withoutColors } from "./text.ts"

// What a running server answers about its match and its players.

export interface HostedPlayer {
  readonly id: number
  readonly name: string
  readonly score: number
  readonly ping: number
}

export interface HostedStatus {
  readonly map: string
  readonly gameType: string
  readonly maxPlayers: number
  readonly players: readonly HostedPlayer[]
  /** zPAM's line about the match, such as “Round 3 | MR15”. */
  readonly matchInfo: string | null
}

function whole(text: string | undefined): number | null {
  const value = /^[+-]?\d+$/.test(text ?? "") ? Number(text) : Number.NaN
  return value >= -2147483648 && value <= 2147483647 ? value : null
}

export function parseHostedStatus(response: string): HostedStatus | null {
  const [first = "", second, ...rows] = response.split("\n")
  if (second === undefined || !first.endsWith("statusResponse")) return null
  const fields = new Map<string, string>()
  const pairs = second.split("\\")
  for (let index = 1; index + 1 < pairs.length; index += 2) fields.set(pairs[index]!.toLowerCase(), pairs[index + 1]!)
  const players: HostedPlayer[] = []
  for (const [id, row] of rows.entries()) {
    const [, scoreText, pingText, name] = /^ *([^ ]+) +([^ ]+) +(.+)$/.exec(row) ?? []
    const [score, ping] = [whole(scoreText), whole(pingText)]
    if (name !== undefined && score !== null && ping !== null) players.push({ id, name: name.replaceAll(/^"+|"+$/g, ""), score, ping })
  }
  const match = withoutColors(fields.get("_match_info") ?? fields.get("_match_round") ?? "").replaceAll(/[\u0000-\u001f\u007f]/g, "").trim()
  return {
    map: fields.get("mapname") ?? "",
    gameType: fields.get("g_gametype") ?? "",
    maxPlayers: whole(fields.get("sv_maxclients")) ?? 0,
    players,
    matchInfo: firstCharacters(match, 60) || null,
  }
}

export interface HostedOverview {
  readonly playerCount: string
  readonly map: string
  readonly gameType: string
  readonly full: boolean
}

/** A running server at a glance. Without a status it is still starting. */
export function hostedOverview(server: HostedServer, status: HostedStatus | null): HostedOverview {
  const limit = status !== null && status.maxPlayers > 0 ? status.maxPlayers : server.players
  const type = gameTypeTitle(status?.gameType ?? serverGameType(server))
  return {
    playerCount: `${status?.players.length ?? "—"} / ${limit}`,
    map: status?.map ? mapName(stockMap(status.map)) : "Waiting for status",
    gameType: status?.matchInfo ? `${type} · ${status.matchInfo}` : type,
    full: status !== null && status.players.length >= limit,
  }
}

/** The command that removes a player, or null when the name could mean another player or isn't safe to send. The game
 *  finds players by name only, and they choose their own names. */
export function kickCommand(roster: readonly HostedPlayer[], player: HostedPlayer): string | null {
  const plain = withoutColors(player.name)
  const same = (name: string): boolean => name.toLowerCase() === plain.toLowerCase()
  if (!/^[ -~]+$/.test(plain) || safeValue(plain, 32) !== plain) return null
  if (!roster.some(row => row.id === player.id && row.name === player.name)) return null
  return roster.filter(row => same(row.name) || same(withoutColors(row.name))).length === 1 ? `kick "${plain}"` : null
}
