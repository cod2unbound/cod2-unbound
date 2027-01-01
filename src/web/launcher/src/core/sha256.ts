// The names of a loadout's helper file and helper variables come from a SHA-256 digest.
// The browser's own digest is asynchronous only, and these names are needed in the middle
// of rules that are not. Files and downloads keep using crypto.subtle.

function firstPrimes(count: number): Array<number> {
  const primes: Array<number> = []
  for (let value = 2; primes.length < count; value++) {
    if (primes.every((prime) => value % prime !== 0)) {
      primes.push(value)
    }
  }
  return primes
}

const fraction = (value: number): number => ((value - Math.floor(value)) * 2 ** 32) | 0
const rounds = Int32Array.from(firstPrimes(64), (prime) => fraction(Math.cbrt(prime)))
const initial = Int32Array.from(firstPrimes(8), (prime) => fraction(Math.sqrt(prime)))
const rotate = (value: number, bits: number): number => (value >>> bits) | (value << (32 - bits))

export function sha256(input: Uint8Array): Uint8Array {
  const padded = new Uint8Array(Math.ceil((input.length + 9) / 64) * 64)
  padded.set(input)
  padded[input.length] = 128
  const view = new DataView(padded.buffer)
  view.setUint32(padded.length - 8, Math.floor(input.length / 2 ** 29))
  view.setUint32(padded.length - 4, (input.length << 3) >>> 0)

  const state = Int32Array.from(initial)
  const words = new Int32Array(64)
  for (let block = 0; block < padded.length; block += 64) {
    for (let index = 0; index < 16; index++) {
      words[index] = view.getInt32(block + index * 4)
    }
    for (let index = 16; index < 64; index++) {
      const early = words[index - 15]
      const late = words[index - 2]
      const mixEarly = rotate(early, 7) ^ rotate(early, 18) ^ (early >>> 3)
      const mixLate = rotate(late, 17) ^ rotate(late, 19) ^ (late >>> 10)
      words[index] = words[index - 16] + mixEarly + words[index - 7] + mixLate
    }
    let [a, b, c, d, e, f, g, h] = state as unknown as [
      number,
      number,
      number,
      number,
      number,
      number,
      number,
      number,
    ]
    for (let index = 0; index < 64; index++) {
      const choice = (e & f) ^ (~e & g)
      const first =
        (h + (rotate(e, 6) ^ rotate(e, 11) ^ rotate(e, 25)) + choice + rounds[index] + words[index]) | 0
      const second = ((rotate(a, 2) ^ rotate(a, 13) ^ rotate(a, 22)) + ((a & b) ^ (a & c) ^ (b & c))) | 0
      h = g
      g = f
      f = e
      e = (d + first) | 0
      d = c
      c = b
      b = a
      a = (first + second) | 0
    }
    for (const [index, value] of [a, b, c, d, e, f, g, h].entries()) {
      state[index] = state[index] + value
    }
  }
  const digest = new DataView(new ArrayBuffer(32))
  state.forEach((value, index) => digest.setInt32(index * 4, value))
  return new Uint8Array(digest.buffer)
}
