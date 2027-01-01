import { lookup } from "@/core/lookup.ts"
import { isNode } from "@/lib/targets.ts"
import { cn } from "cn"
import {
  BugIcon,
  CalendarClockIcon,
  CircleCheckIcon,
  FileTextIcon,
  FolderIcon,
  KeyRoundIcon,
  KeyboardIcon,
  LinkIcon,
  LockIcon,
  RadioIcon,
  ShieldIcon,
  Trash2Icon,
  TriangleAlertIcon,
  UserIcon,
  UsersIcon,
} from "lucide-react"
import { useEffect, useRef, useState } from "react"
import type { ComponentProps, DragEvent as ReactDragEvent, ReactNode } from "react"

import { FolderWord } from "@/components/folder-word"
import { Banner, GameName, Group, HeroScene, KeyLooksRight, Mark, Row, Status } from "@/components/parts"
import { Button, buttonVariants } from "@/components/ui/button"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuItem,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import { Input } from "@/components/ui/input"
import { capsuleInput } from "@/components/controls"
import { Progress } from "@/components/ui/progress"
import { clearsAfterWeek, fullScreenNote } from "@/lib/browser-notes.ts"
import { newestArchive, refusedRow, refusedTitle } from "@/lib/game-archives.ts"
import type { FolderFaults } from "@/lib/game-archives.ts"
import { bytes } from "@/lib/game-data.ts"
import { keyDecided, keyLooksRight } from "@/lib/key-words.ts"
import { groupKey, maskKey, normalizeKey, validKey } from "@/lib/key.ts"
import { colourRuns } from "@/lib/names"
import type { Launcher } from "@/app-state"
import { QuestionRows, questionWords, SeeWhatsSent } from "@/components/questions"
import { Badge } from "@/components/ui/badge"
import { canDropFolder, droppedFolder } from "@/lib/dropped-folder.ts"
import { loadPart } from "@/lib/load-part.ts"
import { measureRoom, roomNeeded, stepNames } from "@/lib/setup.ts"
import type { OwnConfig, ProfileOffer, Setup } from "@/lib/setup.ts"
import { features } from "@/lib/features.ts"
import { filesStage, readyWords } from "@/lib/setup-files.ts"
import { timeLeft } from "@/lib/time-left.ts"
import { SteamDone, SteamOffer, SteamScreen, steamHeads } from "@/components/setup-steam"
import { useStore } from "@/lib/use-store"

type SetupHeadings = Record<string, [string, string]>

const heads = {
  checking: ["Your game files", "Looking for files that this browser already has."],
  add: [
    "Add your game files",
    "Choose the Call of Duty 2 folder from your own copy. CoD2 Unbound copies what the game needs into this browser.",
  ],
  copying: [
    "Copying your game files",
    "From your folder into this browser’s storage on this computer. Nothing is uploaded.",
  ],
  dataFull: [
    "Not enough room for the game",
    "The files are copied into this browser’s storage on this computer.",
  ],
  ...(features.steamDownload && steamHeads),
  key: [
    "Enter your CD key",
    "The 20-character key that came with your game. It unlocks multiplayer on official and CoD2x servers.",
  ],
  yours: [
    "Make it yours",
    "Your own config if you have one, and the name other players see. Skip this and you start with the game’s defaults.",
  ],
  crash: [
    "Send crash reports?",
    "If the game crashes, CoD2 Unbound can send this project a report of what went wrong. It is how problems in browsers like yours get found and fixed. The choice is yours.",
  ],
  usage: [
    "Send usage data?",
    "CoD2 Unbound can send the project a record of how this page is used: which pages and features, never who you are. It shows what to fix first, and lets Player Setups show the setups players use most. The choice is yours.",
  ],
  ready: ["You’re ready to play", "Everything the game needs is in place."],
  cant: [
    "This browser can’t run the game",
    "CoD2 Unbound in the browser needs a current desktop browser, with a keyboard and a mouse.",
  ],
} satisfies SetupHeadings

/* The full-page backdrop setup and the browser notice share: the hero picture under a soft vignette. */
export function SetupBackdrop({ light }: { light: boolean }) {
  return (
    <div aria-hidden className="pointer-events-none fixed inset-0">
      <div className="absolute inset-0 bg-background dark:setup-dusk" />
      <div className="absolute inset-x-0 inset-bs-42.5 h-155 overflow-hidden">
        <HeroScene tone={light ? "day" : "dusk"} className="absolute inset-0" />
        {light && <div className="absolute inset-0 setup-day" />}
      </div>
      <div className="absolute inset-0 setup-vignette" />
    </div>
  )
}

function Head({
  eyebrow,
  view,
  refused = null,
  ready = null,
  keeps = false,
}: {
  eyebrow: string
  view: string
  refused?: FolderFaults | null
  ready?: { title: string; detail: string } | null
  /** Files from an earlier choice are still there. */
  keeps?: boolean
}) {
  const [title, sub] = refused
    ? [
        refusedTitle(refused),
        keeps
          ? "Nothing was copied. The game files you already have stay as they are."
          : "Nothing was copied. Choose again.",
      ]
    : ready
      ? [ready.title, ready.detail]
      : (lookup(heads, view) ?? heads.cant)
  return (
    <>
      <span className="eyebrow">{eyebrow}</span>
      <h1
        id="setup-title"
        tabIndex={-1}
        className="m-0 text-center text-page font-bold tracking-page text-on-art outline-none"
      >
        {title}
      </h1>
      <p className="m-0 max-w-140 text-center text-intro leading-copy text-on-art/82">{sub}</p>
    </>
  )
}

