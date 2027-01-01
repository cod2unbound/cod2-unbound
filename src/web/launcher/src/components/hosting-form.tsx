import { cn } from "cn"
import { CheckIcon, ChevronDownIcon, TriangleAlertIcon } from "lucide-react"
import { useEffect, useId, useState } from "react"
import type { ReactNode } from "react"

import { Choice } from "@/components/choice"
import { fieldInput, switchLook } from "@/components/controls"
import { PlayerDownloads } from "@/components/hosting-files"
import { Rotation } from "@/components/hosting-maps"
import { Problem, WideRow } from "@/components/hosting-rows"
import type { SettingsProps } from "@/components/hosting-rows"
import { Banner, Group, Row, Section, Status } from "@/components/parts"
import { SecretInput } from "@/components/secret-input"
import { Button, buttonVariants } from "@/components/ui/button"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuGroup,
  DropdownMenuItem,
  DropdownMenuLabel,
  DropdownMenuRadioGroup,
  DropdownMenuRadioItem,
  DropdownMenuSeparator,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import { Input } from "@/components/ui/input"
import { Progress } from "@/components/ui/progress"
import { Switch } from "@/components/ui/switch"
import {
  activeMod,
  contentSummary,
  fileSize,
  hostedFileTitle,
  modDetail,
  modNamed,
  modsOf,
  serverGameTypes,
} from "@/core/hosted-content"
import type { HostedReach, HostedServer } from "@/core/hosted-server"
import { gameTypes, matchModes, tidyName } from "@/core/hosted-server"
import { saveFile } from "@/lib/save-file"
import { serverEndTitle, serverStartTitle, serverStartWords } from "@/lib/server-start.ts"
import { hostStart, nameLength, passwordFits, passwordLength, playerCounts } from "@/lib/hosting"
import type { Hosting } from "@/lib/hosting"
import { useStore } from "@/lib/use-store"

interface Option {
  id: string
  title: string
}

/* A pop-up button: the chosen value, and the choices in a menu under it. */
function PopUp({
  label,
  value,
  title,
  options,
  onChoose,
  disabled = false,
  describedBy,
  children,
}: {
  label: string
  value: string
  title?: string
  options: ReadonlyArray<Option>
  onChoose: (id: string) => void
  disabled?: boolean
  describedBy?: string
  children?: ReactNode
}) {
  const chosen = title ?? options.find((option) => option.id === value)?.title ?? value
  return (
    <DropdownMenu>
      <DropdownMenuTrigger
        disabled={disabled}
        aria-label={`${label}, ${chosen}`}
        aria-describedby={describedBy}
        className={cn(buttonVariants(), "min-w-0 shrink gap-2 pe-2.5 font-normal")}
      >
        <span className="truncate">{chosen}</span>
        <ChevronDownIcon aria-hidden className="size-3 text-muted-foreground" />
      </DropdownMenuTrigger>
      <DropdownMenuContent align="end">
        <DropdownMenuRadioGroup value={value} onValueChange={(next) => onChoose(String(next))}>
          {options.map((option) => (
            <DropdownMenuRadioItem key={option.id} value={option.id} closeOnClick>
              {option.title}
            </DropdownMenuRadioItem>
          ))}
          {children}
        </DropdownMenuRadioGroup>
      </DropdownMenuContent>
    </DropdownMenu>
  )
}

const reaches: Record<HostedReach, { title: string; detail: string }> = {
  network: {
    title: "Link or Address",
    detail: "Not in the public server list. Anyone who has the address can try to join.",
  },
  listed: { title: "The Internet", detail: "Anyone. The server is in the public server list." },
}
const passwordRule =
  "Passwords can’t contain spaces, quotation marks, semicolons, backslashes or letters outside plain English."

/* Why the last start didn't work, or how the server ended. */
const failures = {
  busy: [
    "The server couldn’t start: all places for servers in a browser are taken.",
    "Try again in a few minutes. Nothing was changed.",
  ],
  limit: [
    "The server couldn’t start: too many are already open from your connection.",
    "Stop one of them first. Everyone who shares your internet connection counts.",
  ],
  offline: [
    "The server couldn’t start: CoD2 Unbound didn’t answer.",
    "Check your internet connection, then try again.",
  ],
  error: [serverEndTitle + ".", "Its log says why. The players were disconnected."],
} as const

