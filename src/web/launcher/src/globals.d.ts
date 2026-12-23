// The game page reports startup state to the embedded launcher.
interface Window {
  cod2Start?: {
    update(patch: Partial<import("./components/start-card").StartState>): void
  }
  cod2Host?: {
    connect(actions: import("./components/host-panel").HostActions): void
    update(state: import("./components/host-panel").HostState): void
  }
}

declare module "*.css"