const panel = "glass mbs-3.5 flex w-165 max-w-dialog flex-col gap-3 rounded-sidebar p-4"

/* First visit: up to seven steps, one bar at the bottom with Back, the step dots, and the step's actions. */
/* A join link opened before setup: setup says so first, and its last step offers to join that server. */
function LinkBanner({ children, className }: { children: ReactNode; className?: string }) {
  return (
    <Banner
      tone="tip"
      role="status"
      icon={<LinkIcon aria-hidden className="size-4" />}
      className={cn("w-165 max-w-full items-center", className)}
    >
      {children}
    </Banner>
  )
}

export function SetupPage({
  launcher,
  light,
  link = null,
}: {
  launcher: Launcher
  light: boolean
  link?: string | null
}) {
  const { setup } = launcher
  const state = useStore(setup)
  const folderInput = useRef<HTMLInputElement>(null)
  const configInput = useRef<HTMLInputElement>(null)
  const keyInput = useRef<HTMLInputElement>(null)
  const { steps } = state
  const group = steps[state.step] ?? "welcome"
  const view: string = group === "data" ? filesStage(state) : state.view
  const steamStage = group === "data" ? (state.steam?.stage ?? null) : null
  const ready = (view === "done" || view === "doneSteam") && state.files ? readyWords(state.files) : null
  // Each screen of the files step has a heading of its own, and the button pressed before is gone. The heading takes the
  // focus, so a screen reader hears once that the copy began, or that the files are ready.
  useEffect(() => {
    const heading = document.getElementById("setup-title")
    heading?.focus({ preventScroll: true })
    if (group === "key") {
      keyInput.current?.focus()
    }
  }, [state.step, group, view])
  const pick = () => {
    if (Cod2Fs.hasFsAccess()) {
      void setup.selectFolder(async () => ({ handle: await Cod2Fs.pickDirectory() }))
    } else {
      folderInput.current?.click()
    }
  }
  const drop = {
    onDragOver: (event: ReactDragEvent) => event.preventDefault(),
    onDrop: (event: ReactDragEvent) => {
      event.preventDefault()
      // Asked for at once, while the browser still knows what was dropped.
      void setup.selectFolder(() => droppedFolder(event.dataTransfer.items[0]))
    },
  }
  const chooseConfig = () => configInput.current?.click()
  const key = normalizeKey(state.key)
  const keyOk = key.length === 20 && validKey(key)
  const blocked =
    (steamStage !== null
      ? steamStage !== "offer" || !!state.steam?.busy || !!state.steam?.short
      : group === "data" && !state.ready) ||
    state.busy ||
    state.own?.phase === "reading" ||
    (group === "key" && !keyOk && !(state.keyStored && !state.replacing))
  const keepFiles =
    group === "data" && !steamStage && state.ready && (state.missing || state.short || state.problem)
  const primary =
    group === "welcome"
      ? "Get Started"
      : group === "ready"
        ? link
          ? "Join Server"
          : "Open CoD2 Unbound"
        : group === "crash" || group === "usage"
          ? questionWords[group].yes
          : keepFiles
            ? "Keep Current Files"
            : "Continue"
  const alt =
    (group === "key" && !keyOk && !(state.keyStored && !state.replacing)) ||
    (group === "yours" && !state.own && !state.name.trim())
      ? "Skip for Now"
      : view === "copying"
        ? "Cancel"
        : steamStage === "downloading"
          ? "Stop"
          : group === "crash" || group === "usage"
            ? questionWords[group].no
            : group === "ready"
              ? link
                ? "Not Now"
                : "Find a Server"
              : ""
  const index = state.step
  return (
    <div
      role="dialog"
      aria-modal="true"
      aria-labelledby="setup-title"
      className="fixed inset-0 z-30 flex flex-col"
      onKeyDown={(event) => {
        // A sheet over Setup is not inside it on the page, but its keys still come by.
        if (
          event.key === "Escape" &&
          !state.busy &&
          isNode(event.target) &&
          event.currentTarget.contains(event.target)
        ) {
          setup.cancel()
        }
      }}
    >
      <SetupBackdrop light={light} />
      <div
        key={group}
        className={cn(
          "relative flex min-h-0 flex-1 flex-col items-center gap-3 overflow-y-auto px-4 *:shrink-0",
          group === "welcome"
            ? "justify-center-safe"
            : view === "dataFull"
              ? "pbe-1 before:grow before:max-h-29"
              : group === "key" || view === "add" || view === "checking" || steamStage === "offer"
                ? "setup-form-start pbe-3"
                : "pbs-32 pbe-3"
        )}
      >
        {group === "welcome" ? (
          <>
            <Mark size={124} />
            <span className="eyebrow pbs-3.5">Reporting for duty</span>
            <h1
              id="setup-title"
              tabIndex={-1}
              className="m-0 text-center text-display font-bold tracking-page text-on-art outline-none"
            >
              Welcome to CoD2 Unbound
            </h1>
            <p className="m-0 max-w-140 text-center text-intro leading-copy text-on-art/82">
              Call of Duty 2, running in your browser. Setup takes about two minutes and uses your own copy of
              the game.
            </p>
            {link && (
              <LinkBanner className="mbs-1.5">
                <span className="flex-1">
                  <span className="font-semibold">
                    You opened a link to join <span className="font-mono">{link}</span>.
                  </span>
                  <br />
                  <span className="text-muted-foreground">
                    Set up first. When you’re done, the last step joins that server.
                  </span>
                </span>
              </LinkBanner>
            )}
            <div className={cn(panel, "p-1.5")}>
              <Group inGlass>
                <Row
                  tight
                  icon={<FolderIcon aria-hidden />}
                  strong
                  title="Your Call of Duty 2 files"
                  detail={
                    state.filesHere
                      ? "Already in this browser. They aren’t copied again."
                      : `From a folder on this computer${state.steam?.offered ? ", or from Steam" : ""}. About 3.7 GB, kept in this browser.`
                  }
                />
                <Row
                  tight
                  icon={<KeyRoundIcon aria-hidden />}
                  strong
                  title="Your CD key"
                  detail="For multiplayer servers. Kept encrypted in this browser."
                />
                <Row
                  tight
                  icon={<KeyboardIcon aria-hidden />}
                  strong
                  title={launcher.touch ? "Touch controls" : "A keyboard and a mouse"}
                  detail={
                    launcher.touch
                      ? "Turn your device sideways. Drag to move and look around."
                      : "The game plays as it does on a PC."
                  }
                />
              </Group>
            </div>
            <span className="flex items-center gap-2 pbs-1.5 text-xs text-muted-foreground">
              <LockIcon aria-hidden className="size-3.25" />
              Your game files and your key stay on this computer during setup.
            </span>
          </>
        ) : (
          <Head
            key={view}
            eyebrow={stepNames[group]}
            view={view}
            refused={state.missing}
            ready={ready}
            keeps={!!state.ready}
          />
        )}

        {group === "data" && (
          <input
            ref={folderInput}
            type="file"
            hidden
            aria-hidden
            tabIndex={-1}
            {...{ webkitdirectory: "" }}
            multiple
            onChange={(event) => {
              const input = event.currentTarget
              const files = input.files
              if (!files?.length) {
                return
              }
              // Clearing a directory input also empties its live FileList.
              void setup
                .selectFolder(async () => ({ files }))
                .finally(() => {
                  input.value = ""
                })
            }}
          />
        )}

        {view === "checking" && (
          <div className={panel}>
            <div className="flex flex-col items-center gap-2.5 rounded-crate border border-input bg-muted px-5 py-7">
              <FolderIcon aria-hidden className="size-8.5 text-brand" strokeWidth={1.2} />
              <span className="t-help">{state.status}</span>
            </div>
          </div>
        )}

        {ready && view === "doneSteam" && features.steamDownload && setup.steam && state.steam && (
          <div className={panel}>
            <SteamDone words={ready} state={state.steam}>
              {state.steam.signedOut === null && (
                <Button disabled={state.busy} onClick={pick}>
                  Choose Folder…
                </Button>
              )}
            </SteamDone>
            <span role="status" className="t-help ps-2 empty:hidden">
              {state.status}
            </span>
            {state.problem && (
              <span role="alert" className="t-help ps-2 text-negative">
                {state.problem}
              </span>
            )}
          </div>
        )}

        {steamStage && features.steamDownload && setup.steam && state.steam && (
          <div className={panel}>
            <SteamScreen steam={setup.steam} state={state.steam} />
          </div>
        )}

        {ready && view === "done" && (
          <div className={panel}>
            <div
              className="flex flex-col items-center gap-2.5 rounded-crate border border-input bg-muted px-5 py-7"
              {...drop}
            >
              <CircleCheckIcon aria-hidden className="size-8.5 text-positive" strokeWidth={1.2} />
              <span className="text-intro font-semibold">{ready.card}</span>
              <span className="t-help text-center">{ready.note}</span>
              <span role="status" className="t-help text-center empty:hidden">
                {state.status}
              </span>
              {state.problem && (
                <span role="alert" className="t-help text-center text-negative">
                  {state.problem}
                </span>
              )}
              {!state.hosted && (
                <>
                  <Button className="mbs-1.5" disabled={state.busy} onClick={pick}>
                    Choose Another Folder…
                  </Button>
                  <FolderWord className="text-center" />
                </>
              )}
            </div>
          </div>
        )}

        {view === "add" && (
          <div className={panel}>
            <div
              className="flex flex-col items-center gap-2.5 rounded-crate border border-dashed border-input bg-muted px-5 py-7"
              {...drop}
            >
              <FolderIcon aria-hidden className="size-8.5 text-brand" strokeWidth={1.2} />
              <span className="text-intro font-semibold">
                {canDropFolder()
                  ? "Drag your Call of Duty 2 folder here"
                  : "Choose your Call of Duty 2 folder"}
              </span>
              <span role="status" className="t-help text-center">
                {state.status || "It’s the folder that contains “main”. A Windows or a Mac copy both work."}
              </span>
              {state.problem && (
                <span role="alert" className="t-help text-center text-negative">
                  {state.problem}
                </span>
              )}
              <Button size="md" className="mbs-1.5" disabled={state.busy} onClick={pick}>
                Choose Folder…
              </Button>
              <FolderWord className="text-center" />
            </div>
            <Group inGlass>
              {[
                ["Where they go", "Into this browser’s storage on this computer. Nothing is uploaded."],
                ["Room needed", roomNeeded(state.room)],
                [
                  "Once per browser",
                  "Another browser, another profile or a private window starts setup again.",
                ],
              ].map(([k, v]) => (
                <div key={k} className="flex min-h-11 items-center gap-3.5 px-4 py-2.25">
                  <span className="w-37.5 shrink-0 text-sm font-semibold">{k}</span>
                  <span className="flex-1 text-control text-tertiary">{v}</span>
                </div>
              ))}
            </Group>
            {features.steamDownload && setup.steam && state.steam?.offered && (
              <SteamOffer steam={setup.steam} state={state.steam} disabled={state.busy} />
            )}
            <span className="self-center text-control text-muted-foreground">
              {state.steam?.offered
                ? "Not sure which folder it is?"
                : "Install Call of Duty 2 with Steam on a PC, then choose the game folder."}{" "}
              <a href="https://cod2unbound.com/guides" target="_blank" rel="noopener noreferrer">
                Game files guide
              </a>
            </span>
          </div>
        )}

        {view === "copying" && state.progress && (
          <div className={panel}>
            <Group inGlass>
              <div className="flex flex-col gap-2.5 px-5 py-4">
                <div className="flex items-center justify-between gap-3">
                  <span className="text-sm font-semibold">
                    {bytes(state.progress.done)} of {bytes(state.progress.total)}
                    {state.progress.left !== null && ` · ${timeLeft(state.progress.left)}`}
                  </span>
                  <span className="t-help truncate font-mono">{state.progress.file}</span>
                </div>
                <Progress
                  value={Math.round((100 * state.progress.done) / state.progress.total)}
                  aria-label={`Copying, ${bytes(state.progress.done)} of ${bytes(state.progress.total)}`}
                />
              </div>
            </Group>
            <Banner tone="tip" icon={<ShieldIcon aria-hidden />}>
              Your browser may ask whether this site can keep its files. Allow it, so the game is not cleared
              when this computer runs low on space.
            </Banner>
            <span className="t-help ps-2">Keep this tab open. Other tabs are fine to use meanwhile.</span>
          </div>
        )}

        {view === "dataError" && state.missing && (
          <div className={panel}>
            <Group inGlass>
              <Row tight icon={<FolderIcon aria-hidden className="text-negative" />}>
                <div className="flex min-w-0 flex-1 flex-col gap-0.75">
                  <span className="font-mono text-sm font-bold">{state.missing.folder}</span>
                  <span className="t-help">{refusedRow(state.missing)}</span>
                </div>
                <Button disabled={state.busy} onClick={pick}>
                  Choose Folder…
                </Button>
              </Row>
            </Group>
            <FolderWord className="ps-2" />
            <Banner tone="bad" icon={<TriangleAlertIcon aria-hidden />} role="alert">
              <FolderAdvice faults={state.missing} />
            </Banner>
          </div>
        )}

        {view === "dataFull" && state.short && (
          <div className={panel}>
            <Group inGlass>
              <Row tight title="The game needs">
                <span className="text-subhead font-panel text-heading tabular-nums">
                  {state.short.need ? bytes(state.short.need) : "About 3.7 GB"}
                </span>
              </Row>
              {state.short.room > 0 && (
                <Row
                  tight
                  title="This browser allows this site"
                  detail="Every browser limits what one site can keep."
                >
                  <span className="text-subhead font-panel text-negative tabular-nums">
                    {bytes(state.short.room)}
                  </span>
                </Row>
              )}
            </Group>
            <Banner tone="bad" icon={<TriangleAlertIcon aria-hidden />} role="alert">
              {state.short.room > 0
                ? "Nothing was copied. Try again, and if this browser asks whether this site can keep its files, allow it: it may then give more room. Another browser may too."
                : "This computer ran out of free space, so nothing of the copy was kept. Free some space, then try again. Your own folder is unchanged."}
            </Banner>
            <div className="flex items-center gap-2">
              <Button size="md" onClick={pick}>
                Try Again
              </Button>
              <a
                className={buttonVariants({ size: "md" })}
                href="https://cod2unbound.com/download"
                target="_blank"
                rel="noopener noreferrer"
              >
                Get the App Instead
              </a>
            </div>
            <FolderWord className="ps-2" />
          </div>
        )}

        {group === "key" &&
          (state.keyStored && !state.replacing ? (
            <div className={panel}>
              <Group inGlass>
                <Row
                  tight
                  icon={<KeyRoundIcon aria-hidden />}
                  strong
                  title="A CD key is already stored in this browser"
                  detail={<span className="font-mono">{maskKey(state.keyStored)}</span>}
                >
                  <Status>{keyLooksRight}</Status>
                  <Button onClick={() => setup.replaceKey()}>Replace…</Button>
                </Row>
              </Group>
              <span className="t-help ps-2">
                Continue keeps this key. You never have to type it again to move on. {keyDecided}
              </span>
            </div>
          ) : (
            <div className={panel}>
              <form
                className="flex items-center gap-2.5"
                onSubmit={(event) => {
                  event.preventDefault()
                  if (!blocked) {
                    void setup.next()
                  }
                }}
              >
                <input
                  ref={keyInput}
                  value={groupKey(state.key)}
                  onChange={(event) => setup.setKey(event.target.value)}
                  placeholder="XXXX XXXX XXXX XXXX XXXX"
                  aria-label="CD key, twenty characters"
                  aria-invalid={state.keyProblem ? true : undefined}
                  autoComplete="off"
                  spellCheck={false}
                  className={cn(
                    "block h-14.5 min-w-0 flex-1 rounded-capsule border bg-muted px-6 font-mono text-dialog font-bold tracking-empty text-heading uppercase outline-none placeholder:text-tertiary focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-2 focus-visible:outline-ring/75",
                    keyOk ? "border-positive" : state.keyProblem ? "border-negative" : "border-input"
                  )}
                />
                <Button
                  type="button"
                  size="md"
                  onClick={() => void setup.pasteKey(() => navigator.clipboard.readText())}
                >
                  Paste
                </Button>
              </form>
              {keyOk ? (
                <KeyLooksRight />
              ) : state.keyProblem ? (
                <span role="alert" className="t-help ps-2 text-negative">
                  {state.keyProblem}
                </span>
              ) : (
                <span className="t-help ps-2">
                  Spaces and dashes are fine. Find it on the manual, the disc sleeve, or in Steam under Manage
                  › CD keys.
                </span>
              )}
              <Group inGlass>
                <Row
                  tight
                  icon={<LockIcon aria-hidden />}
                  strong
                  title="Encrypted in this browser"
                  detail="Locked with a key that only this browser on this computer holds. It is never written into your settings, a link, or a report."
                />
                <Row
                  tight
                  icon={<RadioIcon aria-hidden />}
                  strong
                  title="Sent only when you join a server"
                  detail="To the game’s key check, as the original game does. It passes through the CoD2 Unbound relay on the way, which keeps no copy."
                />
                <Row
                  tight
                  icon={<Trash2Icon aria-hidden />}
                  strong
                  title="Yours to remove"
                  detail="Settings › Privacy has Forget Key. Clearing this site’s data in your browser removes it too."
                />
              </Group>
            </div>
          ))}

        {group === "yours" && (
          <div className={cn(panel, "gap-4")}>
            <div role="radiogroup" aria-label="Your config" className="flex flex-col gap-2">
              <span className="t-sec ps-1.5">Your config</span>
              <div className="flex items-stretch gap-2.5">
                {[
                  {
                    on: !state.own,
                    t: "The game’s defaults",
                    d: "Start as the game ships. Change anything later in Configs.",
                    act: () => setup.useDefaults(),
                  },
                  {
                    on: !!state.own,
                    t: "My own config",
                    d: "A .cfg file, or a player profile from a Windows install. You review it before anything is used.",
                    act: () => {
                      if (!state.own) {
                        chooseConfig()
                      }
                    },
                  },
                ].map((item) => (
                  <Crate
                    key={item.t}
                    on={item.on}
                    title={item.t}
                    detail={item.d}
                    disabled={state.busy}
                    onChoose={item.act}
                  />
                ))}
              </div>
              <input
                ref={configInput}
                type="file"
                accept=".cfg,.txt"
                hidden
                aria-hidden
                tabIndex={-1}
                onChange={(event) => {
                  void setup.readConfig(event.target.files?.[0])
                  event.target.value = ""
                }}
              />
            </div>
            {state.own ? (
              <Own own={state.own} setup={setup} onChoose={chooseConfig} />
            ) : (
              state.profiles.length > 0 && (
                <Profiles
                  profiles={state.profiles}
                  disabled={state.busy}
                  onUse={(id) => void setup.useProfile(id)}
                />
              )
            )}
            <label className="flex flex-col gap-2">
              <span className="t-sec ps-1.5">Name other players see</span>
              <span className="flex items-center gap-3">
                <Input
                  className={cn(capsuleInput, "flex-1")}
                  value={state.name}
                  maxLength={31}
                  autoComplete="off"
                  placeholder="Use game profile"
                  aria-label="In-game name"
                  onChange={(event) => setup.setName(event.target.value)}
                />
                {state.name.trim() && (
                  <span className="t-help whitespace-nowrap">
                    {setup.nameFromConfig ? "From your config. Shows as" : "Shows as"}{" "}
                    <GameName
                      runs={colourRuns(state.name.trim())}
                      className="font-semibold text-foreground"
                    />
                  </span>
                )}
              </span>
            </label>
            <div role="radiogroup" aria-label="How the game opens" className="flex flex-col gap-2">
              <span className="t-sec ps-1.5">How the game opens</span>
              <div className="flex items-stretch gap-2.5">
                {opens.map(({ display, title, detail }) => (
                  <Crate
                    key={display}
                    on={state.display === display}
                    title={title}
                    detail={detail}
                    recommended={display === "fullscreen"}
                    onChoose={() => setup.setDisplay(display)}
                  />
                ))}
              </div>
            </div>
            {state.problem && (
              <span role="alert" className="t-help ps-1.5 text-negative">
                {state.problem}
              </span>
            )}
            <span className="t-help ps-1.5">
              All three can be changed any time: the config in Configs, the name on your player card, how the
              game opens in Settings.
            </span>
          </div>
        )}

        {(group === "crash" || group === "usage") && (
          <div className={panel}>
            <QuestionRows question={group} />
            <div className="flex items-center justify-between gap-3 px-2">
              <span className="t-help">{questionWords[group].later}</span>
              <SeeWhatsSent launcher={launcher} question={group} />
            </div>
          </div>
        )}

        {group === "ready" && state.summary && (
          <>
            <div className={cn(panel, "p-1.5")}>
              <Group inGlass>
                <Row
                  tight
                  icon={<FolderIcon aria-hidden />}
                  strong
                  title="Game files"
                  detail={state.summary.files}
                >
                  {state.summary.filesDone ? (
                    <Status>Complete</Status>
                  ) : (
                    <Status tone="none" icon={false}>
                      At launch
                    </Status>
                  )}
                </Row>
                <Row
                  tight
                  icon={<KeyRoundIcon aria-hidden />}
                  strong
                  title="CD key"
                  detail={
                    state.summary.key
                      ? "Encrypted in this browser"
                      : "Not entered. You’re asked for it when you join a server."
                  }
                >
                  {state.summary.key ? (
                    <Status>{keyLooksRight}</Status>
                  ) : (
                    <Status tone="none" icon={false}>
                      Later
                    </Status>
                  )}
                </Row>
                <Row
                  tight
                  icon={<UserIcon aria-hidden />}
                  strong
                  title={
                    state.summary.name ? <GameName runs={colourRuns(state.summary.name)} /> : "No name yet"
                  }
                  detail={state.summary.config}
                >
                  {state.summary.name ? (
                    <Status>Set</Status>
                  ) : (
                    <Status tone="none" icon={false}>
                      Later
                    </Status>
                  )}
                </Row>
                {state.summary.kept !== "unknown" && (
                  <Row
                    tight
                    icon={<ShieldIcon aria-hidden />}
                    strong
                    title="Kept when space runs low"
                    detail={
                      state.summary.kept === "kept"
                        ? "This browser agreed to keep the files"
                        : "This browser may clear the files when space runs low"
                    }
                  >
                    {state.summary.kept === "kept" ? (
                      <Status>Kept</Status>
                    ) : (
                      <Status tone="warn" icon={false}>
                        Not yet
                      </Status>
                    )}
                  </Row>
                )}
                {clearsAfterWeek(navigator) && (
                  <Row
                    tight
                    icon={<CalendarClockIcon aria-hidden />}
                    strong
                    title="When you stay away for a week"
                    detail="Safari can then remove what this site keeps, your game files and CD key included. Settings › Game Data saves your loadouts as files."
                  />
                )}
                {state.summary.reports !== null && (
                  <Row
                    tight
                    icon={<BugIcon aria-hidden />}
                    strong
                    title="Crash reports"
                    detail={`${state.summary.reports ? "Sent to the project if the game crashes" : "Not sent"} · Change in Settings › Privacy`}
                  >
                    {state.summary.reports ? (
                      <Status>On</Status>
                    ) : (
                      <Status tone="none" icon={false}>
                        Off
                      </Status>
                    )}
                  </Row>
                )}
              </Group>
            </div>
            {link && (
              <LinkBanner>
                <span className="flex-1">
                  <span className="font-semibold">
                    Next, the server from your link: <span className="font-mono">{link}</span>
                  </span>
                  <br />
                  <span className="text-muted-foreground">
                    Join Server checks that it answers, then the game opens and joins it.
                  </span>
                </span>
              </LinkBanner>
            )}
            <span className="pbs-1.5 text-xs text-muted-foreground">
              Run setup again any time from Settings › Game Data.
            </span>
          </>
        )}

        {state.problem && group !== "yours" && group !== "data" && (
          <span role="alert" className="t-help text-negative">
            {state.problem}
          </span>
        )}
      </div>

      <div className="glass relative z-10 mbs-1.5 mbe-5.5 flex h-14 w-215 max-w-dialog shrink-0 self-center items-center gap-2 rounded-capsule px-2">
        {index > 0 && view !== "copying" && steamStage !== "downloading" && (
          <Button size="md" disabled={state.busy} onClick={() => setup.back()}>
            Back
          </Button>
        )}
        <div
          role="img"
          aria-label={`Step ${index + 1} of ${steps.length}, ${stepNames[group]}`}
          className="flex gap-1.5 ps-2.5"
        >
          {steps.map((step, dot) => (
            <i
              key={step}
              className={cn(
                "block h-1.25 w-3.5 rounded-detail bg-track",
                dot === index && "w-6.5 bg-brand",
                dot < index && "bg-positive"
              )}
            />
          ))}
        </div>
        <span className="t-help ps-2">
          Step {index + 1} of {steps.length}
        </span>
        <div className="flex-1" />
        {alt && (
          <Button
            size="md"
            disabled={state.busy && view !== "copying"}
            onClick={() => void (link && group === "ready" ? setup.notNow() : setup.skip())}
          >
            {alt}
          </Button>
        )}
        <Button variant="prominent" size="md" disabled={blocked} onClick={() => void setup.next()}>
          {primary}
        </Button>
      </div>
    </div>
  )
}

