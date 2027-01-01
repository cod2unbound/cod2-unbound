import { pageEnv } from "./env.ts"
import { normalizeKey, validKey } from "./key.ts"
import { savingWords } from "./storage-words.ts"
import type { StorageEnvironment } from "./storage-words.ts"

// The CD key in this browser, as the page may show it: its last four characters. The key itself stays in the encrypted
// store, which the game page reads it from.

export interface PlayerKeyState {
  /** Null until the store has answered, empty without a key. */
  readonly lastFour: string | null
}

interface KeyStore {
  load(): Promise<string>
  save(value: string): Promise<void>
  forget(): Promise<void>
}

interface KeyEnvironment extends StorageEnvironment {
  readonly PlayerKeyStore?: new () => KeyStore
}

export class PlayerKey {
  readonly #env: KeyEnvironment
  readonly #store: KeyStore | null
  readonly #listeners = new Set<() => void>()
  state: PlayerKeyState = { lastFour: null }

  constructor(env: KeyEnvironment = pageEnv) {
    this.#env = env
    this.#store = env.PlayerKeyStore ? new env.PlayerKeyStore() : null
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  async load(): Promise<void> {
    const key = (await this.#store?.load().catch(() => "")) ?? ""
    this.#set(validKey(key) ? key.slice(-4) : "")
  }

  /** Keeps a key in place of the one before it. The old one stays until the new one is stored. */
  async replace(typed: string): Promise<void> {
    const key = normalizeKey(typed)
    if (!validKey(key)) {
      throw Error("That isn’t a valid Call of Duty 2 key. Check each character and try again.")
    }
    if (!this.#store) {
      throw Error("This browser can’t store the key.")
    }
    await this.#store.save(key).catch(async (error: unknown) => {
      const why = await savingWords(error, "This browser couldn’t store the key.", this.#env, true)
      throw Error(this.state.lastFour ? `${why} Your old key is still there.` : why)
    })
    this.#set(key.slice(-4))
  }

  async forget(): Promise<void> {
    await this.#store?.forget()
    this.#set("")
  }

  #set(lastFour: string): void {
    this.state = { lastFour }
    for (const listener of this.#listeners) {
      listener()
    }
  }
}
