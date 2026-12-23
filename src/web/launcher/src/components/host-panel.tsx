import { cn } from "cn"
import { LinkIcon, TriangleAlertIcon } from "lucide-react"
import { useEffect, useRef, useState } from "react"

import { ConfirmDialog } from "@/components/confirm"
import { dialogFooter, dialogPanel, dialogText, dialogTitle, segmentGroup, segmentItem, sheetButton, sheetHead, sheetPanel, sheetProminent, sheetSymbol } from "@/components/controls"
import { Banner, Group, Mark, Row, Section } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { Dialog, DialogClose, DialogContent, DialogDescription, DialogFooter, DialogTitle } from "@/components/ui/dialog"
import { ToggleGroup, ToggleGroupItem } from "@/components/ui/toggle-group"
import { mapPlace, modeName } from "@/lib/names"

type Player = { id: number; name: string; score: number; ping: number; host: boolean; canKick: boolean }

/** What the game page knows about the match in its tab (src/web/game_host.js). */
export type HostState = {
  phase: "none" | "closed" | "opening" | "open"
  edition?: string
  /** False while the browser build can't check who joins this edition. */
  available: boolean
  listing: boolean
  listed: boolean
  address: string
  link: string
  status: { name: string; map: string; mode: string; limit: number; players: Player[] } | null
  rotation: boolean
  rotating: boolean
  problem: "" | "busy" | "limit" | "offline"
  notice: "" | "stopped" | "lost" | "unlisted"
}

export type HostActions = {
  open(listed: boolean): void
  stop(): void
  nextMap(): void
  kick(id: number): void
  size(width: number, height: number): void
  wide(open: boolean): void
}

const problems = {
  busy: "All places for matches in a browser are taken right now. Try again in a few minutes. Your match goes on.",
  limit: "Too many matches are already open from your connection. Stop sharing one of them, then try again. Your match goes on.",
  offline: "CoD2 Unbound didn’t answer. Check your internet connection, then try again. Your match goes on.",
}

/* Over the game while its own menu is open: a bar that says who can join, and one sheet to open the match or to look
   after it. The game page makes the frame as small as the bar, so that the rest of the menu stays in reach. */
export function HostPanel({ state, actions }: { state: HostState; actions: HostActions }) {
  const [sheet, setSheet] = useState(false)
  const [ask, setAsk] = useState(false)
  const bar = useRef<HTMLDivElement>(null)
  const open = state.phase === "open"
  const others = state.status?.players.filter(player => !player.host).length ?? 0
  const wide = sheet || ask

  useEffect(() => actions.wide(wide), [actions, wide])
  useEffect(() => {
    const element = bar.current
    if (!element) return
    const observer = new ResizeObserver(() => actions.size(element.offsetWidth, element.offsetHeight))
    observer.observe(element)
    return () => observer.disconnect()
  }, [actions])

  const stop = () => {
    if (others) return setAsk(true)
    setSheet(false)
    actions.stop()
  }
  const line = open
    ? ["Others can join", state.status && `${state.status.players.length} of ${state.status.limit} players`].filter(Boolean).join(" · ")
    : state.notice === "stopped" ? "Sharing stopped. Nobody else can join now."
      : state.notice === "lost" ? "Connection lost, so the others left. Your match goes on."
        : state.available ? "Only you can play in this match."
          : "Only you can play in this match. Others can’t join a CoD2x match in a browser yet."
  return (
    <>
      <div ref={bar} className={cn("mx-auto w-max p-4", wide && "invisible")}>
        <div role="group" aria-label="Who can join this match" className="glass flex h-11 items-center gap-3 rounded-capsule bg-glass-solid pe-1 ps-3 shadow-none!">
          {state.notice === "lost" ? <TriangleAlertIcon aria-hidden className="size-4 text-brand" /> : <Mark size={24} />}
          <span role="status" className="text-control">{line}</span>
          {open ? (
            <div className="flex gap-1">
              <CopyButton size="md" text={state.link} label="Copy Link" />
              <Button size="md" aria-haspopup="dialog" onClick={() => setSheet(true)}>Manage…</Button>
            </div>
          ) : (
            <Button size="md" aria-haspopup="dialog" disabled={!state.available} onClick={() => setSheet(true)}>Let Others Join…</Button>
          )}
        </div>
      </div>
      <Dialog open={sheet} onOpenChange={next => { if (!next) setSheet(false) }}>
        <DialogContent showCloseButton={false} className={cn(dialogPanel, sheetPanel, "max-h-dialog overflow-y-auto")}>
          {open
            ? <Manage state={state} actions={actions} onStop={stop} />
            : <LetIn state={state} onOpen={actions.open} />}
        </DialogContent>
      </Dialog>
      <ConfirmDialog
        ask={ask ? {
          title: "Stop sharing this match?",
          body: `${others === 1 ? "1 player leaves" : `${others} players leave`} the match, and the link and the address stop working. You keep playing.`,
          action: "Stop Sharing",
          danger: true,
        } : null}
        close={accepted => {
          setAsk(false)
          if (!accepted) return
          setSheet(false)
          actions.stop()
        }}
      />
    </>
  )
}

