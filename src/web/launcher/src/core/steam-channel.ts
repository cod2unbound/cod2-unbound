// The encrypted channel to one of Steam's connection servers, made in this page. Whoever carries the bytes between
// the two, our relay included, can't read or change a message: the page picks the key, wraps it with Steam's own
// public key, and only Steam can unwrap it. Every message then carries a checksum made with that key.
import { concatBytes } from "./bytes.ts"

/** What carries the bytes: a WebSocket through the relay, or a plain connection in a test. */
export interface BytePipe {
  send(bytes: Uint8Array<ArrayBuffer>): void
  close(): void
  /** Set by the channel. Nothing arrives before. */
  received: ((bytes: Uint8Array) => void) | null
  closed: (() => void) | null
}

export class ChannelError extends Error {
  override readonly name = "ChannelError"
}

/** Steam's public key for everybody's Steam, the one its own client has built in (1024 bits). */
const steamKey =
  "30819d300d06092a864886f70d010101050003818b0030818702818100dfec1ad62c10662c17353a14b07c59117f9dd3d82b7ae3e015cd191e" +
  "46e87b8774a2184631a9031479828ee945a24912a923687389cf69a1b16146bdc1bebfd6011bd881d4dc90fbfe4f527366cb9570d7c58eba1c" +
  "7a3375a1623446bb60b78068fa13a77a8a374b9ec6f45d5f3a99f99ec43ae963a2bb881928e0e714c04289020111"
export const steamPublicKey: Uint8Array<ArrayBuffer> = Uint8Array.from(steamKey.match(/../g) ?? [], (pair) =>
  parseInt(pair, 16)
)

const magic = 0x31_30_54_56 // "VT01"
const requestType = 1303
const responseType = 1304
const resultType = 1305
const headerSize = 20
const longestMessage = 8 * 1024 * 1024

const view = (bytes: Uint8Array): DataView => new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength)

export function crc32(bytes: Uint8Array): number {
  let sum = 0xff_ff_ff_ff
  for (const byte of bytes) {
    sum ^= byte
    for (let bit = 0; bit < 8; bit++) {
      sum = (sum >>> 1) ^ (0xed_b8_83_20 & -(sum & 1))
    }
  }
  return ~sum >>> 0
}

/** One block on its own. The browser only offers chained blocks, and a chain of one from zero is the same. */
async function encryptBlock(
  key: CryptoKey,
  block: Uint8Array<ArrayBuffer>
): Promise<Uint8Array<ArrayBuffer>> {
  const chained = await crypto.subtle.encrypt({ name: "AES-CBC", iv: new Uint8Array(16) }, key, block)
  return new Uint8Array(chained, 0, 16)
}

/** Opens AES-256 with its start block sent encrypted in front, as Steam seals messages and game files. */
export async function openSealed(
  key: CryptoKey,
  sealed: Uint8Array
): Promise<{ plain: Uint8Array<ArrayBuffer>; iv: Uint8Array<ArrayBuffer> }> {
  if (sealed.length < 32 || sealed.length % 16 !== 0) {
    throw new ChannelError("Sealed bytes have a wrong length")
  }
  const first = sealed.slice(0, 16)
  // A second block that opens to nothing but padding, so the browser accepts the first one alone.
  const padding = await encryptBlock(
    key,
    first.map((byte) => byte ^ 16)
  )
  const iv = new Uint8Array(
    await crypto.subtle.decrypt(
      { name: "AES-CBC", iv: new Uint8Array(16) },
      key,
      concatBytes(first, padding) as Uint8Array<ArrayBuffer>
    )
  )
  const plain = new Uint8Array(await crypto.subtle.decrypt({ name: "AES-CBC", iv }, key, sealed.slice(16)))
  return { plain, iv }
}

export const aesKey = (bytes: Uint8Array<ArrayBuffer>): Promise<CryptoKey> =>
  crypto.subtle.importKey("raw", bytes, "AES-CBC", false, ["encrypt", "decrypt"])

export class SteamChannel {
  /** Whole messages, in order. Set it before anything can arrive, right after `open` returns. */
  received: ((message: Uint8Array) => void) | null = null
  closed: ((reason: Error | null) => void) | null = null

  readonly #pipe: BytePipe
  readonly #key: CryptoKey
  readonly #proof: CryptoKey
  #sending: Promise<void> = Promise.resolve()
  #ended = false

  private constructor(pipe: BytePipe, key: CryptoKey, proof: CryptoKey) {
    this.#pipe = pipe
    this.#key = key
    this.#proof = proof
  }

