import { LoaderCircleIcon } from "lucide-react"
import { useEffect, useState } from "react"
import type * as React from "react"

import { Empty } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { loadPart } from "@/lib/load-part.ts"

/* Configs and the Library are large, so each loads when it is opened for the first time. */

type Page<Props> = (props: Props) => React.ReactNode

export function pageDoor<Props extends object>({
  name,
  safe,
  load,
}: {
  name: string
  safe: string
  load: () => Promise<Page<Props>>
}): Page<Props> {
  let opened: Page<Props> | null = null
  return function PageDoor(props) {
    const [state, setState] = useState<"loading" | "failed" | "open">(opened ? "open" : "loading")
    useEffect(() => {
      if (opened) {
        return
      }
      let here = true
      loadPart(load).then(
        (page) => {
          opened = page
          if (here) {
            setState("open")
          }
        },
        () => {
          if (here) {
            setState("failed")
          }
        }
      )
      return () => {
        here = false
      }
    }, [])

    if (state === "open" && opened) {
      const Page = opened
      return <Page {...props} />
    }
    return (
      <main className="flex min-h-0 flex-1 flex-col items-center justify-center">
        {state === "failed" ? (
          <Empty title={`${name} didn’t load`}>
            <p className="t-sub m-0 max-w-90">Check your connection, then load the page again. {safe}</p>
            <Button size="md" variant="prominent" onClick={() => location.reload()}>
              Load Again
            </Button>
          </Empty>
        ) : (
          <p role="status" className="t-sub flex items-center gap-2">
            <LoaderCircleIcon aria-hidden className="size-4 animate-spin" />
            Opening {name}…
          </p>
        )}
      </main>
    )
  }
}
