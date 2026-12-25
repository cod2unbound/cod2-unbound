// The game page reports startup state to the embedded launcher.
interface Window {
  cod2Start?: {
    update(patch: Partial<import("./lib/start-card.ts").StartState>): void
    /** A key pressed in the game page, outside the card's own frame. True when the card took it. */
    press(event: import("./lib/start-card.ts").PressedKey): boolean
  }
  cod2Host?: {
    connect(actions: import("./components/host-panel").HostActions): void
    update(state: import("./components/host-panel").HostState): void
  }
}

declare module "*.css"

declare module "*?raw" {
  const text: string
  export default text
}

/** The game page makes one of these for a game that the launcher started. */
declare var CoD2GameRecord: typeof import("./game-record.ts").GameRecord
