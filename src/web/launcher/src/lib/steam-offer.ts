// Whether this site carries downloads from Steam, and what can end one. Small, so that setup can ask without loading the
// download itself (steam-download.ts).

export type SteamTrouble =
  /** The site carries as many downloads as it can. Nothing has started. */
  | "full"
  /** This person's download runs in another tab or browser already. */
  | "another"
  /** Steam can't be reached through this site. */
  | "unreachable"
  /** The sign-in was refused on the phone. */
  | "cancelled"
  /** Nobody approved it in the time Steam gives. */
  | "expired"
  /** Steam says that the account doesn't have the game. */
  | "notOwned"
  | "room"
  | "storage"
  /** The connection was lost, or a piece didn't come. What is there stays. */
  | "stopped"

export class SteamDownloadError extends Error {
  override readonly name = "SteamDownloadError"
  readonly trouble: SteamTrouble
  /** `cause` is what Steam or the browser said. It holds a number or a short sentence, never anything of the account. */
  constructor(trouble: SteamTrouble, cause?: unknown) {
    super(`The download from Steam ended: ${trouble}`, { cause })
    this.trouble = trouble
  }
}

/** Whether the site offers the download at all, and has a place now. Null when it doesn't offer it. */
export async function steamPlace(env: {
  readonly fetch: typeof fetch
  readonly site: string
}): Promise<"free" | "full" | null> {
  try {
    const reply = await env.fetch(`${env.site}ready`, {
      cache: "no-store",
      credentials: "same-origin",
      redirect: "error",
    })
    if (!reply.ok) {
      return null
    }
    const answer: unknown = await reply.json()
    if (typeof answer !== "object" || answer === null || !("free" in answer)) {
      return null
    }
    return answer.free === true ? "free" : "full"
  } catch {
    return null
  }
}
