import type { ConfigDialect } from "../core/config-document.ts"
import type { ConfigExpertFilter } from "../core/settings-list.ts"
import type { Comparison } from "./configs-settings.ts"

// What the player last looked at in Configs. It stays while the page is open, also behind Home and Servers.

export interface ConfigsViewState {
  readonly level: "guided" | "expert"
  readonly group: string
  readonly filter: Exclude<ConfigExpertFilter, "group"> | null
  readonly text: boolean
  /** The rules to check against, by edition, because an edition has its own. */
  readonly rules: Readonly<Record<ConfigDialect, string | null>>
  readonly compare: Comparison | null
  /** The setting Jump brought up. */
  readonly found: string | null
  readonly binds: "list" | "visual"
  /** The advanced bind beside the list. Null stands for the first one. */
  readonly chain: string | null
  readonly pointer: "mouse" | "trackpad"
  /** The key or button chosen in the drawing, with its place when it is on the keyboard. */
  readonly chosen: { readonly key: number | null; readonly code: string | null }
}

export class ConfigsView {
  readonly #listeners = new Set<() => void>()
  state: ConfigsViewState = {
    level: "guided",
    group: "aim",
    filter: null,
    text: false,
    rules: { stock: "stock-1.3", cod2x: "public-cod2x" },
    compare: null,
    found: null,
    binds: "list",
    chain: null,
    pointer: "mouse",
    chosen: { key: 119, code: "KeyW" },
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  set(patch: Partial<ConfigsViewState>): void {
    this.state = { ...this.state, ...patch }
    for (const listener of this.#listeners) {
      listener()
    }
  }
}
