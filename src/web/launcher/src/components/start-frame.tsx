import type { ReactNode } from "react"
import { Mark } from "@/components/parts"

// The standalone page and the card over Home share the same type, spacing and controls.
export const startFrame = "flex w-130 flex-col gap-4 rounded-window glass p-5.5 max-w-dialog"

export function StartHeading({
  title,
  detail,
  alert,
  status,
  branded = true,
}: {
  title: string
  detail: ReactNode
  alert?: boolean
  status?: boolean
  branded?: boolean
}) {
  return (
    <div className="flex items-center gap-3.5">
      {branded && <Mark size={44} />}
      <div className="flex min-w-0 flex-1 flex-col gap-0.75">
        <span id="start-title" className="t-panel">
          {title}
        </span>
        <span id="start-detail" className="t-sub" role={alert ? "alert" : status ? "status" : undefined}>
          {detail}
        </span>
      </div>
    </div>
  )
}
