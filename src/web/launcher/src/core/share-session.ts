import { utf8Bytes } from "./bytes.ts"
import type { ConfigDialect } from "./config-document.ts"
import { dayOf, dayWords } from "./day.ts"
import type { ConfigDirectoryEntry } from "./directory-index.ts"
import type { ConfigDirectorySnapshot } from "./directory.ts"
import type { ConfigShareRecord, ConfigShareRecordFile, ConfigShareRecords } from "./share-records.ts"
import {
  encodeShareRequest,
  isShareUrl,
  shareName,
  shareReply,
  shareRequest,
  withdrawReply,
} from "./share.ts"
import type {
  ConfigSharePrepared,
  ConfigShareReply,
  ConfigShareTransport,
  ConfigWithdrawReply,
} from "./share.ts"

// The conversation around sharing: what the form says after each answer, where a shared
// loadout stands, and taking it back.

export type ConfigShareOutcome = ConfigShareReply["kind"]
export interface ConfigShareNotice {
  readonly level: "info" | "success" | "warning" | "error"
  readonly title: string
  readonly message: string
}

const notice = (level: ConfigShareNotice["level"], message: string, title = ""): ConfigShareNotice => ({
  level,
  title,
  message,
})

/** What the form says. `outcome` is the last answer, or null before the first. */
export function shareNotice(
  loadout: string,
  outcome: ConfigShareOutcome | "nothingToShare" | "unreadable" | null
): ConfigShareNotice | null {
  switch (outcome) {
    case "unreachable":
      return notice("error", "Couldn’t reach cod2unbound.com, so nothing was sent. Check your connection.")
    case "network":
      return notice(
        "warning",
        "Three setups were shared from this network today, which is the most in a day. Try again tomorrow."
      )
    case "day":
      return notice(
        "warning",
        "Player Setups has taken as many new setups as can be looked at today. Try again tomorrow."
      )
    case "already":
      return notice("info", "This exact setup is already in Player Setups, or waiting to be looked at.")
    case "tooLarge":
      return notice("info", `${loadout} is larger than Player Setups takes: 64 KB or 3,000 lines.`)
    case "nothingToShare":
      return notice(
        "info",
        `${loadout} still has the game’s own settings. Change something first, then share it.`
      )
    case "unreadable":
      return notice(
        "info",
        `${loadout} couldn’t be read for sharing. Close this, open the loadout in Configs, then try again.`
      )
    default:
      return null
  }
}

/** What to say after taking a setup back. `forgotten` says whether the saved record is gone too. */
export function withdrawalNotice(
  loadout: string,
  reply: ConfigWithdrawReply["kind"],
  forgotten: boolean
): ConfigShareNotice {
  const failed = (message: string): ConfigShareNotice =>
    notice("error", message, `Couldn’t stop sharing ${loadout}`)
  if (reply === "forbidden") {
    return failed(
      "cod2unbound.com doesn’t recognise this request any more, so nothing was taken back. To have the setup removed, use Ask to remove or correct this setup on its page in Player Setups."
    )
  }
  if (reply === "unreachable") {
    return failed(
      "Couldn’t reach cod2unbound.com, so the setup is still shared. Check your connection, then choose Stop sharing again."
    )
  }
  if (!forgotten) {
    return failed(
      "The request was taken back, but this browser couldn’t update its record. Check that it still has storage for this site."
    )
  }
  return notice(
    "success",
    "",
    reply === "withdrawn"
      ? `${loadout} is no longer shared.`
      : `${loadout} comes off Player Setups with the next catalogue update.`
  )
}

export type ConfigShareStatus =
  | { readonly phase: "notShared" | "stopping" }
  | { readonly phase: "waiting"; readonly detail: string; readonly requestUrl: string }
  | { readonly phase: "listed"; readonly detail: string; readonly entry: ConfigDirectoryEntry }

export function shareStatus(
  record: ConfigShareRecord | null,
  snapshot: ConfigDirectorySnapshot | null
): ConfigShareStatus {
  if (!record) {
    return { phase: "notShared" }
  }
  const entry = snapshot?.index.entries.find(
    (item) => item.sha256 === record.sha256 && item.sourceUrl === record.url
  )
  return entry
    ? { phase: "listed", detail: `Listed as “${entry.player}”.`, entry }
    : {
        phase: "waiting",
        detail: `Sent ${dayWords(record.sent, "short")} as “${record.name}”.`,
        requestUrl: record.url,
      }
}

