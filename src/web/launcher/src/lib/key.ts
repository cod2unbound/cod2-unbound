/* The CD key as setup takes it: twenty characters, the last four a checksum of the first sixteen. The check is the
 * game's own (CL_CDKeyValidate in src/PC/client_mp/cl_main_pc_mp.c): a CRC-16 with the reflected polynomial 0xA001
 * over the sixteen characters, printed as four hex digits and compared without regard to case. The key itself is
 * stored by PlayerKeyStore (player_key.js), the store the game page loads it from. */

/** Spaces and dashes are fine; letters are compared in capitals, as printed on the game's sleeve. */
export function normalizeKey(text: string) {
  return String(text)
    .replaceAll(/[\s-]+/g, "")
    .toUpperCase()
}

export function keyChecksum(first16: string) {
  let crc = 0
  for (let i = 0; i < 16; i++) {
    // The engine reads each character as a signed char before the XOR.
    let ch = first16.charCodeAt(i) & 0xff
    if (ch > 127) {
      ch -= 256
    }
    crc = (crc ^ ch) >>> 0
    for (let bit = 0; bit < 8; bit++) {
      crc = crc & 1 ? ((crc >>> 1) ^ 0xa0_01) >>> 0 : crc >>> 1
    }
  }
  return (crc >>> 0).toString(16).padStart(4, "0")
}

export function validKey(text: string) {
  const key = normalizeKey(text)
  return /^[A-Z0-9]{20}$/.test(key) && keyChecksum(key.slice(0, 16)) === key.slice(16).toLowerCase()
}

/** Groups of four with a space, as the field shows a key being typed. */
export function groupKey(text: string) {
  return normalizeKey(text)
    .slice(0, 20)
    .replaceAll(/(.{4})(?=.)/g, "$1 ")
}

/** What the page shows of a stored key: the last four characters only. */
export function maskKey(lastFour: string) {
  return "•••• •••• •••• •••• " + lastFour
}
