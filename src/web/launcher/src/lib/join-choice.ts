import { pageEnv } from "./env.ts"
import type { WatchedRecording } from "./env.ts"
import type { LaunchPreferences } from "./server-state.ts"
import { wordsOf } from "./storage-words.ts"

// What a join plays with when the player chose something else for one server: other values, or another loadout. The
// ready check of Configs makes that choice; it is large, so the page knows only this much of it.

export interface JoinChoice {
  readonly address: string
  /** What the Join button says, or null for its usual word. */
  readonly label: string | null
  /** Makes the choice stand for the start that follows. Null leaves the loadout in use. */
  readonly begin: (() => Promise<StartChoice>) | null
}

export interface StartChoice {
  /** The name the game page knows the choice by. */
  readonly id: string
  /** Settings the choice decides. The launcher's extra options for them wait this time. */
  readonly settings: ReadonlyArray<string>
}

interface HomeEnvironment {
  readonly navigator: { readonly locks?: LockManager }
  readonly Cod2Fs: Pick<typeof Cod2Fs, "opfsHomeDir" | "settleConnection" | "settleWatched">
}
interface ChoiceEnvironment extends HomeEnvironment {
  readonly GameLaunch: Pick<typeof GameLaunch, "launch" | "launchOptions">
}

type JoinChoiceState = { readonly choice: JoinChoice | null }

export class JoinChoices {
  readonly #env: ChoiceEnvironment
  readonly #listeners = new Set<() => void>()
  state: JoinChoiceState = { choice: null }
  /** A start is on its way, so what it plays with has to stay. */
  starting = false

  constructor(env: ChoiceEnvironment = pageEnv) {
    this.#env = env
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  set(choice: JoinChoice | null): void {
    this.state = { choice }
    for (const listener of this.#listeners) {
      listener()
    }
  }

  /** Starts the game. A choice for this server is made to stand first. */
  launch(
    address: string | null,
    options: LaunchPreferences,
    folder: string,
    relay: string | null,
    password: string | undefined,
    recording: WatchedRecording | undefined,
    told: { started: () => void; failed: (reason: string) => void }
  ): void {
    const { choice } = this.state
    const begin = choice?.address === address ? choice?.begin : null
    if (!begin) {
      this.#env.GameLaunch.launch(address, options, folder, relay, password, recording)
      return told.started()
    }
    this.starting = true
    // A game whose tab was closed can have left the choice of another join behind.
    settleJoin(this.#env)
      .then(begin)
      .then(({ id, settings }) => {
        this.#env.GameLaunch.launch(
          address,
          this.#without(options, settings),
          folder,
          relay,
          password,
          recording,
          undefined,
          id
        )
        told.started()
      })
      .catch((error: unknown) => {
        this.starting = false
        told.failed(wordsOf(error, "Couldn’t start the game with this choice. Try again."))
      })
  }

  #without(options: LaunchPreferences, settings: ReadonlyArray<string>): LaunchPreferences {
    const decided = new Set(settings.map((name) => name.toLowerCase()))
    const extra = this.#env.GameLaunch.launchOptions(options.extraOptions).filter(
      ([name = ""]) => !decided.has(name.toLowerCase())
    )
    return { ...options, extraOptions: extra.map((option) => option.join(" ")).join("\n") }
  }
}

// Another part of the page can hold the game's lock for a moment. A game holds it for as long as it runs.
const patience = 500

/** Puts the player's own loadout back once the game that played with another is over, and removes a watched copy. */
export async function settleJoin(env: HomeEnvironment = pageEnv): Promise<void> {
  const { locks } = env.navigator
  try {
    await locks?.request("cod2-player-home", { signal: AbortSignal.timeout(patience) }, async () => {
      const home = await env.Cod2Fs.opfsHomeDir(false)
      await env.Cod2Fs.settleConnection(home)
      await env.Cod2Fs.settleWatched(home)
    })
  } catch (error) {
    // The game runs, or none has run here yet.
    if (
      !(error instanceof DOMException && ["AbortError", "TimeoutError", "NotFoundError"].includes(error.name))
    ) {
      throw error
    }
  }
}
