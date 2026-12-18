import { cn } from "cn"
import { DownloadIcon, MonitorIcon, ShareIcon } from "lucide-react"
import { useState } from "react"

import { Group, HeroScene, Mark, Row } from "@/components/parts"
import { Button, buttonVariants } from "@/components/ui/button"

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
      <div aria-hidden className="absolute inset-x-0 top-0 h-[420px] bg-background">
        <HeroScene tone={light ? "day" : "dusk"} className="absolute inset-0" />
        <div className="absolute inset-0" style={{ background: "linear-gradient(180deg, color-mix(in srgb, var(--ground) 30%, transparent) 0, var(--ground) 100%)" }} />
      </div>
      <div className="relative flex min-h-screen flex-col items-center gap-3.5 px-6 pt-24 pb-8 text-center">
        <Mark size={96} />
        <span className="eyebrow pt-3.5">CoD2 Unbound</span>
        <h1 className="m-0 text-[28px] leading-[1.15] font-bold tracking-[-0.01em] text-on-art">This one needs a keyboard and a mouse</h1>
        <p className="m-0 text-[15px] leading-[1.45] text-on-art/82">
          Call of Duty 2 plays in a browser on a computer, the way it plays on a PC. A phone or a tablet can’t run it.
        </p>
        <div className="glass mt-2.5 w-full rounded-[22px] p-1.5 text-left">
          <Group inGlass>
            <Row tight icon={<MonitorIcon aria-hidden />} strong title="Open it on a computer" detail="Send yourself this page’s address and open it there." />
            <Row tight icon={<DownloadIcon aria-hidden />} strong title="Or get the app" detail="CoD2 Unbound for Mac and Windows." />
          </Group>
        </div>
        <div className="flex-1" />
        <span role="status" className="t-help min-h-4">{shared}</span>
        <Button variant="prominent" size="md" className="h-12 w-full text-base" onClick={share}>
          <ShareIcon aria-hidden className="size-[17px]" />
          Share This Page
        </Button>
        <a className={cn(buttonVariants({ size: "md" }), "h-12 w-full text-base")} href="https://cod2unbound.com/download">See the App</a>
      </div>
    </div>
  )
}
