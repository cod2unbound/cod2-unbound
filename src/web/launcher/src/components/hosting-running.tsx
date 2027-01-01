import { cn } from "cn"
import { CircleCheckIcon, ClockIcon, LayersIcon, PlayIcon, TriangleAlertIcon, UserIcon } from "lucide-react"
import { useEffect, useRef, useState } from "react"
import type * as React from "react"

import {
  dialogFooter,
  dialogPanel,
  dialogText,
  dialogTitle,
  sheetHead,
  sheetPanel,
  sheetProminent,
  sheetSymbol,
  sheetTop,
} from "@/components/controls"
import { CopyButton } from "@/components/host-panel"
import type { HostState } from "@/components/host-panel"
import { Banner, Group, Row, Section, Status, WideRow } from "@/components/parts"
import { Button } from "@/components/ui/button"
import {
  Dialog,
  DialogClose,
  DialogContent,
  DialogDescription,
  DialogFooter,
  DialogTitle,
} from "@/components/ui/dialog"
import { activeMod, hostedMapName, runningLine, serverGameTypes } from "@/core/hosted-content"
import type { HostedServer } from "@/core/hosted-server"
import { gameTypeTitle } from "@/core/hosted-server"
import { serverGameType, serverMaps } from "@/core/hosting-config"
import { joinCode } from "@/core/join-code"
import type { Hosting, LiveServer } from "@/lib/hosting"
import { browserRate } from "@/lib/hosting-list"
import { editionName } from "@/lib/names"
import { saveFile } from "@/lib/save-file"
import { useStore } from "@/lib/use-store"

type Player = HostState["players"][number]
/* As many players as the page lists itself. */
const listed = 6

