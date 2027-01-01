// Where crash reports and usage data go. The addresses and public keys are put into the page when it is built; a build
// without them has nowhere to send to, so it asks nothing, sends nothing and says so.

export interface CrashService {
  /** The project's address, as an envelope names it. */
  readonly dsn: string
  readonly endpoint: string
}

export interface UsageService {
  readonly key: string
  readonly endpoint: string
}

const parsed = (text: string): URL | null => {
  try {
    return new URL(text)
  } catch {
    return null
  }
}
const loopback = (url: URL): boolean => url.hostname === "127.0.0.1"
/** Over https only, except a stand-in on this computer for tests. */
const allowed = (url: URL): boolean =>
  url.protocol === "https:" || (url.protocol === "http:" && loopback(url))

/** The report service's project address (https://key@host/project). */
export function crashService(text: string | undefined): CrashService | null {
  const url = parsed(text ?? "")
  if (
    url === null ||
    !allowed(url) ||
    !/^[A-Za-z0-9]{1,64}$/.test(url.username) ||
    url.password ||
    url.search ||
    url.hash
  ) {
    return null
  }
  const place = url.pathname.split("/").filter(Boolean)
  const project = place.pop() ?? ""
  if (!/^\d{1,20}$/.test(project)) {
    return null
  }
  const endpoint = new URL(["", ...place, "api", project, "envelope", ""].join("/"), url.origin)
  // In the address and not in a header, so that the browser doesn't have to ask the service first.
  endpoint.search = new URLSearchParams({
    sentry_version: "7",
    sentry_client: "cod2-unbound-browser",
    sentry_key: url.username,
  }).toString()
  return { dsn: url.href, endpoint: endpoint.href }
}

/** `standIn` replaces the real service, on this computer only. */
export function usageService(key: string | undefined, standIn = ""): UsageService | null {
  if (!/^phc_[A-Za-z0-9_-]{1,200}$/.test(key ?? "") || key === undefined) {
    return null
  }
  if (standIn === "") {
    return { key, endpoint: "https://eu.i.posthog.com/batch/" }
  }
  const url = parsed(standIn)
  return url !== null && allowed(url) && loopback(url)
    ? { key, endpoint: new URL("/batch/", url).href }
    : null
}
