// What the page says to Steam once the channel is sealed: ask for a code to scan, wait for the phone, sign in, ask for
// what the game's files need, and sign out. Nothing here is kept: the sign-in lives in one object of this page and is
// ended at Steam before the big download starts.
import { WireMessage, WireWriter } from "./steam-wire.ts"
import { concatBytes, utf8Text } from "./bytes.ts"

const protocol = 65_581
const proto = 0x80_00_00_00
const patience = 20_000
const longestMulti = 64 * 1024 * 1024

const Type = {
  multi: 1,
  response: 147,
  call: 151,
  heartbeat: 703,
  loggedOff: 757,
  logonAnswer: 751,
  logOff: 706,
  logon: 5514,
  depotKey: 5438,
  depotKeyAnswer: 5439,
  productInfo: 8903,
  productInfoAnswer: 8904,
  callBeforeSignIn: 9804,
  hello: 9805,
} as const

export const SteamResult = { ok: 1, accessDenied: 15, expired: 27, fileNotFound: 9, rateLimit: 84 } as const

/** Steam said no. `result` is its own number for the reason. */
export class SteamRefusalError extends Error {
  override readonly name = "SteamRefusal"
  readonly result: number
  constructor(result: number) {
    super(`Steam answered ${result}`)
    this.result = result
  }
}

export class SteamConnectionError extends Error {
  override readonly name = "SteamConnectionError"
}

/** The sealed channel, as the session uses it. */
export interface MessageChannel {
  received: ((message: Uint8Array) => void) | null
  closed: ((reason: Error | null) => void) | null
  send(message: Uint8Array): Promise<void>
  close(): void
}

interface Waiting {
  type: number
  done: (body: WireMessage) => void
  failed: (error: Error) => void
  /** Whether more messages of this answer follow. */
  more?: (body: WireMessage) => boolean
}

export interface SignInCode {
  /** What the code to scan says: an address of Steam's own. */
  readonly address: string
}

/** What the phone's approval gave. Never written anywhere, never shown. */
export interface SignIn {
  readonly account: string
  readonly token: string
}

/** "none": there was no sign-in to end. "unconfirmed": Steam didn't answer, and the player can end it in Steam's settings. */
export type SignOut = "none" | "confirmed" | "unconfirmed"

const plain = (bytes: Uint8Array): Uint8Array<ArrayBuffer> => bytes.slice()

async function unpacked(bytes: Uint8Array, size: number): Promise<Uint8Array> {
  if (size > longestMulti) {
    throw new SteamConnectionError("Steam’s answer is too long")
  }
  const reader = new Blob([plain(bytes)]).stream().pipeThrough(new DecompressionStream("gzip")).getReader()
  const parts: Array<Uint8Array> = []
  let length = 0
  for (;;) {
    const { done, value } = await reader.read()
    if (done) {
      return concatBytes(...parts)
    }
    length += value.length
    if (length > size) {
      await reader.cancel()
      throw new SteamConnectionError("Steam’s answer is longer than it says")
    }
    parts.push(value)
  }
}

export class SteamSession {
  readonly #channel: MessageChannel
  readonly #waiting = new Map<bigint, Waiting>()
  readonly #patience: number
  #lastJob = 0n
  #steamId = 0n
  #sessionId = 0
  #logon: { done: () => void; failed: (error: Error) => void } | null = null
  #heartbeat: ReturnType<typeof setInterval> | undefined
  #reading: Promise<void> = Promise.resolve()
  #ended: Error | null = null
  #signIn: SignIn | null = null
  #leaving: Promise<SignOut> | null = null

