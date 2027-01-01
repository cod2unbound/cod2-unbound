import { copyText } from "@/lib/copy"
import { cn } from "cn"
import { RadioTowerIcon, LinkIcon, TriangleAlertIcon } from "lucide-react"
import { useEffect, useRef, useState } from "react"

import { ConfirmDialog } from "@/components/confirm"
import {
  dialogFooter,
  dialogPanel,
  dialogText,
  dialogTitle,
  fieldInput,
  segmentGroup,
  segmentItem,
  sheetButton,
  sheetHead,
  sheetPanel,
  sheetProminent,
  sheetSymbol,
} from "@/components/controls"
import { Banner, Group, Mark, Row, Section } from "@/components/parts"
import { SecretInput } from "@/components/secret-input"
import { Button } from "@/components/ui/button"
import {
  Dialog,
  DialogClose,
  DialogContent,
  DialogDescription,
  DialogFooter,
  DialogTitle,
} from "@/components/ui/dialog"
import { ToggleGroup, ToggleGroupItem } from "@/components/ui/toggle-group"
import { overLine } from "@/core/host-notice"
import { keysSilentWords, whoCanJoin } from "@/lib/key-silence.ts"
import { mapName, modeName } from "@/lib/names"

/** `session` tells two players apart who had the same place one after the other. */
type Player = { id: number; session: number; name: string; score: number; ping: number; host: boolean }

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
  /** The server asks for a password already. */
  locked: boolean
  status: { name: string; map: string; mode: string; limit: number } | null
  players: Array<Player>
  rotation: boolean
  rotating: boolean
  problem: "" | "busy" | "limit" | "offline"
  /** The start from the launcher worked, but nobody else can reach the server. `wanted` is the public list. */
  startFailed?: boolean
  wanted?: boolean
  /** The key server is silent, so the original game lets nobody new in. */
  keysSilent?: boolean
  notice: "" | "stopped" | "lost" | "unlisted" | "reloaded" | "away"
  /** What the server's own maps and game types are called, by their lower-case keys. */
  names: Record<string, string>
  /** Why the server this player was on is gone. */
  ended: { why: keyof typeof endings; link: string } | null
}

export type HostActions = {
  open(listed: boolean, password: string): void
  stop(): void
  nextMap(): void
  kick(id: number, session: number): void
  size(width: number, height: number): void
  wide(open: boolean): void
  /** The notice after a reload, or the card about a server that ended, has been read. */
  dismiss(): void
  /** Quit the game and go to Home, or to the server's link to join once more. */
  leave(again: boolean): void
}

const endings = {
  stopped: [
    "The host stopped sharing",
    "You left the match, and its address no longer works. Ask the host for a new one to play again.",
  ],
  match: ["The match has ended", "The host ended it, and its address no longer works."],
  host: [
    "The host is gone",
    "They closed the game or lost their connection, and the match’s address no longer works.",
  ],
  offline: [
    "Your connection was lost",
    "You left the server. It may still be running, so you can try to join it again.",
  ],
}