/* The settings of the server in front. A new one is kept when it starts; a saved one with every change. */
export function HostingForm({
  hosting,
  server,
  onDelete,
  onFiles,
}: {
  hosting: Hosting
  server: HostedServer
  onDelete: () => void
  onFiles: () => void
}) {
  const state = useStore(hosting)
  const isNew = state.selection === null
  const phase = hosting.phase(server.id)
  // One that starts in the game leaves this page. One beside it can be edited while it runs.
  const running = !!state.live && (phase.at === "running" || phase.at === "starting")
  const opening = !running && phase.at === "starting"
  const blocker = hosting.blocker(server)
  const other = hosting.running()
  const room = hosting.room(server)
  const update = (patch: Partial<Omit<HostedServer, "id">>) => hosting.update(server.id, patch)
  const hint = running
    ? "Changes apply the next time it starts."
    : {
        edition: "This site can’t start a server for this version of the game.",
        password: "",
        lost: "It needs its password first.",
        mod: "The mod is missing.",
        second: "",
        elsewhere: "",
        game: "The game is running in another tab.",
        room: "It has too many custom files.",
        zpam:
          hosting.zpam(server).at === "getting"
            ? "Start is ready when zPAM is."
            : "Competitive rules need zPAM first.",
        none: hostStart.hint,
      }[blocker ?? "none"]
  return (
    <section
      aria-label={isNew ? "New server" : `${server.name}, ${running ? "running" : "stopped"}`}
      className="@container flex min-h-0 min-w-0 flex-1 flex-col gap-3.5"
    >
      <div className="flex items-center justify-between gap-3">
        <div className="min-w-0">
          <h1 className="m-0 truncate text-dialog leading-display font-bold text-heading">
            {isNew ? "New server" : server.name || "My Server"}
          </h1>
          {/* A narrow page has no room for it beside the buttons. */}
          <span className="t-help hidden @max-4xl:block">{hint}</span>
        </div>
        <div className="flex shrink-0 items-center gap-2.5">
          <span className="t-help max-w-80 truncate @max-4xl:hidden">{hint}</span>
          {running ? (
            <Button variant="prominent" size="md" onClick={() => hosting.edit(null)}>
              Done
            </Button>
          ) : (
            <>
              {isNew ? (
                <Button onClick={() => hosting.cancelDraft()}>Cancel</Button>
              ) : (
                <Button onClick={onDelete}>Delete Server…</Button>
              )}
              <Button
                variant="prominent"
                size="md"
                disabled={!!blocker || state.reading || state.copying || opening}
                onClick={() => void hosting.start()}
              >
                {opening ? "Starting…" : hostStart.label}
              </Button>
            </>
          )}
        </div>
      </div>
      {phase.at === "failed" && (
        <Banner tone="bad" role="alert" icon={<TriangleAlertIcon aria-hidden />} className="items-center">
          <div className="flex items-center gap-3">
            {phase.why === "start" || phase.why === "map" ? (
              <Told
                title={(phase.why === "start" ? serverStartTitle : serverEndTitle) + "."}
                text={serverStartWords(phase)}
              />
            ) : (
              <Told title={failures[phase.why][0]} text={failures[phase.why][1]} />
            )}
            {phase.why === "error" || phase.why === "start" || phase.why === "map" ? (
              <Button
                onClick={() => {
                  void hosting
                    .log(server)
                    .then((log) => {
                      if (log) {
                        saveFile(log)
                      }
                    })
                    .catch(() => hosting.notify("Couldn’t save the server log. Try again."))
                }}
              >
                Download Log
              </Button>
            ) : (
              <Button
                disabled={!!blocker || state.reading || state.copying}
                onClick={() => void hosting.start()}
              >
                Try Again
              </Button>
            )}
          </div>
        </Banner>
      )}
      {phase.at === "reloaded" && (
        <Banner tone="bad" role="alert" icon={<TriangleAlertIcon aria-hidden />} className="items-center">
          <Told
            title="The server ended when this page was reloaded."
            text="The players were disconnected. A new start gives it a new address."
          />
        </Banner>
      )}
      {blocker === "second" && other && (
        <Banner tone="tip" role="status" icon={<TriangleAlertIcon aria-hidden />} className="items-center">
          <Told
            title={`“${other.name}” is running in this tab.`}
            text="A browser runs one server at a time. Stop that one first."
          />
        </Banner>
      )}
      {blocker === "room" && (
        <Banner tone="tip" role="status" icon={<TriangleAlertIcon aria-hidden />} className="items-center">
          <Told
            title="This server has too many custom files for the original 1.3."
            text={`The original game can tell players about ${room.fit} of its ${room.files} files, so nobody could join. Remove ${room.files - room.fit} in Custom files.`}
          />
        </Banner>
      )}
      <div className="-m-1 grid min-h-0 flex-1 content-start gap-5 overflow-y-auto p-1 @2xl:grid-cols-2">
        <div className="flex min-w-0 flex-col gap-3.5">
          <ServerSettings key={server.id} hosting={hosting} server={server} update={update} />
          <PlayerDownloads hosting={hosting} server={server} update={update} />
        </div>
        <div className="@container flex min-w-0 flex-col gap-3.5">
          <MatchSettings hosting={hosting} server={server} update={update} onFiles={onFiles} />
          <Rotation key={server.id} hosting={hosting} server={server} />
        </div>
      </div>
    </section>
  )
}

