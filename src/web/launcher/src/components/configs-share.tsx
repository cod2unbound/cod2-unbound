import { cn } from "cn"
import {
  CircleCheckIcon,
  FileTextIcon,
  GlobeIcon,
  InfoIcon,
  LockIcon,
  ShareIcon,
  TriangleAlertIcon,
} from "lucide-react"
import { useState } from "react"

import { Segments } from "@/components/configs-parts"
import { capsuleInput } from "@/components/controls"
import { Banner, Group, Row } from "@/components/parts"
import { Sheet, SheetButton } from "@/components/sheet"
import { Button, buttonVariants } from "@/components/ui/button"
import { Input } from "@/components/ui/input"
import { latin1 } from "@/core/bytes"
import { shareName, shareNameProblem } from "@/core/share"
import type { ConfigSharePrepared } from "@/core/share"
import type { Sharing, ShareSheet as Sheeted } from "@/lib/configs-share"
import { useStore } from "@/lib/use-store"

/* Sharing a loadout: what goes, what stays and where it goes to, the very text on request, and how to take it back. */

const count = (number: number, one: string, many: string): string => `${number} ${number === 1 ? one : many}`

export function ShareSheets({ sharing, version }: { sharing: Sharing; version: string }) {
  const { sheet } = useStore(sharing)
  const [preview, setPreview] = useState(false)
  if (!sheet) {
    return null
  }
  if (sheet.phase === "sent") {
    return <Sent sheet={sheet} onClose={() => sharing.close()} />
  }
  if (preview && sheet.prepared) {
    return <Preview prepared={sheet.prepared} version={version} onClose={() => setPreview(false)} />
  }
  return <Form sharing={sharing} sheet={sheet} onPreview={() => setPreview(true)} />
}

function rowsOf({ settings, binds, leftOut }: ConfigSharePrepared) {
  const shortened = leftOut.filter((line) => line.shortened).length
  return [
    {
      icon: <FileTextIcon aria-hidden />,
      title: "What is sent",
      detail: `${count(settings, "setting", "settings")} and ${count(binds, "key bind", "key binds")} from this loadout, the name above, the game version and this page’s version, and how many lines were left out and why.`,
    },
    {
      icon: <LockIcon aria-hidden />,
      title: "What is left out",
      detail: `Your name in the game, chat lines, passwords, server addresses and file paths: ${count(leftOut.length - shortened, "line", "lines")} here.${
        shortened > 0 ? ` ${count(shortened, "key keeps only its", "keys keep only their")} main action.` : ""
      } A config never holds your CD key.`,
    },
    {
      icon: <GlobeIcon aria-hidden />,
      title: "Where it goes",
      detail:
        "To cod2unbound.com, which posts it as a public request on GitHub. Anyone can copy what is public, and you can take it back at any time.",
    },
  ]
}

function Form({
  sharing,
  sheet: { loadout, prepared, name, notice, phase },
  onPreview,
}: {
  sharing: Sharing
  sheet: Sheeted
  onPreview: () => void
}) {
  const sending = phase === "sending"
  const nothing = !prepared || prepared.problem !== null
  const problem = shareNameProblem(name)
  const quiet = notice?.level === "info"
  // An answer that will be the same again leaves nothing to press.
  const over = notice !== null && notice.level !== "error"
  return (
    <Sheet
      open
      onClose={() => sharing.close()}
      closable={!sending}
      icon={<ShareIcon aria-hidden />}
      title={`Share “${loadout}” with other players`}
      text="It joins Player Setups, the public list in Configs that every CoD2 Unbound player can browse. A person looks at each setup before it is listed."
      footer={
        <>
          <Button variant="quiet" className="me-auto" disabled={sending || !prepared} onClick={onPreview}>
            See What’s Sent…
          </Button>
          <SheetButton disabled={sending} onClick={() => sharing.close()}>
            Cancel
          </SheetButton>
          <SheetButton
            variant="prominent"
            disabled={sending || nothing || over || shareName(name) === null}
            onClick={() => void sharing.send()}
          >
            {sending ? "Sending…" : notice?.level === "error" ? "Try Again" : "Share Setup"}
          </SheetButton>
        </>
      }
    >
      <form
        className="flex flex-col gap-1.5"
        onSubmit={(event) => {
          event.preventDefault()
          if (!nothing && !over && shareName(name) !== null) {
            void sharing.send()
          }
        }}
      >
        <Input
          autoFocus
          autoComplete="off"
          spellCheck={false}
          className={cn(capsuleInput, problem !== null && "border-negative")}
          aria-label="Name to show with the setup"
          aria-invalid={problem !== null || undefined}
          aria-describedby={problem !== null ? "share-name-problem" : undefined}
          placeholder="The name players know you by"
          disabled={sending}
          value={name}
          onChange={(event) => sharing.rename(event.target.value)}
        />
        {problem !== null && (
          <span id="share-name-problem" role="status" className="t-help ps-4 text-negative">
            {problem}
          </span>
        )}
      </form>
      {!nothing && (
        <Group inGlass className={cn("shrink-0", sending && "opacity-55")}>
          {rowsOf(prepared).map(({ icon, title, detail }) => (
            <Row
              key={title}
              tight
              strong
              className="items-start py-2.75"
              icon={icon}
              title={title}
              detail={detail}
            />
          ))}
        </Group>
      )}
      {notice && (
        <Banner
          role={quiet ? "status" : "alert"}
          tone={quiet ? "plain" : "bad"}
          icon={quiet ? <InfoIcon aria-hidden /> : <TriangleAlertIcon aria-hidden />}
        >
          {notice.message}
        </Banner>
      )}
    </Sheet>
  )
}

