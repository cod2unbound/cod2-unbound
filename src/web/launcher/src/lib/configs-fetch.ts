import { concatBytes } from "../core/bytes.ts"
import { ConfigImportError } from "../core/import-review.ts"
import type { ConfigTextFetcher } from "../core/import-source.ts"
import { maximumReplyBytes } from "../core/share.ts"
import type { ConfigShareTransport } from "../core/share.ts"
import { pageEnv } from "./env.ts"

// The only requests that Configs makes to other places: a link the player gives, the published list of Player Setups,
// and a setup the player shares. None carries a cookie, a login or the address of this page's own path.

const shareAddress = "https://cod2unbound.com/api/configs/"
const patience = 20_000

export interface FetchEnvironment {
  readonly fetch: typeof fetch
}

// A redirect is refused before its target is asked: the page would only learn where it went afterwards.
const plain = { credentials: "omit", redirect: "error", referrerPolicy: "no-referrer" } as const

async function readBody({ body }: Response, maximumBytes: number): Promise<Uint8Array> {
  const reader = body?.getReader()
  if (!reader) {
    return new Uint8Array()
  }
  const parts: Array<Uint8Array> = []
  let size = 0
  for (let part = await reader.read(); !part.done; part = await reader.read()) {
    size += part.value.length
    if (size > maximumBytes) {
      await reader.cancel().catch(() => undefined)
      throw new ConfigImportError("tooLarge")
    }
    parts.push(part.value)
  }
  return concatBytes(...parts)
}

export const textFetcher =
  (env: FetchEnvironment = pageEnv): ConfigTextFetcher =>
  async ({ url, maximumBytes, allows }) => {
    if (!allows(url)) {
      throw new ConfigImportError("outsideRoot")
    }
    const response = await env.fetch(url, {
      ...plain,
      cache: "no-cache",
      signal: AbortSignal.timeout(patience),
    })
    if (!response.ok) {
      await response.body?.cancel().catch(() => undefined)
      throw new ConfigImportError("httpStatus", response.status)
    }
    return {
      data: await readBody(response, maximumBytes),
      finalUrl: response.url || url,
      contentType: response.headers.get("Content-Type"),
    }
  }

export const sharePost =
  (env: FetchEnvironment = pageEnv): ConfigShareTransport =>
  async (method, payload) => {
    const response = await env.fetch(shareAddress + method, {
      ...plain,
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: payload.slice(),
      signal: AbortSignal.timeout(patience),
    })
    return { status: response.status, body: await readBody(response, maximumReplyBytes) }
  }
