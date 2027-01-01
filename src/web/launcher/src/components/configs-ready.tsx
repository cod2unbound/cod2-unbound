import { CircleCheckIcon, MinusCircleIcon, TriangleAlertIcon } from "lucide-react"
import { useEffect, useState } from "react"
import type * as React from "react"

import { useConfirm } from "@/components/confirm"
import { Banner, Status } from "@/components/parts"
import type { ReadyProps } from "@/components/ready-door"
import { Button } from "@/components/ui/button"
import type { ConfigsData } from "@/lib/configs-data"
import { ProfileFiles } from "@/lib/configs-files"
import { ReadyCheck } from "@/lib/configs-ready"
import { useStore } from "@/lib/use-store"

/* Beside a server: whether the loadout in use fits its rules, and a change for this server only when it doesn't. */

const discarded = "Anything you change in the game during this connection is discarded when you leave."

export function readyPart(data: ConfigsData): (props: ReadyProps) => React.ReactNode {
  let check: ReadyCheck | null = null
  return function Ready(props) {
    const { choices, target } = props
    const [mine] = useState(
      () => (check ??= new ReadyCheck(new ProfileFiles(), data, (choice) => choices.set(choice)))
    )
    const { address, name, dialect, claims } = target
    useEffect(() => {
      const look = () => void mine.look({ address, name, dialect, claims })
      look()
      window.addEventListener("focus", look)
      return () => window.removeEventListener("focus", look)
    }, [mine, address, name, dialect, claims])
    // A choice belongs to the server on screen. It goes with it.
    useEffect(() => () => void mine.look(null), [mine])
    return <ReadyCard {...props} check={mine} />
  }
}

function ReadyCard({ target, onAgain, check }: ReadyProps & { check: ReadyCheck }) {
  const { address, own, using, fixed, finding, fitting, running, problem } = useStore(check)
  const confirm = useConfirm()
  if (address !== target.address) {
    return null
  }
  if (problem !== null) {
    return (
      <Status tone="none" icon={<MinusCircleIcon aria-hidden />} className="px-1.5 whitespace-normal">
        {problem}
      </Status>
    )
  }
  if (!own || !finding) {
    return null
  }
  const played = using ?? own

  const fix = async (fixes: string) => {
    const sure = await confirm({
      title: "Fix for this server only?",
      body: `While you play on ${target.name}, the game uses ${fixes}. Your “${played.name}” loadout doesn’t change. ${discarded}`,
      action: "Fix for This Server Only",
      stacked: true,
    })
    if (sure) {
      await check.fix()
    }
  }
  const done = (title: string, text: string) => (
    <Banner
      role="group"
      aria-label="Ready check"
      className="shrink-0"
      icon={<CircleCheckIcon aria-hidden className="text-positive" />}
    >
      <div className="flex items-start gap-2">
        <div className="flex min-w-0 flex-1 flex-col gap-0.75">
          <span className="font-semibold text-heading">{title}</span>
          <span className="text-xs leading-help text-muted-foreground">{text}</span>
        </div>
        <Button onClick={() => void check.undo()}>Undo</Button>
      </div>
    </Banner>
  )

  if (fixed !== null) {
    return done(
      "Fixed for this server only",
      `${fixed} while you play here. Your ${played.name} loadout is unchanged. ${discarded}`
    )
  }
  return (
    <>
      {using && done(`Using your ${using.name} loadout`, `For this game only. ${own.name} stays as it is.`)}
      {finding.kind === "ready" && !using && (
        <div className="flex flex-col gap-1.5 px-1.5">
          <Status className="whitespace-normal">Your {own.name} loadout is ready for this server</Status>
          {finding.note && <span className="t-help">{finding.note}</span>}
        </div>
      )}
      {finding.kind === "needs" && (
        <div
          role="group"
          aria-label="Ready check"
          className="flex shrink-0 flex-col gap-2 rounded-crate border border-selection-stroke bg-selection px-3.5 py-3"
        >
          <Status
            tone="warn"
            icon={<TriangleAlertIcon aria-hidden />}
            className="text-control whitespace-normal"
          >
            {finding.title}
          </Status>
          {finding.lines.map((line) => (
            <span key={line} className="text-xs leading-help text-foreground">
              {line}
            </span>
          ))}
          <div className="flex flex-wrap gap-1.5 empty:hidden">
            {finding.canFix && (
              <Button disabled={running} onClick={() => void fix(finding.fixes)}>
                Fix for This Server Only
              </Button>
            )}
            {fitting && (
              <Button variant="quiet" disabled={running} onClick={() => void check.use(fitting.id)}>
                Use “{fitting.name}”
              </Button>
            )}
          </div>
        </div>
      )}
      {finding.kind === "unknown" && (
        <div className="flex flex-col gap-1.5 px-1.5">
          <div className="flex items-center justify-between gap-2">
            <Status tone="none" icon={<MinusCircleIcon aria-hidden />}>
              {finding.title}
            </Status>
            {finding.again && (
              <Button variant="quiet" className="-my-1" onClick={onAgain}>
                Check Again
              </Button>
            )}
          </div>
          <span className="t-help short-window:hidden">{finding.text}</span>
        </div>
      )}
    </>
  )
}
