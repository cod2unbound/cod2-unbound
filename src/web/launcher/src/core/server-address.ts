/** The one spelling of a server address: lower case, with its port. Null when it is not an address the game accepts. */
export function canonicalAddress(text: string): string | null {
  const [, host = "", port = "28960"] = /^([A-Za-z0-9.-]{1,253})(?::(\d+))?$/.exec(text.trim()) ?? []
  return host !== "" && Number(port) >= 1 && Number(port) <= 65535 ? `${host.toLowerCase()}:${port}` : null
}
