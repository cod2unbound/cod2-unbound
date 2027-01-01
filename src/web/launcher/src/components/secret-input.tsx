import { useEffect, useLayoutEffect, useRef, useState } from "react"
import { flushSync } from "react-dom"
import { Input } from "@/components/ui/input"

type SecretInputProps = Omit<
  React.ComponentProps<typeof Input>,
  "type" | "form" | "autoComplete" | "value" | "ref"
> & {
  value: string
  /** The person asked to see it. */
  shown?: boolean
}

/**
 * A covered field for a password the launcher keeps itself. It is a real password field, so it is covered for screen readers
 * too, but no browser may open its offer to save what is in it, or fill it in. `autocomplete="off"` stops neither, so:
 * - with "one-time-code" Chromium's browsers never offer by themselves and fill in nothing;
 * - Firefox reads the field when a form is sent and when the page is left. The field therefore belongs to no form, and is empty
 *   by the time the page goes on to the game or the field goes away;
 * - Firefox fills in a password it already has. What it puts there is not taken.
 * A small key can still show in the address bar. It opens only when it is clicked, and no real password field can prevent it.
 */
export function SecretInput({
  value,
  shown = false,
  onChange,
  onKeyDown,
  onFocus,
  ...props
}: SecretInputProps) {
  const field = useRef<HTMLInputElement>(null)
  const [left, setLeft] = useState(false)
  useEffect(() => {
    const leave = () => flushSync(() => setLeft(true))
    // Back from the game, the page can be the one that was left.
    const back = () => setLeft(false)
    window.addEventListener("beforeunload", leave)
    window.addEventListener("pageshow", back)
    return () => {
      window.removeEventListener("beforeunload", leave)
      window.removeEventListener("pageshow", back)
    }
  }, [])
  useLayoutEffect(() => {
    const input = field.current
    return () => {
      if (input) {
        input.value = ""
      }
    }
  }, [])
  return (
    <Input
      spellCheck={false}
      {...props}
      ref={field}
      type={shown ? "text" : "password"}
      autoComplete="one-time-code"
      form=""
      value={left ? "" : value}
      onFocus={(event) => {
        setLeft(false)
        onFocus?.(event)
      }}
      onChange={(event) => {
        if (
          event.nativeEvent instanceof InputEvent &&
          event.nativeEvent.inputType === "insertReplacementText"
        ) {
          return
        }
        onChange?.(event)
      }}
      onKeyDown={(event) => {
        onKeyDown?.(event)
        // Return sends the form around the field, as it would if the field were part of it.
        if (event.key === "Enter" && !event.nativeEvent.isComposing && !event.defaultPrevented) {
          event.currentTarget
            .closest("form")
            ?.querySelector<HTMLButtonElement>("button[type=submit]")
            ?.click()
        }
      }}
    />
  )
}
