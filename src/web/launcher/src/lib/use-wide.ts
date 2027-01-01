import { useSyncExternalStore } from "react"

const wide = matchMedia("(min-width: 80rem)")

/** Whether there is room for a second column beside a list. The same width as the `xl` styles. */
export function useWide(): boolean {
  return useSyncExternalStore(
    (listener) => {
      wide.addEventListener("change", listener)
      return () => wide.removeEventListener("change", listener)
    },
    () => wide.matches
  )
}