function Preview({
  prepared,
  version,
  onClose,
}: {
  prepared: ConfigSharePrepared
  version: string
  onClose: () => void
}) {
  const [part, setPart] = useState<"sent" | "left">("sent")
  const [copied, setCopied] = useState<string | null>(null)
  const { leftOut, lines } = prepared
  const text = latin1(prepared.bytes)
  const copy = async () => {
    try {
      await navigator.clipboard.writeText(
        part === "sent" ? text : leftOut.map(({ shown, because }) => `${shown}\t${because}\n`).join("")
      )
      setCopied("Copied")
    } catch {
      setCopied("Couldn’t Copy")
    }
  }
  return (
    <Sheet
      open
      onClose={onClose}
      className="w-140"
      icon={<FileTextIcon aria-hidden />}
      title="What is sent"
      text={`This text, the name you type, the game version, this page’s version, ${version}, and the count of left-out lines with their reasons. Nothing else leaves this browser.`}
      footer={
        <>
          <SheetButton className="me-auto" onClick={() => void copy()}>
            {copied ?? "Copy"}
          </SheetButton>
          <SheetButton variant="prominent" autoFocus onClick={onClose}>
            Done
          </SheetButton>
        </>
      }
    >
      <div className="self-start">
        <Segments
          label="Lines to show"
          value={part}
          options={[
            { value: "sent", label: `Sent · ${lines}` },
            { value: "left", label: `Left Out · ${leftOut.length}` },
          ]}
          onPick={(value) => {
            setPart(value)
            setCopied(null)
          }}
        />
      </div>
      <div
        tabIndex={0}
        role="region"
        aria-label={part === "sent" ? "The text that is sent" : "The lines that are left out"}
        className="h-62 overflow-auto rounded-well border border-input bg-sunken px-3.5 py-3 font-mono text-xs leading-relaxed text-muted-foreground outline-none select-text focus-visible:outline-3 focus-visible:outline-ring/75 focus-visible:outline-solid"
      >
        {part === "sent" ? (
          <pre className="m-0 font-mono">{text.trimEnd()}</pre>
        ) : leftOut.length === 0 ? (
          <span className="font-sans">Nothing was left out of this loadout.</span>
        ) : (
          <ul className="m-0 flex list-none flex-col gap-2 p-0">
            {leftOut.map(({ shown, because }, index) => (
              <li key={index} className="flex items-baseline gap-3">
                <bdi className="min-w-0 flex-1 truncate" title={shown}>
                  {shown}
                </bdi>
                <span className="t-help w-47.5 shrink-0 text-end font-sans">{because}</span>
              </li>
            ))}
          </ul>
        )}
      </div>
    </Sheet>
  )
}

function Sent({ sheet: { name, url, recorded }, onClose }: { sheet: Sheeted; onClose: () => void }) {
  return (
    <Sheet
      open
      onClose={onClose}
      className="w-120"
      icon={<CircleCheckIcon aria-hidden />}
      iconClass="text-positive"
      title="Your setup was sent"
      text={`It shows up in Player Setups under the name ${name.trim()} once a person has looked at it, usually within a few days. There is nothing more for you to do.`}
      footer={
        <>
          {url !== null && (
            <a
              href={url}
              target="_blank"
              rel="noopener noreferrer"
              className={buttonVariants({ variant: "quiet", className: "me-auto" })}
            >
              View Request
            </a>
          )}
          <SheetButton variant="prominent" autoFocus onClick={onClose}>
            Done
          </SheetButton>
        </>
      }
    >
      {url !== null && (
        <p
          aria-label="Request address"
          className="m-0 rounded-well border border-input bg-sunken px-3.5 py-3 font-mono text-xs leading-relaxed text-address select-text wrap-anywhere"
        >
          {url.replace("https://", "")}
        </p>
      )}
      {recorded ? (
        <p className="t-help m-0 ps-1.5">
          To take it back, choose Stop Sharing from this loadout’s menu. No reason is asked for.
        </p>
      ) : (
        <Banner role="alert" tone="bad" icon={<TriangleAlertIcon aria-hidden />}>
          This browser couldn’t save its record of it. To take the setup back, choose Stop Sharing from this
          loadout’s menu before you leave this page.
        </Banner>
      )}
    </Sheet>
  )
}
