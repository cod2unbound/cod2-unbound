// What the rest of the page needs to know about Configs before Configs itself is loaded.

export const configsHash = "#configs"

export const isConfigsHash = (hash: string): boolean =>
  hash === configsHash || hash.startsWith(`${configsHash}/`)

/** The loadout in use, whichever that is. */
export const loadoutsHash = `${configsHash}/loadout`
/** Check-up for the loadout in use, measured in the match that ended then. */
export const checkupHash = (endedAt: string): string =>
  `${loadoutsHash}//checkup/${encodeURIComponent(endedAt)}`

/** Where the page keeps records of its own: the list of Player Setups and what was shared. */
export const recordsFolder = "launcher"
