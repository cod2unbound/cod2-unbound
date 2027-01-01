import { ContextMenu } from "@base-ui/react/context-menu"
import { cn } from "cn"
import {
  AppWindowIcon,
  CircleCheckIcon,
  CircleMinusIcon,
  FileTextIcon,
  PlusIcon,
  RadioIcon,
  TriangleAlertIcon,
} from "lucide-react"
import type { LucideIcon } from "lucide-react"

import { useState } from "react"

import { useConfirm } from "@/components/confirm"
import { menuPanel } from "@/components/controls"
import { ExportSheet } from "@/components/hosting-export"
import { FilesSheet } from "@/components/hosting-files"
import { HostingForm } from "@/components/hosting-form"
import { HostingRunning } from "@/components/hosting-running"
import { Empty } from "@/components/parts"
import { ServerScopes } from "@/components/server-scopes"
import { glassButton } from "@/components/servers"
import { Button } from "@/components/ui/button"
import { DropdownMenuItem, DropdownMenuSeparator } from "@/components/ui/dropdown-menu"
import type { HostState } from "@/components/host-panel"
import { hostedMapName } from "@/core/hosted-content"
import type { HostedContent } from "@/core/hosted-content"
import type { HostedServer } from "@/core/hosted-server"
import type { HostPhase, Hosting } from "@/lib/hosting"
import { editionName } from "@/lib/names"
import { saveFile } from "@/lib/save-file"
import { useStore } from "@/lib/use-store"

/* Servers > Hosting: the servers a player keeps in this browser, and the form or the state of the one in front. */
export function HostingPage({ hosting }: { hosting: Hosting }) {
  const state = useStore(hosting)
  const confirm = useConfirm()
  const none = !state.servers.length && !state.draft
  const current = hosting.current()
  const phase = current && hosting.phase(current.id)
  const [sheet, setSheet] = useState<"files" | "export" | null>(null)

  async function download(server: HostedServer) {
    const found = await hosting.downloadFiles(server.id)
    if (found) {
      saveFile(found)
    }
  }
  function exportIt(server: HostedServer) {
    hosting.select(server.id)
    setSheet("export")
  }

  async function remove(server: HostedServer) {
    const sure = await confirm({
      title: `Delete “${server.name}”?`,
      body: "Its settings, its log and its custom files are deleted from this browser. This can’t be undone.",
      action: "Delete",
      danger: true,
    })
    if (sure) {
      await hosting.remove(server.id)
    }
  }

  return (
    <main className="flex h-full flex-col">
      <div className="z-5 flex h-15.5 shrink-0 items-start gap-3 ps-8 pe-6 max-lg:gap-2 max-lg:px-4">
        <ServerScopes current="hosting" />
        <div className="flex-1" />
        {!none && (
          <>
            <button
              type="button"
              className={cn(glassButton, "ps-3 disabled:pointer-events-none disabled:opacity-40")}
              aria-haspopup="dialog"
              disabled={!current || state.reading}
              onClick={() => setSheet("export")}
            >
              <FileTextIcon aria-hidden />
              <span>
                Export<span className="max-lg:sr-only"> for Another Machine</span>…
              </span>
            </button>
            <button type="button" className={cn(glassButton, "ps-3")} onClick={() => hosting.create()}>
              <PlusIcon aria-hidden />
              New Server
            </button>
          </>
        )}
      </div>
      {none ? (
        <NoServers
          onNew={() => hosting.create()}
          onExport={() => {
            hosting.create()
            setSheet("export")
          }}
        />
      ) : (
        <div className="flex min-h-0 flex-1 gap-5 ps-8 pe-6 pbe-6 max-lg:gap-4 max-lg:px-4">
          <ServerList
            hosting={hosting}
            onDelete={(server) => void remove(server)}
            onExport={exportIt}
            onDownload={(server) => void download(server)}
          />
          {current &&
            (phase?.at === "elsewhere" ? (
              <Empty title="Running in another tab" className="flex-1 pbs-37.5">
                <AppWindowIcon aria-hidden className="order-first size-10 text-tertiary" strokeWidth={1.3} />
                <p className="m-0 max-w-115 text-control text-muted-foreground">
                  “{current.name}” runs in another tab of this browser. Go to that tab to see its players,
                  change the map or stop it.
                </p>
              </Empty>
            ) : state.live &&
              (phase?.at === "starting" || phase?.at === "running") &&
              state.editing !== current.id ? (
              <HostingRunning key={current.id} hosting={hosting} server={current} live={state.live} />
            ) : (
              <HostingForm
                hosting={hosting}
                server={current}
                onDelete={() => void remove(current)}
                onFiles={() => {
                  hosting.clearFilesProblem()
                  setSheet("files")
                }}
              />
            ))}
        </div>
      )}
      {current && (
        <>
          <FilesSheet
            hosting={hosting}
            server={current}
            open={sheet === "files"}
            onClose={() => setSheet(null)}
          />
          <ExportSheet
            hosting={hosting}
            server={current}
            open={sheet === "export"}
            onClose={() => setSheet(null)}
          />
        </>
      )}
    </main>
  )
}

