import { cn } from "cn"
import { DownloadIcon, MonitorIcon, ShareIcon } from "lucide-react"
import { useState } from "react"

import { Group, HeroScene, Mark, Row } from "@/components/parts"
import { Button, buttonVariants } from "@/components/ui/button"

// As wide as a phone at most, so that nothing stretches over a tablet.
const column = "w-full max-w-110"

/* On a phone or a tablet: the game needs a keyboard and a mouse, so the page says so and offers the way on. */
export function PhoneNotice({ light }: { light: boolean }) {
  const [shared, setShared] = useState("")
  const share = async () => {
    try {
      if (navigator.share) await navigator.share({ title: "CoD2 Unbound", url: location.href })
      else {
        await navigator.clipboard.writeText(location.href)
        setShared("Address copied.")
      }
    } catch { /* The player closed the share sheet. */ }
  }
  return (
    <div role="main" className="relative min-h-screen overflow-hidden">
      <div aria-hidden className="absolute inset-x-0 inset-bs-0 h-105 bg-background">
        <HeroScene tone={light ? "day" : "dusk"} className="absolute inset-0" />
        <div className="absolute inset-0 phone-scrim" />
      </div>
      <div className="relative flex min-h-screen flex-col items-center gap-3.5 px-6 pbs-24 pbe-8 text-center">
        <Mark size={96} />
        <span className="eyebrow pbs-3.5">CoD2 Unbound</span>
        <h1 className="m-0 text-notice leading-display font-bold tracking-page text-on-art">This one needs a keyboard and a mouse</h1>
        <p className="m-0 max-w-140 text-intro leading-copy text-on-art/82">
          Call of Duty 2 plays in a browser on a computer, the way it plays on a PC. A phone or a tablet can’t run it.
        </p>
        <div className={cn("glass mbs-2.5 rounded-sidebar p-1.5 text-start", column)}>
          <Group inGlass>
            <Row tight icon={<MonitorIcon aria-hidden />} strong title="Open it on a computer" detail="Send yourself this page’s address and open it there." />
            <Row tight icon={<DownloadIcon aria-hidden />} strong title="Or get the app" detail="CoD2 Unbound for Mac and Windows." />
          </Group>
        </div>
        <div className="flex-1" />
        <span role="status" className="t-help min-h-4">{shared}</span>
        <Button variant="prominent" size="md" className={cn("h-12 text-base", column)} onClick={share}>
          <ShareIcon aria-hidden className="size-4.25" />
          Share This Page
        </Button>
        <a className={cn(buttonVariants({ size: "md" }), "h-12 text-base", column)} href="https://cod2unbound.com/download">See the App</a>
      </div>
    </div>
  )
}
