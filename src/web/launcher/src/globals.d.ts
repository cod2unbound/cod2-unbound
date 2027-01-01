import type { StartState, PressedKey } from "./lib/start-card.ts"
import type { HostActions, HostState } from "./components/host-panel"
import type { GameRecord } from "./game-record.ts"

declare global {
  // The game page reports startup state to the embedded launcher.
  interface Window {
    cod2Start?: {
      update(patch: Partial<StartState>): void
      /** A key pressed in the game page, outside the card's own frame. True when the card took it. */
      press(event: PressedKey): boolean
    }
    cod2Host?: {
      connect(actions: HostActions): void
      update(state: HostState): void
    }
  }

  /** The game page makes one of these for a game that the launcher started. */
  var CoD2GameRecord: typeof GameRecord
}
