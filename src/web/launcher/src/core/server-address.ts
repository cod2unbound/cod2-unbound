// What Connect to Address takes and what Copy Join Link writes, by the rules of the desktop launchers: an address or
// host name with an optional port, a cod2x:// or cod2:// link, or a join link of this site. The relay has the last
// word on where a player can go.

export const defaultPort = 28_960

export interface ServerInput {
  /** Host name or IPv4 address with its port. */
  address: string
  /** Only a desktop link can carry one. It fills the password field and goes nowhere else. */
  password: string
  link: boolean
}

/** The one spelling of a server address: lower case, with its port as a number. Null when the game accepts no such address. */
export function canonicalAddress(text: string): string | null {
  const [, host = "", port = String(defaultPort)] =
    /^([a-z0-9.-]{1,253})(?::(\d+))?$/i.exec(text.trim()) ?? []
  return host !== "" && Number(port) >= 1 && Number(port) <= 65_535
    ? `${host.toLowerCase()}:${Number(port)}`
    : null
}

/** The text of a link: percent signs and plus signs undone. Null when it holds what the game's console must not see. */
function decoded(link: string): string | null {
  let text = ""
  for (let i = 0; i < link.length; i++) {
    let character = link.charAt(i)
    if (character === "%") {
      const digits = link.slice(i + 1, i + 3)
      if (!/^[0-9a-f]{2}$/i.test(digits)) {
        return null
      }
      character = String.fromCharCode(Number.parseInt(digits, 16))
      i += 2
    } else if (character === "+") {
      character = " "
    }
    if (!/^[ -~]$/.test(character) || character === ";" || character === "\\" || text.length === 1023) {
      return null
    }
    text += character
  }
  return text
}

/** The commands a cod2x:// link holds: connect and password, each once, and nothing else. */
function linkCommands(link: string): ServerInput | null {
  const text = decoded(link)
  if (text === null) {
    return null
  }
  let address: string | null = null
  let password: string | null = null
  let rest = text
    .replace(/\/$/, "")
    .replace(/^connect\//, "connect ")
    .trim()
  while (rest !== "") {
    const [whole, name, quoted, plain] = /^\+?(\w+) +(?:"([^"]*)"|([^" ][^ ]*))(?: +|$)/.exec(rest) ?? []
    if (whole === undefined) {
      return null
    }
    const value = quoted ?? plain ?? ""
    if (name === "connect" && address === null && !value.includes(" ")) {
      address = canonicalAddress(value)
      if (address === null) {
        return null
      }
    } else if (
      name === "password" &&
      password === null &&
      value.length <= passwordLength &&
      !value.includes('"')
    ) {
      password = value
    } else {
      return null
    }
    rest = rest.slice(whole.length)
  }
  return address === null ? null : { address, password: password ?? "", link: true }
}

/** Reads what a player types or pastes. */
export function parseServer(input: string): ServerInput | null {
  const text = input.trim()
  const [scheme = ""] = /^cod2x?:\/\//i.exec(text) ?? []
  const linked = scheme === "" ? null : linkCommands(text.slice(scheme.length))
  if (linked !== null) {
    return linked
  }
  // A join link of this site names a server after the page's address.
  const [, joined] = /^https?:\/\/[^#\s]+#(.*)$/i.exec(text) ?? []
  const target =
    joined === undefined
      ? text
          .slice(scheme.length)
          .replace(/\/+$/, "")
          .replace(/^connect[/ ]+/i, "")
      : (new URLSearchParams(joined).get("join") ?? "")
  const address = canonicalAddress(target)
  return address === null ? null : { address, password: "", link: scheme !== "" || joined !== undefined }
}

/** The longest password the game page passes on. */
export const passwordLength = 127

/** Why the game would refuse a password, or null. */
export function passwordProblem(password: string): string | null {
  return /[^ -~]|[";\\]/.test(password)
    ? "Passwords can’t contain quotation marks, semicolons, backslashes or letters outside plain English."
    : null
}

/** The link CoD2x on Windows and the desktop launchers open. It never holds a password. */
export function joinLink(address: string): string | null {
  const canonical = canonicalAddress(address)
  return canonical === null ? null : `cod2x://%2Bconnect+${canonical}/`
}
