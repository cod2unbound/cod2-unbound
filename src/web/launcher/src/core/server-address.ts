/* What Connect to Address takes and what Copy Join Link writes, by the rules of the desktop launchers: an address or
 * host name with an optional port, a cod2x:// or cod2:// link, or a join link of this site. The relay has the last
 * word on where a player can go. */

export const defaultPort = 28960;

export interface ServerInput {
  /** Host name or IPv4 address with its port. */
  address: string;
  /** Only a desktop link can carry one. It fills the password field and goes nowhere else. */
  password: string;
  link: boolean;
}

/** `host` or `host:port` in one spelling, or null. */
export function canonicalAddress(text: string) {
  const [, host, port = String(defaultPort)] = /^([a-z0-9.-]{1,253})(?::(\d{1,8}))?$/i.exec(text) || [];
  if (!host || Number(port) < 1 || Number(port) > 65535) return null;
  return host.toLowerCase() + ':' + Number(port);
}

/* The command a cod2x:// link holds: connect and password, each once, and nothing else. */
function command(encoded: string): ServerInput | null {
  let text = '';
  for (let i = 0; i < encoded.length; i++) {
    let char = encoded.charAt(i);
    if (char === '%') {
      const digits = encoded.slice(i + 1, i + 3);
      if (!/^[0-9a-f]{2}$/i.test(digits)) return null;
      char = String.fromCharCode(parseInt(digits, 16));
      i += 2;
    } else if (char === '+') char = ' ';
    if (!/^[ -~]$/.test(char) || char === ';' || char === '\\' || text.length === 1023) return null;
    text += char;
  }
  const words = text.replace(/\/$/, '').replace(/^connect\//, 'connect ').trim();
  let address: string | null = null, password: string | null = null;
  for (let rest = words; rest;) {
    const [whole, name, quoted, plain] = /^\+?(\w+) +(?:"([^"]*)"|([^" ][^ ]*))(?: +|$)/.exec(rest) || [];
    if (!whole || !name) return null;
    const value = quoted ?? plain ?? '';
    if (name === 'connect' && address === null) address = canonicalAddress(value);
    else if (name === 'password' && password === null && value.length < 128 && !value.includes('"')) password = value;
    else return null;
    if (name === 'connect' && address === null) return null;
    rest = rest.slice(whole.length);
  }
  return address === null ? null : {address, password: password ?? '', link: true};
}

export function parseServer(input: string): ServerInput | null {
  const text = input.trim();
  const [scheme] = /^cod2x?:\/\//i.exec(text) || [];
  if (scheme) {
    const linked = command(text.slice(scheme.length));
    if (linked) return linked;
  }
  // A join link of this site names a server the same way, after the page's address.
  const [, joined] = /^https?:\/\/[^#\s]+#(.*)$/i.exec(text) || [];
  if (joined) {
    const address = canonicalAddress(new URLSearchParams(joined).get('join') ?? '');
    return address === null ? null : {address, password: '', link: true};
  }
  const rest = text.slice(scheme?.length ?? 0).replace(/\/+$/, '').replace(/^connect[/ ]+/i, '');
  const address = canonicalAddress(rest);
  return address === null ? null : {address, password: '', link: !!scheme};
}

/** The longest password the game page passes on. */
export const passwordLength = 127;

/** The game refuses these characters in a password. */
export function passwordProblem(password: string) {
  return /[^ -~]|[";\\]/.test(password)
    ? 'Passwords can’t contain quotation marks, semicolons, backslashes or letters outside plain English.' : null;
}

/** The link CoD2x on Windows and the desktop launchers open. It never holds a password. */
export function joinLink(address: string) {
  const canonical = canonicalAddress(address);
  return canonical === null ? null : 'cod2x://%2Bconnect+' + canonical + '/';
}