const opens = [
  { display: "fullscreen", title: "Full Screen", detail: fullScreenNote(navigator) },
  {
    display: "window",
    title: "In This Tab",
    detail: "The game fills this page. The browser’s own bar stays.",
  },
] as const

/** One of two choices side by side. */
function Crate({
  on,
  title,
  detail,
  recommended = false,
  disabled = false,
  onChoose,
}: {
  on: boolean
  title: string
  detail: string
  recommended?: boolean
  disabled?: boolean
  onChoose: () => void
}) {
  return (
    <button
      type="button"
      role="radio"
      aria-checked={on}
      onClick={onChoose}
      disabled={disabled}
      className={cn(
        "flex min-w-0 flex-1 cursor-pointer flex-col gap-1.5 rounded-crate border border-input bg-crate px-4 py-3.5 text-start outline-none focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-ring/75",
        on && "border-selection-stroke bg-selection"
      )}
    >
      <span className="flex items-center justify-between gap-2">
        <span className="text-sm font-semibold whitespace-nowrap text-heading">{title}</span>
        {recommended && <Badge variant="accent">Recommended</Badge>}
      </span>
      <span className="text-caption leading-interface text-muted-foreground">{detail}</span>
    </button>
  )
}

const count = (n: number, noun: string) => `${n} ${noun}${n === 1 ? "" : "s"}`