/* A server that runs beside this page: who is on it, how to join it, and what it says. */
export function HostingRunning({
  hosting,
  server,
  live,
}: {
  hosting: Hosting
  server: HostedServer
  live: LiveServer | null
}) {
  useStore(hosting)
  const [all, setAll] = useState(false)
  const content = hosting.content(server.id),
    control = hosting.control
  const host = live?.host
  const starting = !live?.since
  const lost = !starting && host?.phase !== "open"
  const players = starting || lost ? [] : (host?.players ?? [])
  const limit = host?.status?.limit || server.players
  const type = host?.status?.mode || serverGameType(server, content)
  const mode =
    serverGameTypes(server, content).find((known) => known.id === type)?.title ?? gameTypeTitle(type)
  const code = host ? joinCode(host.address) : null
  const line = runningLine(server, content, browserRate)
  const who = server.reach === "listed" ? "The Internet" : "Link or Address"
  const reach = lost
    ? "not reachable now"
    : server.reach !== "listed"
      ? "not in the public list"
      : starting
        ? "listed once it has started"
        : host?.listed
          ? "in the public list"
          : "the public list isn’t available"
  const saveLog = async () => {
    const log = await hosting.log(server)
    if (log) {
      saveFile(log)
    }
  }
  return (
    <section
      aria-label={`${server.name}, ${starting ? "starting" : "running"}`}
      className="@container flex min-h-0 min-w-0 flex-1 flex-col gap-3.5"
    >
      <div className="flex items-center justify-between gap-3 @max-3xl:flex-wrap">
        <div className="flex min-w-0 items-baseline gap-3.5">
          <h1 className="m-0 truncate text-dialog leading-display font-bold text-heading">{server.name}</h1>
          <Status
            tone={starting ? "none" : "ok"}
            icon={starting ? <ClockIcon aria-hidden /> : <CircleCheckIcon aria-hidden />}
          >
            <span role="status">{starting ? "Starting…" : <Uptime since={live.since} />}</span>
          </Status>
        </div>
        <div className="flex shrink-0 items-center gap-2.5">
          <Button onClick={() => hosting.edit(server.id)}>Edit…</Button>
          <Button
            disabled={starting || lost || !host?.rotation || host.rotating}
            onClick={() => control?.nextMap()}
          >
            Next Map
          </Button>
          <Button
            variant={lost ? undefined : "prominent"}
            disabled={starting}
            onClick={() => control?.join()}
          >
            <PlayIcon aria-hidden />
            Join
          </Button>
          <Button variant="danger" onClick={() => control?.end()}>
            Stop Server
          </Button>
        </div>
      </div>
      {lost && (
        <Banner tone="bad" role="alert" icon={<TriangleAlertIcon aria-hidden />} className="items-center">
          <div className="flex items-center gap-3">
            <span className="min-w-0 flex-1">
              <span className="font-semibold">Nobody can reach this server right now.</span>
              <br />
              <span className="text-muted-foreground">
                The connection to CoD2 Unbound was lost, so the players left. The server still runs in this
                tab. It gets a new address when you open it again.
              </span>
            </span>
            <Button
              variant="prominent"
              disabled={host?.phase === "opening"}
              onClick={() => control?.open(server.reach === "listed", "")}
            >
              Open Again
            </Button>
          </div>
        </Banner>
      )}
      <div className="grid grid-cols-2 gap-3.5 @3xl:grid-cols-4">
        <Tile caption="players">
          <span className="font-stencil text-page font-extrabold text-numeral">
            {players.length}
            <span className="text-lg text-tertiary"> / {limit}</span>
          </span>
        </Tile>
        <Tile caption={starting ? "The first map is loading" : mode}>
          <Words>{hostedMapName(content, host?.status?.map || serverMaps(server, content)[0])}</Words>
        </Tile>
        <Tile caption={server.rules === "zpam" ? "Competitive · zPAM" : "Public"}>
          <Words>{editionName(server.engine === "cod2x")}</Words>
        </Tile>
        <Tile caption={reach}>
          <Words>{who}</Words>
        </Tile>
      </div>
      {line && (
        <p role="note" className="t-sub m-0 flex items-start gap-2 px-1.5">
          <LayersIcon aria-hidden className="mbs-0.25 size-3.75 shrink-0 text-tertiary" />
          <span>{line}</span>
        </p>
      )}
      <div className="-m-1 grid min-h-0 flex-1 gap-5 overflow-y-auto p-1 @2xl:grid-cols-2">
        <div className="flex min-w-0 flex-col gap-3.5">
          <Section heading="h2" title="How to join">
            <Group>
              {!starting && !lost && host ? (
                <>
                  <WideRow
                    title="Address"
                    controls={
                      <>
                        {code && <CopyButton text={code} label="Copy Code" />}
                        <CopyButton text={host.address} label="Copy Address" />
                      </>
                    }
                  >
                    <span className="flex flex-wrap items-baseline gap-x-3 font-mono select-text">
                      {code && <span className="text-intro font-bold text-heading">{code}</span>}
                      <span className="text-xs text-address">{host.address}</span>
                    </span>
                    {code && (
                      <span className="t-help">
                        The join code is the address in a short form. It is the address of this match, not of
                        your computer.
                      </span>
                    )}
                  </WideRow>
                  <WideRow title="Invite link" controls={<CopyButton text={host.link} label="Copy Link" />}>
                    <span className="t-help">
                      Opens the server in a browser. On a Mac or a PC, friends type the{" "}
                      {code ? "code or the " : ""}address. The password is not in the link.
                    </span>
                  </WideRow>
                </>
              ) : (
                <Row
                  title="Address"
                  detail={
                    starting
                      ? "Shown here as soon as the server has started."
                      : "None while the connection is lost."
                  }
                />
              )}
              <Row
                title="Keep this tab open"
                detail="Closing it ends the server, and so does a computer that goes to sleep."
              />
            </Group>
          </Section>
          <Section heading="h2" title="Players">
            <Group>
              {players.slice(0, listed).map((player) => (
                <PlayerRow key={`${player.id}:${player.session}`} player={player} onKick={control?.kick} />
              ))}
              {players.length > listed && (
                <Row title={`${players.length - listed} more`}>
                  <Button aria-haspopup="dialog" onClick={() => setAll(true)}>
                    All {players.length} Players…
                  </Button>
                </Row>
              )}
              {!players.length && (
                <Row
                  title={lost ? "No one is on the server" : "No one is on the server yet"}
                  detail={
                    lost
                      ? "Open it again, then share its new address."
                      : starting
                        ? "The server is still starting."
                        : "Share the address above."
                  }
                />
              )}
            </Group>
          </Section>
        </div>
        <section className="flex min-h-60 min-w-0 flex-col">
          <div className="flex items-baseline justify-between px-1.5 pbe-2">
            <h2 className="m-0 text-control font-semibold text-muted-foreground">Server log</h2>
            <Button variant="quiet" className="h-auto px-0 font-normal" onClick={() => void saveLog()}>
              Download Log
            </Button>
          </div>
          <Log lines={live?.log ?? []} />
        </section>
      </div>
      <Dialog open={all} onOpenChange={setAll}>
        <DialogContent showCloseButton={false} className={cn(dialogPanel, sheetPanel, sheetTop)}>
          <div className={sheetHead}>
            <span className={sheetSymbol}>
              <UserIcon aria-hidden />
            </span>
            <div className="flex min-w-0 flex-col gap-1">
              <DialogTitle className={cn(dialogTitle, "text-subhead font-panel wrap-anywhere")}>
                Players on {server.name}
              </DialogTitle>
              <DialogDescription className={dialogText}>
                {players.length} of {limit}. Kick removes a player. They can join again after 5 minutes.
              </DialogDescription>
            </div>
          </div>
          <Group inGlass className="max-h-95 min-h-0 overflow-y-auto">
            {players.map((player) => (
              <PlayerRow
                key={`${player.id}:${player.session}`}
                player={player}
                onKick={control?.kick}
                tight
              />
            ))}
            {!players.length && <Row tight title="No one is on the server" />}
          </Group>
          <DialogFooter className={dialogFooter}>
            <DialogClose render={<Button size="md" variant="prominent" className={sheetProminent} />}>
              Done
            </DialogClose>
          </DialogFooter>
        </DialogContent>
      </Dialog>
    </section>
  )
}