function Told({ title, text }: { title: string; text: string }) {
  return (
    <span className="min-w-0 flex-1">
      <span className="font-semibold">{title}</span>
      <br />
      <span className="text-muted-foreground">{text}</span>
    </span>
  )
}

function ServerSettings({ hosting, server, update }: SettingsProps) {
  const state = useStore(hosting)
  const [shown, setShown] = useState(false)
  const id = useId()
  const lost = state.lost.includes(server.id)
  const joinFits = passwordFits(server.joinPassword),
    adminFits = passwordFits(server.adminPassword)
  const reach = reaches[server.reach]
  return (
    <Section heading="h2" title="Server">
      <Group>
        <WideRow title="Name" detail="What players see in the server list." detailId={id + "name"}>
          <Input
            className={cn(fieldInput, "w-50")}
            value={server.name}
            maxLength={nameLength}
            onChange={(event) => update({ name: event.target.value })}
            onBlur={() => hosting.finishName(server.id)}
            aria-label="Server name"
            aria-describedby={id + "name"}
            autoComplete="off"
            spellCheck={false}
          />
        </WideRow>
        <WideRow
          title="Game version"
          detailId={id + "engine"}
          detail={
            server.engine === "cod2x"
              ? "Anyone with CoD2x can join, on Mac, Windows, Linux or in a browser."
              : "Anyone with the original 1.3 can join, on Mac, Windows or in a browser."
          }
        >
          <Choice
            aria-label="Game version"
            aria-describedby={id + "engine"}
            options={[
              { value: "cod2x", label: "CoD2x", disabled: !hosting.games.includes("cod2x") },
              { value: "original", label: "Original 1.3", disabled: !hosting.games.includes("original") },
            ]}
            value={server.engine}
            onValueChange={(engine) => update({ engine })}
          />
        </WideRow>
        <WideRow title="Who can join" detail={reach.detail} detailId={id + "reach"}>
          <PopUp
            label="Who can join"
            describedBy={id + "reach"}
            value={server.reach}
            options={[
              { id: "network", title: reaches.network.title },
              { id: "listed", title: reaches.listed.title },
            ]}
            onChoose={(next) => update({ reach: next === "listed" ? "listed" : "network" })}
          />
        </WideRow>
        <Row title="Players">
          <PopUp
            label="Players"
            value={String(server.players)}
            options={playerCounts.map((count) => ({ id: String(count), title: String(count) }))}
            onChoose={(next) => update({ players: Number(next) })}
          />
        </Row>
        <WideRow
          title="Password to join"
          detailId={id + "join"}
          detail={
            lost ? (
              <Problem>
                This browser no longer has this server’s password. Type it again, or{" "}
                <Button
                  variant="quiet"
                  size="sm"
                  className="h-auto px-0"
                  onClick={() => update({ joinPassword: "" })}
                >
                  open the server to everyone
                </Button>
                .
              </Problem>
            ) : joinFits ? (
              "Leave empty for an open server."
            ) : (
              <Problem>{passwordRule}</Problem>
            )
          }
        >
          <SecretInput
            className={cn(fieldInput, "w-45", (lost || !joinFits) && "border-negative")}
            value={server.joinPassword}
            placeholder="None"
            maxLength={passwordLength}
            disabled={state.reading}
            onChange={(event) => update({ joinPassword: event.target.value })}
            aria-label="Password to join"
            aria-invalid={lost || !joinFits || undefined}
            aria-describedby={id + "join"}
          />
        </WideRow>
        <WideRow
          title="Admin password"
          detailId={id + "admin"}
          detail={
            adminFits ? (
              "For the files you export. A server in this tab is controlled only from this page."
            ) : (
              <Problem>{passwordRule}</Problem>
            )
          }
        >
          <span className="flex items-center gap-2">
            <SecretInput
              shown={shown}
              className={cn(fieldInput, "w-30 font-mono", shown && "w-45", !adminFits && "border-negative")}
              value={server.adminPassword}
              maxLength={passwordLength}
              disabled={state.reading}
              onChange={(event) => update({ adminPassword: event.target.value })}
              aria-label="Admin password"
              aria-invalid={!adminFits || undefined}
              aria-describedby={id + "admin"}
            />
            <Button
              size="sm"
              aria-label={shown ? "Hide the admin password" : "Show the admin password"}
              onClick={() => setShown(!shown)}
            >
              {shown ? "Hide" : "Show"}
            </Button>
          </span>
        </WideRow>
      </Group>
    </Section>
  )
}

