import { isObject, member, parseJson } from "../core/json.ts"
import type { JsonValue } from "../core/json.ts"
import { pageEnv } from "./env.ts"

// What's New: the project's own news file, the one the desktop launchers read. Plain text only: a title, a sentence,
// and a link to GitHub or a place in the launcher to open. The file is asked for once, when the page opens.

export const newsAddress = "https://cod2unbound.com/update/news.json"
const largest = 65_536
const shownItems = 5
const places = ["configs", "servers", "library", "updates"] as const
export type NewsPlace = (typeof places)[number]

export interface NewsItem {
  /** "19 DEC", or "NEXT" for what comes next. */
  readonly stamp: string
  readonly title: string
  readonly summary: string
  readonly link: string | null
  readonly open: NewsPlace | null
}

export interface News {
  /** Newest first, then what comes next. */
  readonly items: ReadonlyArray<NewsItem>
  readonly checked: Date | null
  readonly state: "asking" | "ready" | "failed"
}

/** Shown until the news has arrived. */
const builtIn: NewsItem = {
  stamp: "NOW",
  title: "CoD2 Unbound in your browser",
  summary: "The same game, in a tab. Nothing to install.",
  link: null,
  open: null,
}

/** One line of plain text: control characters become spaces and runs of spaces close up. */
function text(value: JsonValue | undefined, limit: number): string {
  if (typeof value !== "string") {
    return ""
  }
  const line = [...value.slice(0, 2000)]
    .map((character) => (/[\p{Cc}\p{Zl}\p{Zp}]/u.test(character) ? " " : character))
    .join("")
    .split(" ")
    .filter((part) => part !== "")
    .join(" ")
  const letters = [...line]
  return letters.length > limit
    ? `${letters
        .slice(0, limit - 1)
        .join("")
        .trim()}…`
    : line
}

/** The start of a YYYY-MM-DD day here, or null for anything else, days that don't exist included. */
function day(value: JsonValue | undefined): Date | null {
  const parts = typeof value === "string" ? /^(\d{4})-(\d{2})-(\d{2})$/.exec(value) : null
  if (!parts || Number(parts[1]) < 2026) {
    return null
  }
  const date = new Date(Number(parts[1]), Number(parts[2]) - 1, Number(parts[3]))
  return date.getMonth() === Number(parts[2]) - 1 && date.getDate() === Number(parts[3]) ? date : null
}

const months = ["JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"]
const stampOf = (date: Date): string =>
  `${String(date.getDate()).padStart(2, "0")} ${months[date.getMonth()]}`

function itemFrom(value: JsonValue | undefined, stamp: string): NewsItem | null {
  const title = text(member(value, "title"), 80)
  if (title === "") {
    return null
  }
  const link = member(value, "link")
  const open = member(value, "open")
  return {
    stamp,
    title,
    summary: text(member(value, "summary"), 160),
    link:
      typeof link === "string" &&
      link.startsWith("https://github.com/") &&
      link.length <= 256 &&
      !/\s/.test(link)
        ? link
        : null,
    open: places.find((place) => place === open) ?? null,
  }
}

/** Reads the news file. An item dated in the future stays hidden until that day. */
export function parseNews(source: string, now = new Date()): Array<NewsItem> {
  if (new TextEncoder().encode(source).length > largest) {
    throw Error("The news file is too large.")
  }
  const file = parseJson(source)
  if (!isObject(file)) {
    throw Error("The news file is damaged.")
  }
  const list = member(file, "items")
  const dated = (Array.isArray(list) ? list.slice(0, 50) : []).flatMap((value: JsonValue) => {
    const date = day(member(value, "date"))
    const item = date && date <= now ? itemFrom(value, stampOf(date)) : null
    return date && item ? [{ date, item }] : []
  })
  const items = dated
    .toSorted((left, right) => right.date.getTime() - left.date.getTime())
    .slice(0, shownItems)
    .map(({ item }) => item)
  const next = itemFrom(member(file, "next"), "NEXT")
  return next ? [...items, next] : items
}

export class NewsFeed {
  readonly #listeners = new Set<() => void>()
  readonly #fetch: typeof fetch
  state: News = { items: [builtIn], checked: null, state: "asking" }

  constructor(env: { readonly fetch: typeof fetch } = pageEnv) {
    this.#fetch = env.fetch
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  async load(now = new Date()): Promise<void> {
    try {
      const response = await this.#fetch(newsAddress, {
        cache: "no-cache",
        credentials: "omit",
        referrerPolicy: "no-referrer",
        redirect: "error",
        signal: AbortSignal.timeout(15_000),
      })
      if (!response.ok) {
        throw Error(`The news file answered ${response.status}.`)
      }
      const items = parseNews(await response.text(), now)
      this.#set({ items: items.length > 0 ? items : [builtIn], checked: now, state: "ready" })
    } catch {
      this.#set({ ...this.state, state: "failed" })
    }
  }

  #set(state: News): void {
    this.state = state
    for (const listener of this.#listeners) {
      listener()
    }
  }
}
