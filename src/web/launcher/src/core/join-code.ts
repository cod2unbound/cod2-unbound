// A server's IPv4 address and port in a form short enough to say aloud, with a check at the end. It holds nothing else
// and is made and read without asking anybody. 8 characters on the usual port (address and check), 12 on any other
// (address, port and check), five bits each, written in fours: SC07-266Z. The letters I, L, O and U are never in one;
// I and L are read as 1 and O as 0. The check catches every single wrong character and every two neighbours that
// changed places. JoinCode in launcher/Core.swift and dotnet/CoD2Unbound.Core/JoinCode.cs read the same.
import { defaultPort } from "./server-address.ts"

const digits = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"
const usualPort = BigInt(defaultPort)

/** The code for `a.b.c.d:port`, or null for a name or an address that can't be a server's. */
export function joinCode(address: string): string | null {
  const [, host = "", port = ""] = /^([\d.]+):(\d{1,5})$/.exec(address) ?? []
  const number = hostNumber(host)
  const door = BigInt(port)
  if (number === null || !canServe(number) || door === 0n || door > 65_535n) {
    return null
  }
  const usual = door === usualPort
  const held = usual ? number : (number << 16n) | door
  const count = usual ? 8 : 12
  let value = (held << BigInt(count)) | check(held, usual)
  let code = ""
  for (let place = 1; place <= count; place++) {
    code = digits.charAt(Number(value & 31n)) + code
    value >>= 5n
    if (place % 4 === 0 && place < count) {
      code = `-${code}`
    }
  }
  return code
}

/** Reads a typed or pasted text. Capitals, spaces and dashes don't matter. Null when it isn't in the shape of a code;
 *  an empty address when it is, but no server can have it. */
export function readJoinCode(text: string): { address: string } | null {
  const letters = text
    .replaceAll(/[\t\n\r \u00a0\u2010-\u2015\u2212-]/g, "")
    .replaceAll(/[IiLl]/g, "1")
    .replaceAll(/[Oo]/g, "0")
  if (!/^(?:[0-9A-Za-z]{8}|[0-9A-Za-z]{12})$/.test(letters) || /[Uu]/.test(letters)) {
    return null
  }
  let value = 0n
  for (const letter of letters.toUpperCase()) {
    value = (value << 5n) | BigInt(digits.indexOf(letter))
  }
  const usual = letters.length === 8
  const held = value >> BigInt(letters.length)
  const host = usual ? held : held >> 16n
  const port = usual ? usualPort : held & 0xff_ffn
  // The usual port has the short code only, so that a server has one code.
  const right =
    (value & (usual ? 0xffn : 0xf_ffn)) === check(held, usual) &&
    port !== 0n &&
    (usual || port !== usualPort) &&
    canServe(host)
  return {
    address: right ? `${[24n, 16n, 8n, 0n].map((shift) => (host >> shift) & 255n).join(".")}:${port}` : "",
  }
}

/** Whether an address, with or without a port, is one that only people on the same network reach. */
export function isPrivateAddress(address: string): boolean {
  const host = hostNumber(address.replace(/:.*$/, ""))
  return (
    host !== null &&
    (host >> 24n === 10n ||
      host >> 20n === 0xa_c1n ||
      host >> 16n === 0xc0_a8n ||
      host >> 16n === 0xa9_fen ||
      host >> 22n === 0x1_91n)
  )
}

/** "This network", this computer, multicast and what lies above it are nobody's server. */
function canServe(host: bigint): boolean {
  const first = host >> 24n
  return first !== 0n && first !== 127n && first < 224n
}

function hostNumber(text: string): bigint | null {
  const parts = text.split(".")
  if (parts.length !== 4 || parts.some((part) => !/^\d{1,5}$/.test(part) || Number(part) > 255)) {
    return null
  }
  return parts.reduce((host, part) => (host << 8n) | BigInt(part), 0n)
}

/** The remainder of a division without carries (a CRC), the highest bit first. */
function check(value: bigint, usual: boolean): bigint {
  const [bits, divisor, width] = usual ? [32n, 0x07n, 8n] : [48n, 0x8_0fn, 12n]
  let rest = 0n
  for (let bit = bits - 1n; bit >= 0n; bit--) {
    const carry = ((rest >> (width - 1n)) ^ (value >> bit)) & 1n
    rest = (rest << 1n) & ((1n << width) - 1n)
    if (carry === 1n) {
      rest ^= divisor
    }
  }
  return rest
}
