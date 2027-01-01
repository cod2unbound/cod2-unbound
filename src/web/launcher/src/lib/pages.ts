// The pages this build has, in the order of the bar at the top. A page adds its name here when it exists, and the bar,
// Jump to, the shortcuts and the news follow.

const order = ["home", "servers", "library", "configs"] as const
export type PageName = (typeof order)[number]

const built: ReadonlySet<PageName> = new Set(["home", "servers", "library", "configs"])

export const pageLabels: Readonly<Record<PageName, string>> = {
  home: "Home",
  servers: "Servers",
  library: "Library",
  configs: "Configs",
}
export const hasPage = (name: PageName): boolean => built.has(name)
export const pages: ReadonlyArray<PageName> = order.filter(hasPage)
