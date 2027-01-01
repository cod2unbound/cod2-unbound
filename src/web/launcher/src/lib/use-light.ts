import { useSyncExternalStore } from "react"

/** Whether the page shows its light theme. */
export function useLight(): boolean {
  return useSyncExternalStore(
    (listener) => {
      const observer = new MutationObserver(listener)
      observer.observe(document.documentElement, { attributes: true, attributeFilter: ["data-theme"] })
      return () => observer.disconnect()
    },
    () => document.documentElement.dataset.theme === "light"
  )
}
