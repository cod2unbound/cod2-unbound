import { capitalized, firstCharacters } from "./text.ts"

// The game's own maps and game types by the names players know.

export type MapScenery = "desert" | "europe" | "winter"

interface StockMap {
  readonly name: string
  readonly region: string
  readonly scenery: MapScenery
}

const sceneries: ReadonlyArray<MapScenery> = ["desert", "europe", "winter"]
const stock: ReadonlyMap<string, StockMap> = new Map([
  ["toujane", { name: "Toujane", region: "NORTH AFRICA", scenery: "desert" }],
  ["matmata", { name: "Matmata", region: "NORTH AFRICA", scenery: "desert" }],
  ["decoy", { name: "Decoy", region: "NORTH AFRICA", scenery: "desert" }],
  ["carentan", { name: "Carentan", region: "NORMANDY", scenery: "europe" }],
  ["brecourt", { name: "Brécourt", region: "NORMANDY", scenery: "europe" }],
  ["dawnville", { name: "Dawnville", region: "NORMANDY", scenery: "europe" }],
  ["breakout", { name: "Breakout", region: "NORMANDY", scenery: "europe" }],
  ["farmhouse", { name: "Farmhouse", region: "NORMANDY", scenery: "europe" }],
  ["trainstation", { name: "Trainstation", region: "NORMANDY", scenery: "europe" }],
  ["burgundy", { name: "Burgundy", region: "FRANCE", scenery: "europe" }],
  ["rhine", { name: "Rhine", region: "GERMANY", scenery: "europe" }],
  ["leningrad", { name: "Leningrad", region: "EASTERN FRONT", scenery: "winter" }],
  ["railyard", { name: "Railyard", region: "EASTERN FRONT", scenery: "winter" }],
  ["harbor", { name: "Harbor", region: "EASTERN FRONT", scenery: "winter" }],
  ["downtown", { name: "Downtown", region: "EASTERN FRONT", scenery: "winter" }],
  ["stalingrad", { name: "Stalingrad", region: "EASTERN FRONT", scenery: "winter" }],
])

/** A map's name without mp_, in lower case. Null when no map can have this name. */
export function mapKey(map: string): string | null {
  if (!/^[A-Za-z0-9_]{1,64}$/.test(map)) {
    return null
  }
  return map.toLowerCase().replace(/^mp_/, "") || null
}

export const isStockMap = (key: string): boolean => stock.has(key)

export function mapName(map: string): string {
  const key = mapKey(map)
  if (key === null) {
    return "Unknown map"
  }
  return stock.get(key)?.name ?? key.split("_").filter(Boolean).map(capitalized).join(" ")
}

export const mapRegion = (map: string): string | null => stock.get(mapKey(map) ?? "")?.region ?? null

export function mapScenery(map: string): MapScenery {
  const key = mapKey(map)
  if (key === null) {
    return "desert"
  }
  let seed = 0
  for (let index = 0; index < key.length; index++) {
    seed = (seed * 31 + key.charCodeAt(index)) & 0xff_ff
  }
  return stock.get(key)?.scenery ?? sceneries[seed % 3]
}

const modes = new Map([
  ["tdm", "Team Deathmatch"],
  ["dm", "Deathmatch"],
  ["sd", "Search & Destroy"],
  ["hq", "Headquarters"],
  ["ctf", "Capture the Flag"],
])

export function modeCode(code: string): string {
  const trimmed = code.replaceAll(/^[\t\p{Zs}]+|[\t\p{Zs}]+$/gu, "")
  return trimmed === "" ? "—" : firstCharacters(trimmed, 12).toUpperCase()
}

export const modeName = (code: string): string => modes.get(code.toLowerCase()) ?? modeCode(code)
