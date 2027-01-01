// Names that hold a password, key or login. Their values never reach a screen, an export or a share.

const credentialWords = ["password", "passwd", "cdkey", "cd_key", "token", "secret"]
const credentialNames: ReadonlySet<string> = new Set(["match_login", "codkey", "auth", "apikey", "api_key"])
const credentialParameters: ReadonlySet<string> = new Set(["key", "signature", "sig", "access_key"])

/** Expects a lower case name. */
export const isCredentialName = (name: string): boolean =>
  credentialWords.some((word) => name.includes(word)) ||
  name.startsWith("cl_hwid") ||
  credentialNames.has(name)

export function hasCredentialQuery(url: URL): boolean {
  return url.search
    .slice(1)
    .split("&")
    .filter(Boolean)
    .some((item) => {
      const raw = item.split("=", 1)[0]
      let name = raw
      try {
        name = decodeURIComponent(raw)
      } catch {
        // A broken escape stays as it was typed.
      }
      name = name.toLowerCase()
      return isCredentialName(name) || credentialParameters.has(name)
    })
}

/** Whether text is a web address that carries a login or a key. */
export function hasCredentialUrl(text: string): boolean {
  if (!URL.canParse(text)) {
    return false
  }
  const url = new URL(text)
  return (
    (url.protocol === "http:" || url.protocol === "https:") &&
    (url.username !== "" || url.password !== "" || hasCredentialQuery(url))
  )
}