/** The player's own config: what of it becomes a loadout, or why nothing can. */
function Own({ own, setup, onChoose }: { own: OwnConfig; setup: Setup; onChoose: () => void }) {
  const [review, setReview] = useState<ReactNode>(null)
  if (own.phase === "reading") {
    return (
      <span role="status" className="t-help ps-1.5">
        Reading {own.source}…
      </span>
    )
  }
  if (own.phase === "failed") {
    return (
      <Banner tone="bad" icon={<TriangleAlertIcon aria-hidden />} role="alert">
        <span className="flex items-center gap-3">
          <span className="flex flex-1 flex-col gap-1">
            <span className="font-semibold">Couldn’t read it</span>
            <span className="wrap-anywhere text-muted-foreground">
              {own.problem} You continue with the game’s defaults unless you choose another file.
            </span>
          </span>
          <Button onClick={onChoose}>Choose Another…</Button>
        </span>
      </Banner>
    )
  }
  const parts = [
    own.settings > 0 && count(own.settings, "setting"),
    own.binds > 0 && count(own.binds, "key binding"),
  ].filter(Boolean)
  const open = async () => {
    const [{ SetupReview, SetupImport }, configs] = await Promise.all([
      loadPart(() => import("@/components/setup-import")),
      setup.openConfigs(),
    ])
    if (SetupImport.is(configs)) {
      setReview(<SetupReview own={configs} onClose={() => setReview(null)} />)
    }
  }
  return (
    <>
      <Group inGlass>
        <Row tight icon={<FileTextIcon aria-hidden />}>
          <div className="flex min-w-0 flex-1 flex-col gap-0.75">
            <span className="truncate font-mono text-sm font-bold" title={own.source}>
              {own.source}
            </span>
            <span className="t-help">
              {parts.length === 0
                ? `Review this config to choose what goes into your ${own.into} loadout.`
                : `${parts.join(" and ")} ${own.settings + own.binds === 1 ? "becomes" : "become"} your ${own.into} loadout.`}
            </span>
          </div>
          {parts.length > 0 && <Status circle>Ready</Status>}
        </Row>
      </Group>
      <div className="-mbs-1.5 flex items-center gap-2">
        <span className="t-help me-auto ps-1.5">
          {own.left > 0 && `${count(own.left, "line")} left out. `}Passwords and file paths are never
          imported.
        </span>
        <Button aria-haspopup="dialog" onClick={() => void open()}>
          Review…
        </Button>
        <Button onClick={onChoose}>Choose Another…</Button>
      </div>
      {review}
    </>
  )
}

