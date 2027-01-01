// Config files are bytes, not text: the game reads one byte per character and keeps
// whatever it finds. Text for the screens is the same bytes read as Latin-1.

const utf8 = new TextEncoder()

export function latin1(bytes: Uint8Array): string {
  let text = ""
  for (let start = 0; start < bytes.length; start += 4096) {
    text += String.fromCharCode(...bytes.subarray(start, start + 4096))
  }
  return text
}

/** The bytes of single-byte text, or null when a character does not fit in one byte. */
export function latin1Bytes(text: string): Uint8Array | null {
  const bytes = new Uint8Array(text.length)
  for (let index = 0; index < text.length; index++) {
    const code = text.charCodeAt(index)
    if (code > 255) {
      return null
    }
    bytes[index] = code
  }
  return bytes
}

export const utf8Bytes = (text: string): Uint8Array<ArrayBuffer> => utf8.encode(text)

export function utf8Text(bytes: Uint8Array): string {
  return new TextDecoder("utf-8", { ignoreBOM: true }).decode(bytes)
}

export function sameBytes(left: Uint8Array | null, right: Uint8Array | null): boolean {
  if (left === null || right === null) {
    return left === right
  }
  return left.length === right.length && left.every((value, index) => value === right[index])
}

export function compareBytes(left: Uint8Array, right: Uint8Array): number {
  const shared = Math.min(left.length, right.length)
  for (let index = 0; index < shared; index++) {
    if (left[index] !== right[index]) {
      return left[index] - right[index]
    }
  }
  return left.length - right.length
}

export function concatBytes(
  ...parts: ReadonlyArray<Uint8Array | ReadonlyArray<number>>
): Uint8Array<ArrayBuffer> {
  const result = new Uint8Array(parts.reduce((size, part) => size + part.length, 0))
  let offset = 0
  for (const part of parts) {
    result.set(part, offset)
    offset += part.length
  }
  return result
}

export const base64 = (bytes: Uint8Array): string => btoa(latin1(bytes))

/** Decoded base64, or null when the text is not base64. */
export function base64Bytes(text: string): Uint8Array | null {
  // atob also accepts white space and missing padding, which the desktop launchers refuse.
  if (text.length % 4 !== 0 || !/^[A-Za-z0-9+/]*={0,2}$/.test(text)) {
    return null
  }
  try {
    return latin1Bytes(atob(text))
  } catch {
    return null
  }
}

/** Order by UTF-16 code unit, the same in every browser language. */
export const compareText = (left: string, right: string): number => (left < right ? -1 : left > right ? 1 : 0)

export const hex = (bytes: Uint8Array): string =>
  Array.from(bytes, (value) => value.toString(16).padStart(2, "0")).join("")

function unshared(data: Uint8Array): data is Uint8Array<ArrayBuffer> {
  return data.buffer[Symbol.toStringTag] === "ArrayBuffer"
}

/** Blob and Response accept ordinary buffers only. Keep the original byte range,
 * copying only when the caller really has a shared buffer. */
export function blobBytes(data: Uint8Array): Uint8Array<ArrayBuffer> {
  return unshared(data) ? data : Uint8Array.from(data)
}
