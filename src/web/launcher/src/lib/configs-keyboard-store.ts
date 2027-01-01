import { pageEnv } from "./env.ts"
import { guessKeyboard, readKeyboard } from "./configs-keyboard.ts"
import type { Keyboard } from "./configs-keyboard.ts"

// The drawing of this computer's keyboard, kept in this browser. It belongs to the computer and not to a loadout.

interface KeyboardApi {
  getLayoutMap(): Promise<ReadonlyMap<string, string>>
}
export interface KeyboardEnvironment {
  readonly localStorage: Pick<Storage, "getItem" | "setItem">
  readonly navigator: {
    readonly language: string
    readonly userAgent: string
    readonly keyboard?: KeyboardApi
  }
  readonly GameLaunch: { readonly scope: string }
}

export class KeyboardStore {
  readonly #env: KeyboardEnvironment
  readonly #listeners = new Set<() => void>()
  #kept = false
  state: Keyboard

  constructor(env: KeyboardEnvironment = pageEnv) {
    this.#env = env
    const { language, userAgent } = env.navigator
    const mac = /Mac/.test(userAgent)
    const kept = this.#read()
    this.#kept = kept !== null
    this.state = kept ?? guessKeyboard(null, language, mac)
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  /** Asks the browser for the layout, which only some tell. What the player chose stays. */
  async ask(): Promise<void> {
    const map = await this.#env.navigator.keyboard?.getLayoutMap().catch(() => null)
    if (map && !this.#kept) {
      this.#show(guessKeyboard(map, this.#env.navigator.language, this.state.mac))
    }
  }

  set(keyboard: Keyboard): void {
    this.#kept = true
    this.#show(keyboard)
    try {
      this.#env.localStorage.setItem(this.#name, JSON.stringify(keyboard))
    } catch {
      // The drawing is right until the page is closed, and starts as a guess the next time.
    }
  }

  get #name(): string {
    return `${this.#env.GameLaunch.scope}keyboard`
  }

  #read(): Keyboard | null {
    try {
      return readKeyboard(this.#env.localStorage.getItem(this.#name))
    } catch {
      return null
    }
  }

  #show(keyboard: Keyboard): void {
    this.state = keyboard
    for (const listener of this.#listeners) {
      listener()
    }
  }
}
