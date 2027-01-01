import * as z from "zod"

import type { PlayerReport } from "../core/player-report.ts"
import { searchWords, shortestSeconds } from "../core/player-report.ts"
import type { FetchEnvironment } from "./configs-fetch.ts"
import { pageEnv } from "./env.ts"

// Sends a player's report to the project's own service, which posts it as an issue on GitHub. It is asked when the form
// opens, whether it takes reports, and when the player presses Send. GitHub itself is asked only for “Has this been
// reported?”. No request carries a cookie or the address of this page's own path.

const serviceAddress = "https://cod2unbound.com/api/reports"
const repository = "cod2unbound/cod2-unbound"
const patience = 20_000
const plain = {
  credentials: "omit",
  redirect: "error",
  referrerPolicy: "no-referrer",
  cache: "no-store",
} as const

/** Why a report wasn't posted. `hour`, `network` and `day` are the limits: three an hour and ten a day from one
 *  connection, and what the project takes from everybody in a day. */
export type Refusal = "offline" | "busy" | "hour" | "network" | "day" | "off" | "refused"
export type SendAnswer =
  | { readonly sent: true; readonly address: string }
  | { readonly sent: false; readonly why: Refusal }

const issueNumber = z.int().min(1).max(9_999_999)
export const issueLink = (number: number): string => `https://github.com/${repository}/issues/${number}`

const opened = z.object({ open: z.literal(true), ticket: z.string().max(100) })
const posted = z.object({ number: issueNumber })
const refused = z.object({ error: z.string(), scope: z.string().optional() })

interface Ticket {
  readonly text: string
  readonly since: number
}
interface Clock {
  readonly now: () => number
  readonly wait: (milliseconds: number) => Promise<void>
}
const pageClock: Clock = {
  now: () => performance.now(),
  wait: (milliseconds) =>
    new Promise((resolve) => {
      setTimeout(resolve, milliseconds)
    }),
}

export class ReportSender {
  readonly #env: FetchEnvironment
  readonly #clock: Clock
  #ticket: Ticket | null = null

  constructor(env: FetchEnvironment = pageEnv, clock: Clock = pageClock) {
    this.#env = env
    this.#clock = clock
  }

  async #ask(init: RequestInit): Promise<{ readonly status: number; readonly body: unknown }> {
    const response = await this.#env.fetch(serviceAddress, {
      ...plain,
      ...init,
      signal: AbortSignal.timeout(patience),
    })
    return { status: response.status, body: await response.json().catch(() => null) }
  }

  /** Whether the service takes reports. Without an answer the form stays, and sending says what is wrong. */
  async open(): Promise<Refusal | null> {
    try {
      const { status, body } = await this.#ask({ method: "GET" })
      const answer = opened.safeParse(body)
      if (status === 200 && answer.success) {
        this.#ticket = { text: answer.data.ticket, since: this.#clock.now() }
      } else {
        return refused.safeParse(body).data?.error === "off" ? "off" : "busy"
      }
      return null
    } catch {
      return "offline"
    }
  }

  /** `subject` is what stands in the field people don't see. */
  async send(report: PlayerReport, subject = ""): Promise<SendAnswer> {
    for (let tries = 0; ; tries++) {
      if (!this.#ticket) {
        const why = await this.open()
        if (why) {
          return { sent: false, why }
        }
      }
      const { text = "", since = 0 } = this.#ticket ?? {}
      // The service takes nothing sooner after the form was opened.
      const wait = since + shortestSeconds * 1000 + 250 - this.#clock.now()
      if (wait > 0) {
        await this.#clock.wait(wait)
      }
      const result = await this.#ask({
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ v: 1, ticket: text, subject, ...report }),
      }).catch(() => null)
      if (!result) {
        return { sent: false, why: "offline" }
      }
      const issue = posted.safeParse(result.body)
      if (result.status === 201 && issue.success) {
        return { sent: true, address: issueLink(issue.data.number) }
      }
      const { error = "", scope = "" } = refused.safeParse(result.body).data ?? {}
      if (error === "ticket" && tries === 0) {
        // The form was open for more than a day.
        this.#ticket = null
        continue
      }
      if (result.status === 429) {
        return { sent: false, why: scope === "hour" || scope === "network" ? scope : "day" }
      }
      if (error === "off") {
        return { sent: false, why: "off" }
      }
      return { sent: false, why: result.status >= 500 ? "busy" : "refused" }
    }
  }
}

export interface SimilarIssue {
  readonly title: string
  readonly address: string
}
const found = z.object({ items: z.array(z.object({ number: issueNumber, title: z.string() })) })

/** Up to three open issues with one of the report's words in the title, or null without an answer. */
export async function similarIssues(
  what: string,
  env: FetchEnvironment = pageEnv
): Promise<ReadonlyArray<SimilarIssue> | null> {
  const words = searchWords(what)
  if (words.length === 0) {
    return []
  }
  const address = new URL("https://api.github.com/search/issues")
  address.search = new URLSearchParams({
    q: `repo:${repository} is:issue is:open in:title (${words.join(" OR ")})`,
    per_page: "3",
  }).toString()
  try {
    const response = await env.fetch(address, {
      ...plain,
      headers: { Accept: "application/vnd.github+json" },
      signal: AbortSignal.timeout(patience),
    })
    if (!response.ok) {
      return null
    }
    return found
      .parse(await response.json())
      .items.slice(0, 3)
      .map(({ number, title }) => ({ title, address: issueLink(number) }))
  } catch {
    return null
  }
}