/** The player profiles of the folder the game files came from. */
function Profiles({
  profiles,
  disabled,
  onUse,
}: {
  profiles: ReadonlyArray<ProfileOffer>
  disabled: boolean
  onUse: (id: string) => void
}) {
  const [first] = profiles
  if (!first) {
    return null
  }
  const name = <span className="font-mono font-bold text-foreground">{first.name}</span>
  if (profiles.length === 1) {
    return (
      <Group inGlass>
        <Row
          tight
          icon={<UserIcon aria-hidden />}
          strong
          title="A player profile is in your game folder"
          detail={<>{name}, from the install you chose. Nothing in it changes.</>}
        >
          <Button disabled={disabled} onClick={() => onUse(first.id)}>
            Use This Profile
          </Button>
        </Row>
      </Group>
    )
  }
  return (
    <Group inGlass>
      <Row
        tight
        icon={<UsersIcon aria-hidden />}
        strong
        title={`${profiles.length} player profiles are in your game folder`}
        detail={
          <>
            {first.inUse && <>{name} was used last. </>}Choose one now. The others can come in later as more
            loadouts, from Configs.
          </>
        }
      >
        <DropdownMenu>
          <DropdownMenuTrigger render={<Button disabled={disabled} />}>Choose Profile…</DropdownMenuTrigger>
          <DropdownMenuContent align="end">
            {profiles.map(({ id, name: title, settings, binds }) => (
              <DropdownMenuItem key={id} onClick={() => onUse(id)}>
                <span className="flex flex-col">
                  <span className="font-mono font-bold">{title}</span>
                  <span className="t-help">
                    {count(settings, "setting")} and {count(binds, "key binding")}
                  </span>
                </span>
              </DropdownMenuItem>
            ))}
          </DropdownMenuContent>
        </DropdownMenu>
        {first.inUse && (
          <Button disabled={disabled} onClick={() => onUse(first.id)}>
            Use {first.name}
          </Button>
        )}
      </Row>
    </Group>
  )
}