/** The line under a setup that its own player sent from the launcher, or null. */
export const shareCredit = ({ provenance, sourceUrl }: ConfigDirectoryEntry): string | null =>
  provenance.attribution === "self-published" &&
  provenance.publishedBy === "CoD2 Unbound" &&
  isShareUrl(sourceUrl)
    ? `Shared by its player from CoD2 Unbound on ${dayWords(provenance.retrievedAt, "long")}`
    : null

export interface ConfigSharePublication {
  readonly outcome: ConfigShareOutcome
  /** False when the setup was sent but its record could not be saved. It can be taken back until the page closes. */
  readonly saved: boolean
  readonly url: string | null
}

/** Sharing for as long as the page is open. It also remembers what could not be saved. */
export class ConfigShareSession {
  readonly #records: ConfigShareRecords
  readonly #post: ConfigShareTransport
  readonly #now: () => Date
  readonly #unsaved = new Set<string>()
  #file: ConfigShareRecordFile
  #busy: { readonly kind: "sharing" | "stopping"; readonly id: string } | null = null

  private constructor(
    records: ConfigShareRecords,
    file: ConfigShareRecordFile,
    post: ConfigShareTransport,
    now: () => Date
  ) {
    this.#records = records
    this.#file = file
    this.#post = post
    this.#now = now
  }

  /** Throws when the saved records cannot be read. Sharing is not offered then: a token could be lost. */
  static async open(
    records: ConfigShareRecords,
    post: ConfigShareTransport,
    now: () => Date = () => new Date()
  ): Promise<ConfigShareSession> {
    return new ConfigShareSession(records, await records.load(), post, now)
  }

  get lastName(): string | null {
    return this.#file.name
  }

  status(id: string, snapshot: ConfigDirectorySnapshot | null): ConfigShareStatus {
    return this.#busy?.kind === "stopping" && this.#busy.id === id.toLowerCase()
      ? { phase: "stopping" }
      : shareStatus(this.#record(id), snapshot)
  }

  canShare(id: string): boolean {
    return !this.#busy && !this.#record(id)
  }

  canStop(id: string): boolean {
    return !this.#busy && this.#record(id) !== null
  }

  /** Null when there is nothing to do: it is already shared, on its way, or not fit to send. */
  async share(
    id: string,
    prepared: ConfigSharePrepared,
    name: string,
    dialect: ConfigDialect,
    app: string
  ): Promise<ConfigSharePublication | null> {
    const credit = shareName(name)
    if (!this.canShare(id) || credit === null || prepared.problem) {
      return null
    }
    const loadout = id.toLowerCase()
    this.#busy = { kind: "sharing", id: loadout }
    try {
      const reply = await this.#send(
        "share",
        encodeShareRequest(shareRequest(prepared, credit, dialect, app)),
        shareReply
      )
      if (reply.kind !== "sent") {
        return { outcome: reply.kind, saved: false, url: null }
      }
      const record = { ...reply.receipt, sent: dayOf(this.#now()), sha256: prepared.digest, name: credit }
      this.#file = { name: credit, loadouts: new Map([...this.#file.loadouts, [loadout, record]]) }
      const saved = await this.#records.remember(loadout, record).then(
        () => true,
        () => false
      )
      if (!saved) {
        this.#unsaved.add(loadout)
      }
      return { outcome: "sent", saved, url: record.url }
    } finally {
      this.#busy = null
    }
  }

  async stop(id: string, displayName: string): Promise<ConfigShareNotice | null> {
    const loadout = id.toLowerCase()
    const record = this.#record(id)
    if (!record || !this.canStop(id)) {
      return null
    }
    this.#busy = { kind: "stopping", id: loadout }
    try {
      const { kind } = await this.#send(
        "withdraw",
        utf8Bytes(JSON.stringify({ v: 1, request: record.request, token: record.token })),
        withdrawReply
      )
      const forgotten =
        (kind === "withdrawn" || kind === "removal") &&
        ((await this.#records.forget(loadout, record).catch(() => false)) || this.#unsaved.delete(loadout))
      if (forgotten) {
        this.#file = {
          ...this.#file,
          loadouts: new Map([...this.#file.loadouts].filter(([item]) => item !== loadout)),
        }
      }
      return withdrawalNotice(displayName, kind, forgotten)
    } finally {
      this.#busy = null
    }
  }

  #record(id: string): ConfigShareRecord | null {
    return this.#file.loadouts.get(id.toLowerCase()) ?? null
  }

  async #send<Reply>(
    method: "share" | "withdraw",
    payload: Uint8Array,
    read: (status: number, body: Uint8Array) => Reply
  ): Promise<Reply> {
    const answer = await this.#post(method, payload).catch(() => ({ status: 0, body: new Uint8Array() }))
    return read(answer.status, answer.body)
  }
}
