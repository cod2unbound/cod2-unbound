import { LoaderCircleIcon } from "lucide-react"
import { useEffect, useState } from "react"
import type * as React from "react"

import type { Launcher } from "@/app-state"
import { Empty } from "@/components/parts"
import { Button } from "@/components/ui/button"

/* Configs and the lists it works with are large, so they load when the page is opened for the first time. */

type Page = (props: { launcher: Launcher }) => React.ReactNode

let opened: Page | null = null

/* The page's own script is asked for again under a new address when its first load failed. Another part would then
   load the first one as well, and the page would run twice. */
const wasRetried = (): boolean =>
  [...document.scripts].some(({ src }) => src !== "" && new URL(src).searchParams.has("retry"))

async function open(): Promise<Page> {
  if (wasRetried()) throw Error("The page's own script was loaded a second time.")
  const { openConfigs } = await import("@/components/configs")
  return openConfigs()
}

export function ConfigsDoor({ launcher }: { launcher: Launcher }) {
  const [state, setState] = useState<"loading" | "failed" | "open">(opened ? "open" : "loading")
  useEffect(() => {
    if (opened) return
    let here = true
    open().then(
      page => {
        opened = page
        if (here) setState("open")
      },
      () => {
        if (here) setState("failed")
      }
    )
    return () => {
      here = false
    }
  }, [])

  if (state === "open" && opened) {
    const Page = opened
    return <Page launcher={launcher} />
  }
  return (
    <main className="flex min-h-0 flex-1 flex-col items-center justify-center">
      {state === "failed" ? (
        <Empty title="Configs didn’t load">
          <p className="t-sub m-0 max-w-90">Check your connection, then load the page again. Your loadouts are safe in this browser.</p>
          <Button size="md" variant="prominent" onClick={() => location.reload()}>Load Again</Button>
        </Empty>
      ) : (
        <p role="status" className="t-sub flex items-center gap-2">
          <LoaderCircleIcon aria-hidden className="size-4 animate-spin" />
          Opening Configs…
        </p>
      )}
    </main>
  )
}
