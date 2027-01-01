import { cn } from "cn"
import { TriangleAlertIcon } from "lucide-react"
import type * as React from "react"

import type { HostedServer } from "@/core/hosted-server"
import type { Hosting } from "@/lib/hosting"

/* What the sections of Servers > Hosting share. */
export interface SettingsProps {
  hosting: Hosting
  server: HostedServer
  update: (patch: Partial<Omit<HostedServer, "id">>) => void
}

/* A row with its control beside the title and its help under both. */
export function WideRow({
  title,
  detail,
  detailId,
  children,
  dimmed = false,
}: {
  title: string
  detail?: React.ReactNode
  detailId?: string
  children?: React.ReactNode
  dimmed?: boolean
}) {
  return (
    <div className={cn("flex min-h-13 flex-col justify-center gap-1.5 px-5 py-2.25", dimmed && "opacity-45")}>
      <div className="flex items-center justify-between gap-3.5">
        <span className="text-sm whitespace-nowrap text-foreground">{title}</span>
        {children}
      </div>
      {detail && (
        <span id={detailId} className="t-help">
          {detail}
        </span>
      )}
    </div>
  )
}

export function Problem({ children }: { children: React.ReactNode }) {
  return (
    <span role="alert" className="flex items-start gap-1.5 text-negative">
      <TriangleAlertIcon aria-hidden className="mbs-0.25 size-3.5 shrink-0" />
      <span>{children}</span>
    </span>
  )
}