const file = (name: string) => <span className="font-mono">{name}</span>

/** Why a folder can't be used and what to do, as the desktop launchers say it. */
function FolderAdvice({ faults: { missing, damaged } }: { faults: FolderFaults }) {
  const list = (names: ReadonlyArray<string>) =>
    names.length > 5 ? (
      <>
        {file(names.slice(0, 5).join(", "))} and {names.length - 5} more
      </>
    ) : (
      file(new Intl.ListFormat("en-GB").format(names))
    )
  const range = (
    <>
      Choose the Call of Duty 2 folder itself, the one that contains “main” with {file("iw_00.iwd")} through{" "}
      {file("iw_15.iwd")}.
    </>
  )
  const [first = ""] = missing
  const again = "then choose the folder again."
  const update = <> {file(newestArchive)} comes with the official 1.3 update, not the disc.</>
  if (missing.length + damaged.length === 0 || missing.length === 16) {
    return <>This folder has none of the game’s archives. {range}</>
  }
  if (missing.length > 5) {
    return (
      <>
        This folder is missing {file(first)} and {missing.length - 1} more game archives. {range}
      </>
    )
  }
  if (missing.length > 0 && damaged.length > 0) {
    return (
      <>
        Missing: {list(missing)}. Damaged or not copied completely: {list(damaged)}. Copy them from your disc
        or let Steam verify the game, {again}
        {[...missing, ...damaged].includes(newestArchive) && update}
      </>
    )
  }
  if (missing.length === 1 && first === newestArchive) {
    return (
      <>
        This is an older version of the game: {file(newestArchive)} comes with the 1.3 update. Install the
        official 1.3 update, or let Steam verify the game, {again}
      </>
    )
  }
  const names = missing.length > 0 ? missing : damaged
  const one = names.length === 1
  const them = one ? "it" : "them"
  const note = names.includes(newestArchive) && update
  if (missing.length > 0) {
    return (
      <>
        {one ? "This file is" : "These files are"} missing: {list(names)}. Copy {them} from your disc or let
        Steam verify the game, {again}
        {note}
      </>
    )
  }
  const damage = (
    <>
      {list(names)} {one ? "is damaged or wasn’t" : "are damaged or weren’t"} copied completely, so parts of
      the game are missing.
    </>
  )
  if (one && names[0] === newestArchive) {
    return (
      <>
        {damage} Install the official 1.3 update again, or let Steam verify the game, {again}
      </>
    )
  }
  return (
    <>
      {damage} Copy {them} again from your disc or let Steam verify the game, {again}
      {note}
    </>
  )
}