function Tile({ caption, children }: { caption: string; children: React.ReactNode }) {
  return (
    <div className="flex min-w-0 flex-col justify-end gap-1.25 rounded-panel border border-border bg-card p-4">
      {children}
      <span className="t-help truncate">{caption}</span>
    </div>
  )
}
const Words = ({ children }: { children: string }) => (
  <span className="truncate text-xl font-semibold text-heading">{children}</span>
)

function PlayerRow({
  player,
  onKick,
  tight,
}: {
  player: Player
  onKick?: (id: number, session: number) => void
  tight?: boolean
}) {
  return (
    <Row tight={tight} className="min-h-10" title={<span className="block truncate">{player.name}</span>}>
      <span className="t-help tabular-nums">{player.host ? "You" : `${player.ping} ms`}</span>
      {!player.host && (
        <Button
          size="sm"
          aria-label={`Remove ${player.name} from the server`}
          onClick={() => onKick?.(player.id, player.session)}
        >
          Kick
        </Button>
      )}
    </Row>
  )
}

/* How long it has been running, counted in whole minutes. */
function Uptime({ since }: { since: number }) {
  const [now, setNow] = useState(Date.now)
  useEffect(() => {
    const timer = setInterval(() => setNow(Date.now()), 30_000)
    return () => clearInterval(timer)
  }, [])
  const minutes = Math.floor((now - since) / 60_000)
  if (minutes < 1) {
    return "Running"
  }
  return minutes < 60
    ? `Running for ${minutes} min`
    : `Running for ${Math.floor(minutes / 60)} h ${minutes % 60} min`
}

/* The newest lines stay in view until the player scrolls back. */
function Log({ lines }: { lines: ReadonlyArray<string> }) {
  const box = useRef<HTMLDivElement>(null),
    atEnd = useRef(true)
  useEffect(() => {
    if (atEnd.current && box.current) {
      box.current.scrollTop = box.current.scrollHeight
    }
  }, [lines])
  return (
    <div
      ref={box}
      role="log"
      aria-label="Server log"
      tabIndex={0}
      onScroll={(event) => {
        const { scrollTop, scrollHeight, clientHeight } = event.currentTarget
        atEnd.current = scrollHeight - scrollTop - clientHeight < 24
      }}
      className="min-h-0 flex-1 overflow-y-auto rounded-well border border-well-stroke bg-well px-3.5 py-3 font-mono text-xs leading-relaxed text-muted-foreground outline-none select-text focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-ring/75"
    >
      {lines.map((line, index) => (
        <div key={index} className="wrap-anywhere whitespace-pre-wrap">
          {line}
        </div>
      ))}
    </div>
  )
}