function NoServers({ onNew, onExport }: { onNew: () => void; onExport: () => void }) {
  return (
    <div className="flex min-h-0 flex-1 flex-col items-center gap-3 overflow-y-auto px-8 pbs-21 text-center">
      <RadioIcon aria-hidden className="size-12 shrink-0 text-muted-foreground" strokeWidth={1.2} />
      <h1 className="m-0 font-stencil text-host font-extrabold tracking-empty text-chip-icon uppercase">
        Host your own server
      </h1>
      <p className="m-0 max-w-140 text-control leading-copy text-pretty text-muted-foreground">
        Run a server in this tab for friends or for everyone, with CoD2x or the original 1.3, public rules or
        a competitive zPAM match. Or download the files for a server that runs somewhere else.
      </p>
      <div className="flex justify-center gap-2.5 pbs-1.5">
        <Button variant="prominent" size="lg" onClick={onNew}>
          <PlusIcon aria-hidden />
          New Server
        </Button>
        <Button size="lg" aria-haspopup="dialog" onClick={onExport}>
          Download a server.cfg…
        </Button>
      </div>
      <p className="t-help m-0">
        The server uses your own game files. Nothing is contacted until you start it.
      </p>
    </div>
  )
}

type HostStatus = { text: string; icon: LucideIcon; tone: string }

/* What the list says of a server, and the sign before its name. */
function told(
  server: HostedServer,
  phase: HostPhase,
  live: HostState | undefined,
  content: HostedContent
): HostStatus {
  switch (phase.at) {
    case "starting":
      return { text: "Starting…", icon: CircleCheckIcon, tone: "text-positive" }
    case "running":
      return {
        text: [
          "Running",
          live?.status && `${live.players.length} of ${live.status.limit}`,
          live?.status?.map && hostedMapName(content, live.status.map),
        ]
          .filter(Boolean)
          .join(" · "),
        icon: CircleCheckIcon,
        tone: "text-positive",
      }
    case "elsewhere":
      return { text: "Running in another tab", icon: CircleCheckIcon, tone: "text-positive" }
    case "failed":
      return {
        text: phase.why === "error" || phase.why === "map" ? "Stopped with an error" : "Couldn’t start",
        icon: TriangleAlertIcon,
        tone: "text-negative",
      }
    default:
      return {
        text: `Stopped · ${editionName(server.engine === "cod2x")}`,
        icon: CircleMinusIcon,
        tone: "text-tertiary",
      }
  }
}

type Act = (server: HostedServer) => void

function ServerList({
  hosting,
  onDelete,
  onExport,
  onDownload,
}: {
  hosting: Hosting
  onDelete: Act
  onExport: Act
  onDownload: Act
}) {
  const state = useStore(hosting)
  return (
    <section
      aria-label="Your servers"
      className="flex w-75 shrink-0 flex-col gap-1.5 rounded-panel border border-border bg-card px-3 py-3.5 max-lg:w-55"
    >
      <h2 className="t-label m-0 px-2 pbs-1 pbe-1.5">Your servers</h2>
      <div className="-m-1 flex min-h-0 flex-1 flex-col gap-1.5 overflow-y-auto p-1">
        {state.draft && (
          <ListRow
            name="New server"
            detail="Not saved yet"
            icon={PlusIcon}
            tone="text-tertiary"
            chosen={state.selection === null}
            onChoose={() => hosting.select(null)}
          />
        )}
        {state.servers.map((server) => {
          const { text, icon, tone } = told(
            server,
            hosting.phase(server.id),
            state.live?.host,
            hosting.content(server.id)
          )
          const busy = ["starting", "running", "elsewhere"].includes(hosting.phase(server.id).at)
          return (
            <ContextMenu.Root key={server.id}>
              <ContextMenu.Trigger>
                <ListRow
                  name={server.name || "My Server"}
                  detail={text}
                  icon={icon}
                  tone={tone}
                  chosen={state.selection === server.id}
                  onChoose={() => hosting.select(server.id)}
                />
              </ContextMenu.Trigger>
              <ContextMenu.Portal>
                <ContextMenu.Positioner className="isolate z-50 outline-none">
                  <ContextMenu.Popup className={menuPanel} aria-label={server.name}>
                    <DropdownMenuItem disabled={state.reading} onClick={() => onExport(server)}>
                      Export for Another Machine…
                    </DropdownMenuItem>
                    <DropdownMenuItem
                      disabled={!hosting.content(server.id).length}
                      onClick={() => onDownload(server)}
                    >
                      Download Its Files
                    </DropdownMenuItem>
                    <DropdownMenuSeparator />
                    <DropdownMenuItem
                      disabled={state.reading || state.copying}
                      onClick={() => hosting.duplicate(server.id)}
                    >
                      Duplicate
                    </DropdownMenuItem>
                    <DropdownMenuItem disabled={busy || state.copying} onClick={() => onDelete(server)}>
                      Delete Server…
                    </DropdownMenuItem>
                  </ContextMenu.Popup>
                </ContextMenu.Positioner>
              </ContextMenu.Portal>
            </ContextMenu.Root>
          )
        })}
      </div>
      <p className="t-help m-0 px-2">
        A running server lives in this tab. It ends when you close the tab, and when this computer goes to
        sleep.
      </p>
    </section>
  )
}

function ListRow({
  name,
  detail,
  icon: Icon,
  tone,
  chosen,
  onChoose,
}: {
  name: string
  detail: string
  icon: LucideIcon
  tone: string
  chosen: boolean
  onChoose: () => void
}) {
  return (
    <button
      type="button"
      aria-current={chosen || undefined}
      onClick={onChoose}
      className="flex w-full cursor-default items-center gap-3 rounded-banner border border-transparent px-2.5 py-2.25 text-start text-foreground outline-none hover:row-tones hover:bg-hover focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-ring/75 aria-[current=true]:border-selection-stroke aria-[current=true]:bg-selection aria-[current=true]:row-tones"
    >
      <Icon aria-hidden className={cn("size-4 shrink-0", tone)} />
      <span className="flex min-w-0 flex-1 flex-col gap-0.75">
        <span className="truncate text-sm font-semibold">{name}</span>
        <span className="t-help truncate">{detail}</span>
      </span>
    </button>
  )
}