  constructor(channel: MessageChannel, wait = patience) {
    this.#channel = channel
    this.#patience = wait
    channel.received = (message) => {
      // One after the other: a packed message must not be overtaken by the next.
      this.#reading = this.#reading
        .then(() => this.#take(message))
        .catch((error: unknown) =>
          this.#end(error instanceof Error ? error : new SteamConnectionError("Steam’s answer can’t be read"))
        )
    }
    channel.closed = (reason) =>
      this.#end(reason ?? new SteamConnectionError("The connection to Steam ended"))
  }

  async start(): Promise<void> {
    await this.#send(Type.hello, new WireWriter().number(1, protocol))
  }

  /** Asks Steam for a code, shows each new one, and ends when the phone has approved or the code can't be used any more. */
  async signInByCode(device: string, show: (code: SignInCode) => void, signal: AbortSignal): Promise<void> {
    const details = new WireWriter().text(1, device).number(2, 1)
    const begun = await this.#call(
      "Authentication.BeginAuthSessionViaQR#1",
      new WireWriter().text(1, device).number(2, 1).message(3, details)
    )
    let client = begun.big(1)
    const request = begun.bytes(3)
    const pause = Math.min(30, Math.max(1, interval(begun))) * 1000
    show({ address: codeAddress(begun.text(2)) })
    for (;;) {
      await sleep(pause, signal)
      const state = await this.#call(
        "Authentication.PollAuthSessionStatus#1",
        new WireWriter().number(1, client).bytes(2, request)
      )
      if (state.has(1)) {
        client = state.big(1)
      }
      if (state.has(2)) {
        show({ address: codeAddress(state.text(2)) })
      }
      const token = state.text(3)
      if (token) {
        this.#signIn = { account: state.text(6), token }
        // Approved in the moment of a stop: the caller signs out, and that has to end this one as well.
        signal.throwIfAborted()
        await this.#logOn(this.#signIn)
        return
      }
    }
  }

  get signedIn(): boolean {
    return this.#steamId !== 0n
  }

  /** The key of one part of the game. Steam gives it only to an account that owns the game. */
  async depotKey(app: number, depot: number): Promise<Uint8Array<ArrayBuffer>> {
    const answer = await this.#ask(
      Type.depotKey,
      new WireWriter().number(1, depot).number(2, app),
      Type.depotKeyAnswer
    )
    const result = answer.result(1, 2)
    if (result !== SteamResult.ok) {
      throw new SteamRefusalError(result)
    }
    const key = plain(answer.bytes(3))
    if (key.length !== 32 || answer.number(2) !== depot) {
      throw new SteamConnectionError("Steam’s key has a wrong form")
    }
    return key
  }

  /** Steam's description of the game, which names the newest file list of each part. */
  async productInfo(app: number): Promise<string> {
    const parts: Array<WireMessage> = []
    const last = await this.#ask(
      Type.productInfo,
      new WireWriter().message(2, new WireWriter().number(1, app)).number(3, false),
      Type.productInfoAnswer,
      (body) => {
        parts.push(body)
        return body.number(6) !== 0
      }
    )
    if (!parts.includes(last)) {
      parts.push(last)
    }
    const found = parts.flatMap((part) => part.messages(1)).find((entry) => entry.number(1) === app)
    if (!found?.has(5)) {
      throw new SteamRefusalError(SteamResult.fileNotFound)
    }
    return utf8Text(found.bytes(5)).replace(/\0+$/, "")
  }

  /** The number that opens one file list for a few minutes. It says nothing about the account. */
  async listCode(app: number, depot: number, list: bigint): Promise<bigint> {
    const answer = await this.#call(
      "ContentServerDirectory.GetManifestRequestCode#1",
      new WireWriter().number(1, app).number(2, depot).number(3, list).text(4, "public")
    )
    const code = answer.big(1)
    if (code === 0n) {
      throw new SteamRefusalError(SteamResult.accessDenied)
    }
    return code
  }

  /** Ends the sign-in at Steam for good, then the connection. Asked twice, it does and says the same. */
  signOut(): Promise<SignOut> {
    return (this.#leaving ??= this.#leave())
  }

  async #leave(): Promise<SignOut> {
    const signIn = this.#signIn
    this.#signIn = null
    let ended: SignOut = signIn ? "unconfirmed" : "none"
    if (signIn && !this.#ended) {
      try {
        await this.#call("Authentication.RevokeToken#1", new WireWriter().text(1, signIn.token).number(2, 1))
        ended = "confirmed"
      } catch {
        // Told to the player by the caller. The connection still ends below.
      }
    }
    if (this.#steamId !== 0n && !this.#ended) {
      await this.#send(Type.logOff, new WireWriter()).catch(() => undefined)
    }
    this.close()
    return ended
  }

  close(): void {
    this.#end(new SteamConnectionError("The connection was closed"))
  }

  #header(job: bigint, method?: string): WireWriter {
    const header = new WireWriter().fixed64(1, this.#steamId).number(2, this.#sessionId)
    if (job) {
      header.fixed64(10, job)
    }
    if (method) {
      header.text(12, method)
    }
    return header.number(32, 1)
  }

  async #send(type: number, body: WireWriter, job = 0n, method?: string): Promise<void> {
    if (this.#ended) {
      throw this.#ended
    }
    const header = this.#header(job, method).finish()
    const start = new Uint8Array(8)
    const fields = new DataView(start.buffer)
    fields.setUint32(0, (type | proto) >>> 0, true)
    fields.setUint32(4, header.length, true)
    await this.#channel.send(concatBytes(start, header, body.finish()))
  }

  #ask(
    type: number,
    body: WireWriter,
    answer: number,
    more?: Waiting["more"],
    method?: string
  ): Promise<WireMessage> {
    const job = ++this.#lastJob
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        this.#waiting.delete(job)
        reject(new SteamConnectionError("Steam didn’t answer in time"))
      }, this.#patience)
      const settled =
        <Value>(then: (value: Value) => void) =>
        (value: Value): void => {
          clearTimeout(timer)
          this.#waiting.delete(job)
          then(value)
        }
      const failed = settled(reject)
      this.#waiting.set(job, { type: answer, done: settled(resolve), failed, ...(more && { more }) })
      this.#send(type, body, job, method).catch(failed)
    })
  }

  #call(method: string, body: WireWriter): Promise<WireMessage> {
    return this.#ask(
      this.#steamId === 0n ? Type.callBeforeSignIn : Type.call,
      body,
      Type.response,
      undefined,
      method
    )
  }

  async #logOn({ account, token }: SignIn): Promise<void> {
    // A number of its own keeps this sign-in from ending one of the player's own computers.
    const own = crypto.getRandomValues(new Uint32Array(1))[0]
    // The start value of an individual account in everybody's Steam. Steam's answer names the real one.
    this.#steamId = 0x01_10_00_01_00_00_00_00n
    const body = new WireWriter()
      .number(1, protocol)
      .number(2, own)
      .message(11, new WireWriter().number(1, own))
      .text(6, "english")
      .number(7, 16)
      .number(8, false)
      .text(50, account)
      .number(102, true)
      .text(108, token)
    let timer: ReturnType<typeof setTimeout> | undefined
    try {
      await new Promise<void>((done, failed) => {
        this.#logon = { done, failed }
        timer = setTimeout(
          () => failed(new SteamConnectionError("Steam didn’t answer in time")),
          this.#patience
        )
        this.#send(Type.logon, body).catch(failed)
      })
    } catch (error) {
      this.#steamId = 0n
      throw error
    } finally {
      clearTimeout(timer)
      this.#logon = null
    }
  }

  async #take(message: Uint8Array): Promise<void> {
    if (this.#ended || message.length < 8) {
      return
    }
    const fields = new DataView(message.buffer, message.byteOffset, message.byteLength)
    const first = fields.getUint32(0, true)
    // Messages of the oldest form have nothing this page asks for.
    if ((first & proto) === 0) {
      return
    }
    const type = (first & ~proto) >>> 0
    const length = fields.getUint32(4, true)
    if (length > message.length - 8) {
      throw new SteamConnectionError("Steam’s answer ends too early")
    }
    const header = new WireMessage(message.subarray(8, 8 + length))
    const body = message.subarray(8 + length)
    if (type === Type.multi) {
      const packed = new WireMessage(body)
      const size = packed.number(1)
      const inner = size ? await unpacked(packed.bytes(2), size) : packed.bytes(2)
      const lengths = new DataView(inner.buffer, inner.byteOffset, inner.byteLength)
      for (let at = 0; at + 4 <= inner.length;) {
        const part = lengths.getUint32(at, true)
        if (part > inner.length - at - 4) {
          throw new SteamConnectionError("Steam’s answer ends too early")
        }
        await this.#take(inner.subarray(at + 4, at + 4 + part))
        at += 4 + part
      }
      return
    }
    if (type === Type.logonAnswer) {
      const answer = new WireMessage(body)
      const result = answer.result(1, 2)
      if (result !== SteamResult.ok) {
        this.#logon?.failed(new SteamRefusalError(result))
        return
      }
      this.#steamId = header.big(1)
      this.#sessionId = header.result(2, 0)
      const beat = Math.max(5, answer.number(3) || 9) * 1000
      clearInterval(this.#heartbeat)
      this.#heartbeat = setInterval(
        () => void this.#send(Type.heartbeat, new WireWriter()).catch(() => undefined),
        beat
      )
      this.#logon?.done()
      return
    }
    if (type === Type.loggedOff) {
      this.#end(new SteamRefusalError(new WireMessage(body).result(1, 2)))
      return
    }
    const waiting = this.#waiting.get(header.big(11))
    if (waiting?.type !== type) {
      return
    }
    // Steam puts the result of a call into the header. It is missing when there is nothing to say against it.
    const result = header.result(13, SteamResult.ok)
    if (type === Type.response && result !== SteamResult.ok) {
      waiting.failed(new SteamRefusalError(result))
      return
    }
    const answer = new WireMessage(body)
    if (!waiting.more?.(answer)) {
      waiting.done(answer)
    }
  }

  #end(error: Error): void {
    if (this.#ended) {
      return
    }
    this.#ended = error
    this.#signIn = null
    clearInterval(this.#heartbeat)
    this.#logon?.failed(error)
    for (const waiting of this.#waiting.values()) {
      waiting.failed(error)
    }
    this.#waiting.clear()
    this.#channel.close()
  }
}

/** Seconds between two questions, which Steam sends as a 32-bit fraction. */
function interval(begun: WireMessage): number {
  const bits = new DataView(new ArrayBuffer(4))
  bits.setUint32(0, begun.number(4))
  const seconds = bits.getFloat32(0)
  return Number.isFinite(seconds) && seconds > 0 ? seconds : 5
}

/** Only an address of Steam's own sign-in becomes a code. */
function codeAddress(text: string): string {
  if (!/^https:\/\/s\.team\/q\/[0-9]+\/[0-9]+$/.test(text)) {
    throw new SteamConnectionError("Steam’s code has an unknown form")
  }
  return text
}

function sleep(time: number, signal: AbortSignal): Promise<void> {
  return new Promise((resolve, reject) => {
    if (signal.aborted) {
      reject(signal.reason)
      return
    }
    const stop = (): void => {
      clearTimeout(timer)
      reject(signal.reason)
    }
    const timer = setTimeout(() => {
      signal.removeEventListener("abort", stop)
      resolve()
    }, time)
    signal.addEventListener("abort", stop, { once: true })
  })
}

export { SteamRefusalError as SteamRefusal }