function MatchSettings({ hosting, server, update, onFiles }: SettingsProps & { onFiles: () => void }) {
  const state = useStore(hosting)
  const id = useId()
  const content = hosting.content(server.id)
  const zpam = server.rules === "zpam"
  const kept = hosting.zpam(server)
  const mod = activeMod(server, content)
  const missing = !zpam && server.mod !== "" && modNamed(content, server.mod) === null
  const types = serverGameTypes(server, content)
  return (
    <Section heading="h2" title="Match">
      <Group>
        <WideRow
          title="Rules"
          detailId={id + "rules"}
          detail={
            zpam
              ? "Match rules, ready-up and strict settings for every player."
              : "The game’s own rules, for casual play."
          }
        >
          <Choice
            aria-label="Rules"
            aria-describedby={id + "rules"}
            options={[
              { value: "public", label: "Public" },
              { value: "zpam", label: "Competitive · zPAM" },
            ]}
            value={server.rules}
            onValueChange={(rules) => update({ rules })}
          />
        </WideRow>
        <WideRow title="Custom files" detail="Maps and mods for this server only.">
          <span className="flex items-center gap-2.5">
            <span className="text-control text-muted-foreground tabular-nums">{contentSummary(content)}</span>
            <Button size="sm" aria-haspopup="dialog" disabled={state.reading} onClick={onFiles}>
              {content.length ? "Edit…" : "Add…"}
            </Button>
          </span>
        </WideRow>
        <WideRow
          title="Mod"
          dimmed={zpam}
          detailId={id + "mod"}
          detail={
            missing ? (
              <Problem>
                {tidyName(server.mod)} isn’t in this browser any more. Add it again in Custom files, or choose
                None.
              </Problem>
            ) : (
              modDetail(server, content)
            )
          }
        >
          <PopUp
            label="Mod"
            describedBy={id + "mod"}
            disabled={zpam}
            value={server.mod}
            title={
              zpam
                ? kept.at === "ready"
                  ? `zPAM ${kept.version}`
                  : "zPAM"
                : server.mod === ""
                  ? "None"
                  : mod
                    ? hostedFileTitle(mod)
                    : tidyName(server.mod)
            }
            options={[
              { id: "", title: "None" },
              ...modsOf(content).map((file) => ({ id: file.name, title: hostedFileTitle(file) })),
            ]}
            onChoose={(next) => hosting.chooseMod(next)}
          >
            <DropdownMenuSeparator />
            <DropdownMenuItem className="ps-7.5" disabled={state.reading} onClick={onFiles}>
              Add Maps or Mods…
            </DropdownMenuItem>
          </PopUp>
        </WideRow>
        {zpam ? (
          <ZpamRows hosting={hosting} server={server} update={update} />
        ) : (
          <>
            <Row title="Game type">
              <PopUp
                label="Game type"
                value={server.gameType}
                title={types.find((type) => type.id === server.gameType)?.title}
                options={gameTypes}
                onChoose={(gameType) => update({ gameType })}
              >
                {mod && types.length > gameTypes.length && (
                  <>
                    <DropdownMenuSeparator />
                    <DropdownMenuGroup>
                      <DropdownMenuLabel>From {hostedFileTitle(mod)}</DropdownMenuLabel>
                      {types.slice(gameTypes.length).map((type) => (
                        <DropdownMenuRadioItem key={type.id} value={type.id} closeOnClick>
                          {type.title}
                        </DropdownMenuRadioItem>
                      ))}
                    </DropdownMenuGroup>
                  </>
                )}
              </PopUp>
            </Row>
            <Row title="Friendly fire">
              <Switch
                className={switchLook}
                aria-label="Friendly fire"
                checked={server.friendlyFire}
                onCheckedChange={(friendlyFire) => update({ friendlyFire })}
              />
            </Row>
          </>
        )}
      </Group>
    </Section>
  )
}