function CopyButton({ text, label, size }: { text: string; label: string; size?: "md" }) {
  const [copied, setCopied] = useState("")
  useEffect(() => {
    if (!copied) return
    const timer = setTimeout(() => setCopied(""), 2000)
    return () => clearTimeout(timer)
  }, [copied])
  return (
    <Button size={size} onClick={() => navigator.clipboard?.writeText(text).then(() => setCopied(text), () => {})}>
      <span role="status">{copied === text ? "Copied" : label}</span>
    </Button>
  )
}

function Head({ title, children }: { title: string; children: React.ReactNode }) {
  return (
    <div className={sheetHead}>
      <span className={sheetSymbol}><LinkIcon aria-hidden /></span>
      <div className="flex min-w-0 flex-col gap-1">
        <DialogTitle className={cn(dialogTitle, "text-subhead font-panel")}>{title}</DialogTitle>
        <DialogDescription className={dialogText}>{children}</DialogDescription>
      </div>
    </div>
  )
}

function LetIn({ state, onOpen }: { state: HostState; onOpen: (listed: boolean) => void }) {
  const [choice, setChoice] = useState("internet")
  const listed = state.listing && choice === "internet"
  const opening = state.phase === "opening"
  const who = listed ? "Anyone. The match is in the public server list."
    : "Only people you give the link or the address to." + (state.listing ? "" : " The public server list isn’t available here.")
  const problem = state.problem ? problems[state.problem]
    : state.notice === "lost" ? "Connection lost, so the others left. Your match goes on." : ""
  return (
    <>
      <Head title="Let others join this match">They play on a Mac, on Windows or in a browser, and join you here.</Head>
      {problem && <Banner tone="bad" role="alert" icon={<TriangleAlertIcon aria-hidden />}>{problem}</Banner>}
      <Group inGlass>
        <Row tight title="Who can join" detail={who}>
          <ToggleGroup
            aria-label="Who can join"
            className={segmentGroup}
            disabled={opening}
            value={[listed ? "internet" : "link"]}
            onValueChange={next => { if (next[0]) setChoice(next[0]) }}
          >
            <ToggleGroupItem value="internet" className={segmentItem} disabled={!state.listing}>The Internet</ToggleGroupItem>
            <ToggleGroupItem value="link" className={segmentItem}>Link or Address</ToggleGroupItem>
          </ToggleGroup>
        </Row>
        <Row tight title="How long" detail="Until you stop sharing, end the match or close this tab." />
        <Row tight title="Your own address stays private" detail="Players connect through CoD2 Unbound." />
      </Group>
      <DialogFooter className={dialogFooter}>
        <span className="mr-auto text-xs text-tertiary">Your match goes on either way.</span>
        <DialogClose render={<Button size="md" className={sheetButton} />}>Cancel</DialogClose>
        <Button variant="prominent" size="md" className={sheetProminent} disabled={opening} onClick={() => onOpen(listed)}>
          {opening ? "Opening…" : state.problem ? "Try Again" : "Let Others Join"}
        </Button>
      </DialogFooter>
    </>
  )
}

function Manage({ state, actions, onStop }: { state: HostState; actions: HostActions; onStop: () => void }) {
  const status = state.status
  const match = status && [mapPlace(status.map), modeName(status.mode), `${status.players.length} of ${status.limit} players`].join(" · ") + "."
  const reach = state.listed ? "In the public server list within a few minutes."
    : state.notice === "unlisted" ? "The public server list isn’t available right now, so only people with the link or the address can join."
      : "Only people with the link or the address can join."
  return (
    <>
      <Head title="Others can join this match">{[match, reach].filter(Boolean).join(" ")}</Head>
      <Group inGlass className="shrink-0">
        <Row tight title="Address" detail={<span className="font-mono select-text">{state.address}</span>}>
          <CopyButton text={state.address} label="Copy" />
        </Row>
        <Row tight title="Invite link" detail="Opens the match in a browser. A password is not in the link.">
          <CopyButton text={state.link} label="Copy Link" />
        </Row>
      </Group>
      {!!status?.players.length && (
        <Section title="Players" className="flex min-h-40 flex-col">
          <Group inGlass className="overflow-y-auto">
            {status.players.map(player => (
              <Row
                key={player.id}
                tight
                title={player.name}
                detail={player.host ? `You · score ${player.score}` : `Score ${player.score} · ${player.ping} ms`}
              >
                {player.canKick && <Button aria-label={`Kick ${player.name}`} onClick={() => actions.kick(player.id)}>Kick</Button>}
              </Row>
            ))}
          </Group>
        </Section>
      )}
      <DialogFooter className={dialogFooter}>
        <Button size="md" variant="danger" className={cn(sheetButton, "mr-auto")} onClick={onStop}>Stop Sharing</Button>
        <Button size="md" className={sheetButton} disabled={!state.rotation || state.rotating} onClick={actions.nextMap}>Next Map</Button>
        <DialogClose render={<Button size="md" variant="prominent" className={sheetProminent} />}>Done</DialogClose>
      </DialogFooter>
    </>
  )
}
