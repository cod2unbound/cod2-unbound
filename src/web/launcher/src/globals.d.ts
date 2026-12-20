// The game page reports startup state to the embedded launcher.
interface Window {
  cod2Start?: {
    update(patch: Partial<import("./components/start-card").StartState>): void
  }
}

declare module "*.css"
