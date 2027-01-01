import type { ConfigDirectoryEntry, ConfigDirectoryPopularity, ConfigSetupOrder } from "./directory-index.ts"

// How the Player Setups page groups, searches and sorts the list.

export type ConfigSetupFilter = "featured" | "classic" | "cod2x" | "modern" | "all"
export interface ConfigSetupShelf {
  readonly filter: ConfigSetupFilter
  readonly entries: ReadonlyArray<ConfigDirectoryEntry>
  readonly total: number
}

const styles = { classic: "Classic era", cod2x: "CoD2x era", modern: "Modern" } as const
const styleFilters = ["classic", "cod2x", "modern"] as const
const byName = new Intl.Collator(undefined, { sensitivity: "accent" })
const byPlayer = (left: ConfigDirectoryEntry, right: ConfigDirectoryEntry): number =>
  byName.compare(left.player, right.player)
const featuredFirst = (left: ConfigDirectoryEntry, right: ConfigDirectoryEntry): number =>
  Number(right.featured) - Number(left.featured) || byPlayer(left, right)
const keeps = (filter: ConfigSetupFilter, entry: ConfigDirectoryEntry): boolean =>
  filter === "all" || (filter === "featured" ? entry.featured : entry.styleTags.includes(styles[filter]))

export const setupFilters = (entries: ReadonlyArray<ConfigDirectoryEntry>): Array<ConfigSetupFilter> =>
  (["featured", ...styleFilters, "all"] as const).filter((filter) =>
    entries.some((entry) => keeps(filter, entry))
  )

/** The setups of a filter, or those that a search finds anywhere in the list. */
export function findSetups(
  entries: ReadonlyArray<ConfigDirectoryEntry>,
  filter: ConfigSetupFilter,
  query: string
): Array<ConfigDirectoryEntry> {
  const search = query.trim().toLocaleLowerCase()
  const shown = setupFilters(entries).includes(filter) ? filter : "all"
  return entries
    .filter((entry) =>
      search === ""
        ? keeps(shown, entry)
        : [
            entry.player,
            entry.team,
            entry.role,
            entry.era,
            entry.feel,
            entry.provenance.publishedBy,
            ...entry.styleTags,
          ].some((text) => text?.toLocaleLowerCase().includes(search))
    )
    .sort(byPlayer)
}

const figure = (
  popularity: ConfigDirectoryPopularity | null,
  id: string,
  order: ConfigSetupOrder
): number | null => {
  const counts = popularity?.setups.get(id)
  return (order === "mostImported" ? counts?.imports : order === "mostViewed" ? counts?.views : null) ?? null
}

export const setupOrders = (popularity: ConfigDirectoryPopularity | null): Array<ConfigSetupOrder> =>
  (["featuredFirst", "mostImported", "mostViewed"] as const).filter(
    (order) =>
      order === "featuredFirst" ||
      [...(popularity?.setups.keys() ?? [])].some((id) => figure(popularity, id, order) !== null)
  )

export const orderSetups = (
  entries: ReadonlyArray<ConfigDirectoryEntry>,
  order: ConfigSetupOrder,
  popularity: ConfigDirectoryPopularity | null
): Array<ConfigDirectoryEntry> =>
  order === "featuredFirst" || !setupOrders(popularity).includes(order)
    ? [...entries].sort(featuredFirst)
    : [...entries].sort(
        (left, right) =>
          (figure(popularity, right.id, order) ?? 0) - (figure(popularity, left.id, order) ?? 0)
      )

export function heroSetups(entries: ReadonlyArray<ConfigDirectoryEntry>): Array<ConfigDirectoryEntry> {
  const featured = entries.filter((entry) => entry.featured)
  return (featured.length > 0 ? featured : entries).slice(0, 5)
}

export const styleShelves = (entries: ReadonlyArray<ConfigDirectoryEntry>): Array<ConfigSetupShelf> =>
  styleFilters.flatMap((filter) => {
    const matching = entries.filter((entry) => keeps(filter, entry)).sort(featuredFirst)
    return matching.length ? [{ filter, entries: matching.slice(0, 10), total: matching.length }] : []
  })

export function eraShelves(
  entries: ReadonlyArray<ConfigDirectoryEntry>
): Array<{ readonly era: string; readonly entries: ReadonlyArray<ConfigDirectoryEntry> }> {
  const eras = [...new Set(entries.map((entry) => entry.era))]
  return eras.map((era) => ({ era, entries: entries.filter((entry) => entry.era === era) }))
}

/** Teams with more than one setup, the largest first. */
export function setupTeams(
  entries: ReadonlyArray<ConfigDirectoryEntry>
): Array<{ readonly name: string; readonly count: number }> {
  const teams = [...new Set(entries.flatMap((entry) => entry.team || []))]
  return teams
    .flatMap((name) => {
      const count = entries.filter((entry) => entry.team === name).length
      return count > 1 ? [{ name, count }] : []
    })
    .sort((left, right) => right.count - left.count || byName.compare(left.name, right.name))
}
