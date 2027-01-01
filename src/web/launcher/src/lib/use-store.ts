import { useSyncExternalStore } from "react"

/** Read a controller's state in a component and draw again whenever the controller says it changed. */
export function useStore<State>(store: { subscribe(listener: () => void): () => void; state: State }): State
export function useStore<Value>(
  store: { subscribe(listener: () => void): () => void },
  read: () => Value
): Value
export function useStore<Value>(
  store: { subscribe(listener: () => void): () => void; state?: Value },
  read?: () => Value
) {
  return useSyncExternalStore((listener) => store.subscribe(listener), read ?? (() => store.state))
}