/* zPAM for a server with competitive rules: get it, wait for it, then its own settings. */
function ZpamRows({ hosting, server, update }: SettingsProps) {
  useStore(hosting)
  const zpam = hosting.zpam(server)
  const { engine } = server
  useEffect(() => void hosting.lookUpZpam({ engine }), [hosting, engine])
  if (zpam.at === "missing") {
    const size = zpam.bytes
      ? `${fileSize(zpam.bytes)} with its map pack, from`
      : "It comes with its map pack from"
    return (
      <WideRow
        title="zPAM isn’t in this browser yet"
        detail={
          zpam.problem ? (
            <Problem>{zpam.problem}</Problem>
          ) : (
            `The match mod competitive servers run, made by the author of CoD2x. ${size} its project’s releases on GitHub. Checked after download and kept in this browser; your game files are not touched.`
          )
        }
      >
        <Button variant="prominent" onClick={() => void hosting.getZpam(server)}>
          {zpam.problem ? "Try Again" : ["Get zPAM", zpam.version].filter(Boolean).join(" ")}
        </Button>
      </WideRow>
    )
  }
  if (zpam.at === "getting") {
    const [, unit = ""] = fileSize(zpam.bytes).split(" "),
      received = fileSize(zpam.received)
    return (
      <WideRow
        title={`Getting zPAM ${zpam.version}…`}
        detail={`${received.endsWith(" " + unit) ? received.slice(0, -unit.length - 1) : received} of ${fileSize(zpam.bytes)}`}
      >
        <Progress
          className="w-45"
          value={Math.min(100, (zpam.received / Math.max(1, zpam.bytes)) * 100)}
          aria-label="Downloading zPAM"
        />
        <Button size="sm" onClick={() => hosting.cancelZpam()}>
          Cancel
        </Button>
      </WideRow>
    )
  }
  return (
    <>
      <WideRow
        title={`zPAM ${zpam.version}`}
        detail={
          zpam.problem ? (
            <Problem>{zpam.problem}</Problem>
          ) : zpam.newer ? (
            `In this browser. Version ${zpam.newer} is out.`
          ) : (
            "In this browser. When there is a newer version, this row offers it."
          )
        }
      >
        {zpam.newer ? (
          <Button onClick={() => void hosting.getZpam(server)}>Get zPAM {zpam.newer}</Button>
        ) : (
          <Status icon={<CheckIcon aria-hidden />}>Ready</Status>
        )}
      </WideRow>
      <WideRow title="Match mode" detail="zPAM’s own name for the format.">
        <PopUp
          label="Match mode"
          value={server.matchMode}
          options={matchModes}
          onChoose={(matchMode) => update({ matchMode })}
        />
      </WideRow>
      <WideRow
        title="Players get maps from"
        detail="zPAM’s map pack is fetched by each player’s game from this address."
      >
        <span className="truncate text-control text-muted-foreground">cod2x.me · zPAM’s default</span>
      </WideRow>
    </>
  )
}