// The game takes a password as one word on a console line.
const passwordFits = (password: string) => /^[!#-:<-[\]-~]*$/.test(password)

const problems = {
  busy: "All places for matches in a browser are taken right now. Try again in a few minutes. Your match goes on.",
  limit:
    "Too many matches are already open from your connection. Stop sharing one of them, then try again. Your match goes on.",
  offline: "CoD2 Unbound didn’t answer. Check your internet connection, then try again. Your match goes on.",
}

/* The page's own words over the game: why a server is gone, or who can join the match in this tab. */
export function HostPanel({ state, actions }: { state: HostState; actions: HostActions }) {
  if (state.ended) {
    return <Ended ended={state.ended} actions={actions} />
  }
  return state.phase !== "none" || overLine(state) ? <Bar state={state} actions={actions} /> : null
}

/* Over the game while its own menu is open: a bar that says who can join, and one sheet to open the match or to look
   after it. The game page makes the frame as small as the bar, so that the rest of the menu stays in reach. */
function Bar({ state, actions }: { state: HostState; actions: HostActions }) {
  const [sheet, setSheet] = useState(!!state.startFailed)
  const [ask, setAsk] = useState(false)
  const bar = useRef<HTMLDivElement>(null)
  // Manage pins the bar on focus and disappears when it folds. Return from the
  // sheet to the toggle, which stays reachable in both sizes.
  const toggle = useRef<HTMLButtonElement>(null)
  const open = state.phase === "open"
  const others = state.players.filter((player) => !player.host).length
  const wide = sheet || ask
  const over = overLine(state)
  const [expanded, setExpanded] = useState(true)
  const [held, setHeld] = useState(false)
  const [pinned, setPinned] = useState(false)
  const alert = state.notice === "lost" || state.keysSilent
  // Roster polls must not keep restarting the timer. A manual choice lasts until sharing changes.
  const [previous, setPrevious] = useState({ open, alert, notice: state.notice })
  if (previous.open !== open || previous.alert !== alert || previous.notice !== state.notice) {
    setPrevious({ open, alert, notice: state.notice })
    setExpanded(true)
    setPinned(false)
  }
  useEffect(() => {
    if (pinned || held || wide || over || !expanded) {
      return
    }
    const timer = setTimeout(() => setExpanded(false), 5000)
    return () => clearTimeout(timer)
  }, [open, alert, state.notice, pinned, held, wide, over, expanded])

  // The player asked for a server that others can reach: say at once that they can't.
  const [failed, setFailed] = useState(state.startFailed)
  if (failed !== state.startFailed) {
    setFailed(state.startFailed)
    if (state.startFailed) {
      setSheet(true)
    }
  }
  useEffect(() => actions.wide(wide), [actions, wide])
  useEffect(() => {
    const element = bar.current
    if (!element) {
      return
    }
    const observer = new ResizeObserver(() => actions.size(element.offsetWidth, element.offsetHeight))
    observer.observe(element)
    return () => observer.disconnect()
  }, [actions])

  const stop = () => {
    if (others) {
      return setAsk(true)
    }
    setSheet(false)
    actions.stop()
  }
  const line = over
    ? over
    : open
      ? [
          whoCanJoin(state.keysSilent).bar,
          state.status && `${state.players.length} of ${state.status.limit} players`,
        ]
          .filter(Boolean)
          .join(" · ")
      : state.notice === "stopped"
        ? "Sharing stopped. Nobody else can join now."
        : state.notice === "lost"
          ? "Connection lost, so the others left. Your match goes on."
          : state.available
            ? "Only you can play in this match."
            : "Only you can play in this match. Others can’t join this version of the game in a browser."
  return (
    <>
      <div className="flex justify-end">
        <div ref={bar} className={cn("w-max max-w-80 shrink-0 p-3", wide && "invisible")}>
          <div
            role="group"
            aria-label="Who can join this match"
            onPointerEnter={() => setHeld(true)}
            onPointerLeave={() => setHeld(false)}
            className="flex flex-col items-end gap-1 rounded-panel glass bg-glass-solid p-1 shadow-none!"
          >
            {(expanded || over) && (
              <span role="status" className="px-3 py-1 text-end text-control">
                {line}
              </span>
            )}
            <div className="flex items-center gap-1">
              {over ? (
                <Button size="md" onClick={() => actions.dismiss()}>
                  OK
                </Button>
              ) : (
                <>
                  <Button
                    ref={toggle}
                    size="icon"
                    variant="icon"
                    aria-label={expanded ? "Hide match controls" : "Show match controls"}
                    aria-expanded={expanded}
                    onClick={() => {
                      setPinned(true)
                      setExpanded(!expanded)
                    }}
                  >
                    {alert ? (
                      <TriangleAlertIcon aria-hidden className="text-brand" />
                    ) : (
                      <RadioTowerIcon aria-hidden />
                    )}
                  </Button>
                  {open && <CopyButton size="md" text={state.link} label="Copy Link" />}
                  {expanded && (
                    <Button
                      size="md"
                      aria-haspopup="dialog"
                      disabled={!open && !state.available}
                      onFocus={() => setPinned(true)}
                      onClick={() => setSheet(true)}
                    >
                      {open ? "Manage…" : "Let Others Join…"}
                    </Button>
                  )}
                </>
              )}
            </div>
          </div>
        </div>
      </div>
      <Dialog
        open={sheet}
        onOpenChange={(next) => {
          if (next) {
            return
          }
          setSheet(false)
          if (state.startFailed) {
            actions.dismiss()
          }
        }}
      >
        <DialogContent
          finalFocus={toggle}
          showCloseButton={false}
          className={cn(dialogPanel, sheetPanel, "overflow-y-auto max-h-dialog")}
        >
          {open ? (
            <Manage state={state} actions={actions} onStop={stop} />
          ) : (
            <LetIn state={state} onOpen={(listed, password) => actions.open(listed, password)} />
          )}
        </DialogContent>
      </Dialog>
      <ConfirmDialog
        ask={
          ask
            ? {
                title: "Stop sharing this match?",
                body: `${others === 1 ? "1 player leaves" : `${others} players leave`} the match, and the link and the address stop working. You keep playing.`,
                action: "Stop Sharing",
                danger: true,
              }
            : null
        }
        close={(accepted) => {
          setAsk(false)
          if (!accepted) {
            return
          }
          setSheet(false)
          actions.stop()
        }}
      />
    </>
  )
}

/* Shown over the game's own main menu, which stays behind it. */
function Ended({ ended, actions }: { ended: NonNullable<HostState["ended"]>; actions: HostActions }) {
  const [title, text] = endings[ended.why]
  const again = ended.why === "offline"
  useEffect(() => {
    actions.wide(true)
    return () => actions.wide(false)
  }, [actions])
  return (
    <Dialog
      open
      onOpenChange={(next) => {
        if (!next) {
          actions.dismiss()
        }
      }}
    >
      <DialogContent showCloseButton={false} role="alertdialog" className={cn(dialogPanel, sheetPanel)}>
        <div className="flex items-center gap-3.5">
          <Mark size={44} />
          <div className="flex min-w-0 flex-1 flex-col gap-0.75">
            <DialogTitle className={cn(dialogTitle, "text-subhead font-panel")}>{title}</DialogTitle>
            <DialogDescription className={dialogText}>{text}</DialogDescription>
          </div>
        </div>
        <DialogFooter className={dialogFooter}>
          <DialogClose render={<Button size="md" className={sheetButton} />}>Stay in the Game</DialogClose>
          <Button
            variant="prominent"
            size="md"
            className={sheetProminent}
            autoFocus
            onClick={() => actions.leave(again)}
          >
            {again ? "Join Again" : "Back to Home"}
          </Button>
        </DialogFooter>
      </DialogContent>
    </Dialog>
  )
}

export function CopyButton({ text, label, size }: { text: string; label: string; size?: "md" }) {
  const [copied, setCopied] = useState<{ text: string; ok: boolean } | null>(null)
  useEffect(() => {
    if (!copied) {
      return
    }
    const timer = setTimeout(() => setCopied(null), 2000)
    return () => clearTimeout(timer)
  }, [copied])
  return (
    <Button size={size} onClick={() => void copyText(text).then((ok) => setCopied({ text, ok }))}>
      <span role="status">{copied?.text === text ? (copied.ok ? "Copied" : "Couldn’t Copy") : label}</span>
    </Button>
  )
}

function Head({ title, children }: { title: string; children: React.ReactNode }) {
  return (
    <div className={sheetHead}>
      <span className={sheetSymbol}>
        <LinkIcon aria-hidden />
      </span>
      <div className="flex min-w-0 flex-col gap-1">
        <DialogTitle className={cn(dialogTitle, "text-subhead font-panel")}>{title}</DialogTitle>
        <DialogDescription className={dialogText}>{children}</DialogDescription>
      </div>
    </div>
  )
}

function LetIn({ state, onOpen }: { state: HostState; onOpen: (listed: boolean, password: string) => void }) {
  const [choice, setChoice] = useState(state.wanted ? "internet" : "link")
  const [password, setPassword] = useState("")
  const fits = passwordFits(password)
  const listed = state.listing && choice === "internet"
  const opening = state.phase === "opening"
  const who = listed
    ? "Anyone. The match is in the public server list."
    : "Not in the public server list. Anyone who has the address can try to join." +
      (state.listing ? "" : " The list isn’t available here.")
  const problem = state.problem
    ? problems[state.problem]
    : state.notice === "lost"
      ? "Connection lost, so the others left. Your match goes on."
      : ""
  return (
    <>
      <Head title="Let others join this match">
        They play on a Mac, on Windows or in a browser, and join you here.
      </Head>
      {problem && (
        <Banner tone="bad" role="alert" icon={<TriangleAlertIcon aria-hidden />}>
          {problem}
        </Banner>
      )}
      <Group inGlass>
        <Row tight title="Who can join" detail={who}>
          <ToggleGroup
            aria-label="Who can join"
            className={segmentGroup}
            disabled={opening}
            value={[listed ? "internet" : "link"]}
            onValueChange={(next) => {
              if (next[0]) {
                setChoice(next[0])
              }
            }}
          >
            <ToggleGroupItem value="internet" className={segmentItem} disabled={!state.listing}>
              The Internet
            </ToggleGroupItem>
            <ToggleGroupItem value="link" className={segmentItem}>
              Link or Address
            </ToggleGroupItem>
          </ToggleGroup>
        </Row>
        <Row
          tight
          title="Password to join"
          detail={
            !fits ? (
              <span role="alert" className="text-negative">
                Passwords can’t contain spaces, quotation marks, semicolons, backslashes or letters outside
                plain English.
              </span>
            ) : state.locked ? (
              "This match already asks for one. Type a new one to change it."
            ) : (
              "Leave empty for an open match. Players are asked for it when they join."
            )
          }
        >
          <SecretInput
            className={cn(fieldInput, "w-40", !fits && "border-negative")}
            value={password}
            onChange={(event) => setPassword(event.target.value)}
            maxLength={32}
            placeholder={state.locked ? "Unchanged" : "None"}
            aria-label="Password to join"
            aria-invalid={!fits || undefined}
            disabled={opening}
          />
        </Row>
        <Row tight title="How long" detail="Until you stop sharing, end the match or close this tab." />
        <Row tight title="Your own address stays private" detail="Players connect through CoD2 Unbound." />
      </Group>
      <DialogFooter className={dialogFooter}>
        <span className="me-auto text-xs text-tertiary">Your match goes on either way.</span>
        <DialogClose render={<Button size="md" className={sheetButton} />}>Cancel</DialogClose>
        <Button
          variant="prominent"
          size="md"
          className={sheetProminent}
          disabled={opening || !fits}
          onClick={() => onOpen(listed, password)}
        >
          {opening ? "Opening…" : state.problem ? "Try Again" : "Let Others Join"}
        </Button>
      </DialogFooter>
    </>
  )
}

function Manage({ state, actions, onStop }: { state: HostState; actions: HostActions; onStop: () => void }) {
  const status = state.status
  const match =
    status &&
    [
      state.names[status.map.toLowerCase()] ?? mapName(status.map),
      state.names[status.mode.toLowerCase()] ?? modeName(status.mode),
      `${state.players.length} of ${status.limit} players`,
    ].join(" · ") + "."
  const reach = state.listed
    ? "In the public server list within a few minutes."
    : state.notice === "unlisted"
      ? "The public server list isn’t available right now, so only people with the address find it."
      : "Not in the public server list. Anyone who has the address can try to join."
  return (
    <>
      <Head title={whoCanJoin(state.keysSilent).title}>
        {[match, reach, state.locked && "They need the password."].filter(Boolean).join(" ")}
      </Head>
      {state.keysSilent && (
        <Banner role="status" icon={<TriangleAlertIcon aria-hidden />}>
          {keysSilentWords}
        </Banner>
      )}
      <Group inGlass className="shrink-0">
        <Row tight title="Address" detail={<span className="font-mono select-text">{state.address}</span>}>
          <CopyButton text={state.address} label="Copy" />
        </Row>
        <Row
          tight
          title="Invite link"
          detail="Opens the match in a browser. The password is not in the link."
        >
          <CopyButton text={state.link} label="Copy Link" />
        </Row>
      </Group>
      {!!state.players.length && (
        <Section title="Players" className="flex min-h-40 flex-col">
          <Group inGlass className="overflow-y-auto">
            {state.players.map((player) => (
              <Row
                key={`${player.id}:${player.session}`}
                tight
                title={player.name}
                detail={
                  player.host ? `You · score ${player.score}` : `Score ${player.score} · ${player.ping} ms`
                }
              >
                {!player.host && (
                  <Button
                    aria-label={`Kick ${player.name}`}
                    onClick={() => actions.kick(player.id, player.session)}
                  >
                    Kick
                  </Button>
                )}
              </Row>
            ))}
          </Group>
        </Section>
      )}
      <DialogFooter className={dialogFooter}>
        <Button size="md" variant="danger" className={cn(sheetButton, "me-auto")} onClick={onStop}>
          Stop Sharing
        </Button>
        <Button
          size="md"
          className={sheetButton}
          disabled={!state.rotation || state.rotating}
          onClick={() => actions.nextMap()}
        >
          Next Map
        </Button>
        <DialogClose render={<Button size="md" variant="prominent" className={sheetProminent} />}>
          Done
        </DialogClose>
      </DialogFooter>
    </>
  )
}