  /** Agrees on a key with Steam. `publicKey` is another one only in tests, whose stand-in can't have Steam's. */
  static async open(
    pipe: BytePipe,
    publicKey: Uint8Array<ArrayBuffer> = steamPublicKey
  ): Promise<SteamChannel> {
    const frames = new Frames(pipe)
    const secret = crypto.getRandomValues(new Uint8Array(32))
    try {
      const request = await frames.next()
      const asked = view(request)
      // Without the challenge Steam would leave out the checksums. A page that agreed could be fed changed messages.
      if (
        request.length < headerSize + 24 ||
        asked.getUint32(0, true) !== requestType ||
        asked.getUint32(headerSize, true) !== 1 ||
        asked.getUint32(headerSize + 4, true) !== 1
      ) {
        throw new ChannelError("Steam didn’t offer the channel this page needs")
      }
      const challenge = request.slice(headerSize + 8)
      const wrapping = await crypto.subtle.importKey(
        "spki",
        publicKey,
        { name: "RSA-OAEP", hash: "SHA-1" },
        false,
        ["encrypt"]
      )
      const wrapped = new Uint8Array(
        await crypto.subtle.encrypt(
          { name: "RSA-OAEP" },
          wrapping,
          concatBytes(secret, challenge) as Uint8Array<ArrayBuffer>
        )
      )
      const answer = new Uint8Array(headerSize + 8 + wrapped.length + 8)
      const fields = view(answer)
      fields.setUint32(0, responseType, true)
      answer.fill(255, 4, headerSize)
      fields.setUint32(headerSize, 1, true)
      fields.setUint32(headerSize + 4, wrapped.length, true)
      answer.set(wrapped, headerSize + 8)
      fields.setUint32(headerSize + 8 + wrapped.length, crc32(wrapped), true)
      pipe.send(framed(answer))

      const key = await aesKey(secret)
      const proof = await crypto.subtle.importKey(
        "raw",
        secret.slice(0, 16),
        { name: "HMAC", hash: "SHA-1" },
        false,
        ["sign"]
      )
      const result = await frames.next()
      if (
        result.length < headerSize + 4 ||
        view(result).getUint32(0, true) !== resultType ||
        view(result).getUint32(headerSize, true) !== 1
      ) {
        throw new ChannelError("Steam refused the channel")
      }
      const channel = new SteamChannel(pipe, key, proof)
      void channel.#read(frames)
      return channel
    } catch (error) {
      pipe.close()
      throw error
    } finally {
      secret.fill(0)
    }
  }

  send(message: Uint8Array): Promise<void> {
    this.#sending = this.#sending.then(async () => {
      if (this.#ended) {
        throw new ChannelError("The channel to Steam is closed")
      }
      const random = crypto.getRandomValues(new Uint8Array(3))
      const iv = concatBytes(await this.#checksum(random, message), random) as Uint8Array<ArrayBuffer>
      const body = await crypto.subtle.encrypt({ name: "AES-CBC", iv }, this.#key, message.slice())
      this.#pipe.send(framed(concatBytes(await encryptBlock(this.#key, iv), new Uint8Array(body))))
    })
    // A failed one is reported to its sender. The next one finds the channel closed by itself.
    const sent = this.#sending
    this.#sending = sent.catch(() => undefined)
    return sent
  }

  close(): void {
    this.#end(null)
  }

  async #checksum(random: Uint8Array, message: Uint8Array): Promise<Uint8Array> {
    const sum = await crypto.subtle.sign(
      "HMAC",
      this.#proof,
      concatBytes(random, message) as Uint8Array<ArrayBuffer>
    )
    return new Uint8Array(sum, 0, 13)
  }

  async #read(frames: Frames): Promise<void> {
    try {
      for (;;) {
        const { plain, iv } = await openSealed(this.#key, await frames.next())
        const expected = await this.#checksum(iv.subarray(13), plain)
        if (expected.reduce((wrong, byte, index) => wrong | (byte ^ iv[index]), 0) !== 0) {
          throw new ChannelError("A message was changed on its way")
        }
        if (this.#ended) {
          return
        }
        this.received?.(plain)
      }
    } catch (error) {
      this.#end(error instanceof Error ? error : new ChannelError("The channel to Steam broke"))
    }
  }

  #end(reason: Error | null): void {
    if (this.#ended) {
      return
    }
    this.#ended = true
    this.#pipe.close()
    this.closed?.(reason)
  }
}

function framed(payload: Uint8Array): Uint8Array<ArrayBuffer> {
  const frame = new Uint8Array(8 + payload.length)
  view(frame).setUint32(0, payload.length, true)
  view(frame).setUint32(4, magic, true)
  frame.set(payload, 8)
  return frame
}

/** Cuts what arrives into the pieces Steam sent. */
class Frames {
  readonly #whole: Array<Uint8Array> = []
  #rest: Uint8Array = new Uint8Array()
  #waiting: { done: (frame: Uint8Array) => void; failed: (error: Error) => void } | null = null
  #failure: Error | null = null

  constructor(pipe: BytePipe) {
    pipe.received = (bytes) => this.#add(bytes)
    pipe.closed = () => this.#fail(new ChannelError("The connection to Steam ended"))
  }

  next(): Promise<Uint8Array> {
    const frame = this.#whole.shift()
    if (frame) {
      return Promise.resolve(frame)
    }
    if (this.#failure) {
      return Promise.reject(this.#failure)
    }
    return new Promise((done, failed) => {
      this.#waiting = { done, failed }
    })
  }

  #add(bytes: Uint8Array): void {
    if (this.#failure) {
      return
    }
    let rest = this.#rest.length ? concatBytes(this.#rest, bytes) : bytes
    while (rest.length >= 8) {
      const length = view(rest).getUint32(0, true)
      if (view(rest).getUint32(4, true) !== magic || length > longestMessage) {
        this.#fail(new ChannelError("That isn’t Steam’s connection"))
        return
      }
      if (rest.length < 8 + length) {
        break
      }
      const frame = rest.slice(8, 8 + length)
      rest = rest.subarray(8 + length)
      const waiting = this.#waiting
      this.#waiting = null
      if (waiting) {
        waiting.done(frame)
      } else {
        this.#whole.push(frame)
      }
    }
    this.#rest = rest.slice()
  }

  #fail(error: Error): void {
    this.#failure ??= error
    this.#waiting?.failed(this.#failure)
    this.#waiting = null
  }
}
