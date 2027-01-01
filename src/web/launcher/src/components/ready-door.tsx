import { useEffect, useState } from "react"
import type * as React from "react"

import type { JoinChoices } from "@/lib/join-choice"
import { loadPart } from "@/lib/load-part"
import type { ServerClaims } from "@/lib/server-state"

export interface ReadyProps {
  readonly target: {
    readonly address: string
    readonly name: string
    readonly dialect: "stock" | "cod2x"
    readonly claims: ServerClaims
  }
  readonly choices: JoinChoices
  /** Asks the server once more. */
  readonly onAgain: () => void
}

type Part = (props: ReadyProps) => React.ReactNode
let opened: Part | null = null

/* The ready check works with the rules of Configs, which are large. They load when the first server is shown to a player
   who has a loadout. Without them the page says nothing about the loadout, and joining works as ever. */
export function ReadyDoor(props: ReadyProps) {
  const [ready, setReady] = useState(opened !== null)
  useEffect(() => {
    if (opened) {
      return
    }
    let here = true
    loadPart(() => import("@/components/configs"))
      .then(({ openReady }) => openReady())
      .then(
        (part) => {
          opened = part
          if (here) {
            setReady(true)
          }
        },
        () => undefined
      )
    return () => {
      here = false
    }
  }, [])
  const Ready = ready ? opened : null
  return Ready && <Ready {...props} />
}
