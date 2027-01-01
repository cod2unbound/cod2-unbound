import { pageEnv } from "./env.ts"

// Whether the game runs in another tab of this browser. A running game holds one lock until its tab closes; other parts
// of the site hold it for a moment only.

const gameLock = "cod2-player-home"
const patience = 500

/** Does something with the player's files while no game has them. Answers null when a game does. The page's own parts
 *  hold them for a moment only, so this waits that long before it says that a game runs. */
export async function withoutGame<Result>(
  locks: LockManager,
  task: () => Promise<Result>,
  mode: LockMode = "exclusive"
): Promise<Result | null> {
  let ours = false
  try {
    return await locks.request(gameLock, { mode, signal: AbortSignal.timeout(patience) }, () => {
      ours = true
      return task()
    })
  } catch (error) {
    if (ours) {
      throw error
    }
    return null
  }
}

interface TabEnvironment {
  readonly navigator: { readonly locks?: LockManager }
}

export class GameTab {
  readonly #env: TabEnvironment
  readonly #listeners = new Set<() => void>()
  #looking = false
  state = { running: false }

  constructor(env: TabEnvironment = pageEnv) {
    this.#env = env
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  /** Looks now, and once more when a game that runs has ended. */
  async look(): Promise<void> {
    const { locks } = this.#env.navigator
    if (!locks || this.#looking) {
      return
    }
    this.#looking = true
    try {
      if (await this.#free(locks, AbortSignal.timeout(patience))) {
        return this.#set(false)
      }
      this.#set(true)
      if (await this.#free(locks)) {
        this.#set(false)
      }
    } finally {
      this.#looking = false
    }
  }

  /** A shared request is granted the moment nothing holds the lock, and lets go of it at once. */
  async #free(locks: LockManager, signal?: AbortSignal): Promise<boolean> {
    try {
      return await locks.request(gameLock, { mode: "shared", ...(signal && { signal }) }, async () => true)
    } catch {
      return false
    }
  }

  #set(running: boolean): void {
    if (this.state.running === running) {
      return
    }
    this.state = { running }
    for (const listener of this.#listeners) {
      listener()
    }
  }
}