/* This browser can't run the game: what is missing, and the app as the other way to play. */
export function CantRun({
  checks: found,
  light,
}: {
  checks: Array<{ t: string; d: string; ok: boolean; state: string }>
  light: boolean
}) {
  const [checks, setChecks] = useState(found)
  useEffect(() => {
    let shown = true
    void measureRoom(found).then((rows) => {
      if (shown) {
        setChecks(rows)
      }
    })
    return () => {
      shown = false
    }
  }, [found])
  return (
    <div role="main" className="fixed inset-0 overflow-y-auto">
      <SetupBackdrop light={light} />
      <div className="relative flex flex-col items-center gap-3 px-4 pbs-32 pbe-24">
        <Head eyebrow="Before you start" view="cant" />
        <div className={panel}>
          <Group inGlass>
            {checks.map((check) => (
              <Row tight key={check.t} strong title={check.t} detail={check.d}>
                <Status
                  tone={!check.ok ? "bad" : check.state === "Not measured" ? "none" : "ok"}
                  icon={check.state !== "Not measured"}
                >
                  {check.state}
                </Status>
              </Row>
            ))}
          </Group>
          <div className="flex items-center justify-between">
            <span className="t-help ps-2">The app for Mac and Windows needs none of this.</span>
            <a
              className={buttonVariants({ variant: "prominent", size: "md" })}
              href="https://cod2unbound.com/download"
              target="_blank"
              rel="noopener noreferrer"
            >
              Get the App
            </a>
          </div>
        </div>
      </div>
    </div>
  )
}

export type SetupState = ComponentProps<typeof SetupPage>
