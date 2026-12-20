import { cn } from "cn"
import {
  CheckIcon,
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
} from "lucide-react"
import { useEffect, useRef } from "react"
import type * as React from "react"

import { Banner, GameName, Group, HeroScene, Mark, Row, Status } from "@/components/parts"
import { Button, buttonVariants } from "@/components/ui/button"
import { Input } from "@/components/ui/input"
import { capsuleInput } from "@/components/controls"
import { Progress } from "@/components/ui/progress"
import { bytes } from "@/lib/game-data.ts"
import { groupKey, maskKey, normalizeKey, validKey } from "@/lib/key.ts"
import { colourRuns } from "@/lib/names"
import type { PlayerConfig } from "@/lib/profile-config"
import { stepNames, steps, type Setup } from "@/lib/setup.ts"
import { useStore } from "@/lib/use-store"


const heads: Record<string, [string, string]> = {
  data: ["Add your game files", "Choose the Call of Duty 2 folder from your own copy. CoD2 Unbound copies what the game needs into this browser."],
  copying: ["Copying your game files", "From your folder into this browser’s storage on this computer. Nothing is uploaded."],
  dataError: ["That folder isn’t the game", "Nothing was copied. Choose again."],
  dataFull: ["Not enough room in this browser", "The files are copied into this browser’s storage on this computer, and it is short of space."],
  key: ["Enter your CD key", "The 20-character key that came with your game. It unlocks multiplayer on official and CoD2x servers."],
  yours: ["Make it yours", "Your own config if you have one, and the name other players see. Skip this and you start with the game’s defaults."],
  ready: ["You’re ready to play", "Everything the game needs is in place."],
  cant: ["This browser can’t run the game", "CoD2 Unbound in the browser needs a current desktop browser, with a keyboard and a mouse."],
}

/* The full-page backdrop setup and the browser notice share: the hero picture under a soft vignette. */
export function SetupBackdrop({ light }: { light: boolean }) {
  return (
    <div aria-hidden className="pointer-events-none fixed inset-0">
      <div className="absolute inset-0" style={{ background: light ? "var(--ground)" : "linear-gradient(180deg, #0a1214 0, #0a1214 180px, #0a0907 780px)" }} />
      <div className="absolute inset-x-0 top-[170px] h-[620px] overflow-hidden">
        <HeroScene tone={light ? "day" : "dusk"} className="absolute inset-0" />
        {light && <div className="absolute inset-0" style={{ background: "linear-gradient(180deg, var(--ground) 0, transparent 22%, transparent 76%, var(--ground) 100%)" }} />}
      </div>
      <div
        className="absolute inset-0"
        style={{
          background:
            "radial-gradient(70% 62% at 50% 46%, color-mix(in srgb, var(--ground) 86%, transparent) 0, color-mix(in srgb, var(--ground) 66%, transparent) 60%, color-mix(in srgb, var(--ground) 40%, transparent) 100%)",
        }}
      />
    </div>
  )
}

function Head({ eyebrow, view }: { eyebrow: string; view: string }) {
  const [title, sub] = heads[view]
  return (
    <>
      <span className="eyebrow">{eyebrow}</span>
      <h1 id="setup-title" tabIndex={-1} className="m-0 text-center text-[30px] font-bold tracking-[-0.01em] text-on-art outline-none">{title}</h1>
      <p className="m-0 max-w-[560px] text-center text-[15px] leading-[1.45] text-on-art/82">{sub}</p>
    </>
  )
}

const panel = "glass mt-3.5 flex w-[660px] max-w-[calc(100vw-32px)] flex-col gap-3 rounded-[22px] p-4"

/* First visit: five steps, one bar at the bottom with Back, the step dots, and the step's actions. */
/* A join link opened before setup: setup says so first, and its last step offers to join that server. */
function LinkBanner({ children, className }: { children: React.ReactNode; className?: string }) {
  return (
    <Banner tone="tip" role="status" icon={<LinkIcon aria-hidden className="size-4" />} className={cn("w-[660px] max-w-full items-center", className)}>
      {children}
    </Banner>
  )
}

export function SetupPage({ setup, light, link = null }: { setup: Setup; light: boolean; link?: string | null }) {
  const state = useStore(setup)
  const folderInput = useRef<HTMLInputElement>(null)
  const configInput = useRef<HTMLInputElement>(null)
  const keyInput = useRef<HTMLInputElement>(null)
  const view: string = state.missing ? "dataError" : state.short ? "dataFull" : state.view
  const group = steps[state.step]
  useEffect(() => {
    const heading = document.getElementById("setup-title")
    heading?.focus({ preventScroll: true })
    if (group === "key") keyInput.current?.focus()
  }, [state.step, group])
  const pick = () => {
    if (Cod2Fs.hasFsAccess()) setup.selectFolder(async () => ({ handle: await Cod2Fs.pickDirectory() }))
    else folderInput.current?.click()
  }
  const key = normalizeKey(state.key)
  const keyOk = key.length === 20 && validKey(key)
  const blocked =
    (group === "data" && !state.ready) || state.busy || (group === "key" && !keyOk && !(state.keyStored && !state.replacing))
  const primary = link && group === "ready" ? "Join Server" : group === "welcome" ? "Get Started" : group === "ready" ? "Open CoD2 Unbound" : "Continue"
  const alt = (group === "key" && !keyOk && !(state.keyStored && !state.replacing)) || (group === "yours" && !state.config && !state.name.trim()) ? "Skip for Now" : view === "copying" ? "" : group === "ready" ? (link ? "Not Now" : "Find a Server") : ""
  const index = state.step
  return (
    <div
      role="dialog"
      aria-modal="true"
      aria-labelledby="setup-title"
      className="fixed inset-0 z-30 overflow-y-auto"
      onKeyDown={event => { if (event.key === "Escape" && !state.busy) setup.cancel() }}
    >
      <SetupBackdrop light={light} />
      <div
        className={cn(
          "relative flex min-h-[calc(100%-84px)] flex-col items-center gap-3 px-4",
          group === "welcome" ? "justify-center" : group === "key" || view === "data" ? "pt-[84px] pb-24" : "pt-[128px] pb-24"
        )}
      >
        {group === "welcome" ? (
          <>
            <Mark size={124} />
            <span className="eyebrow pt-3.5">Reporting for duty</span>
            <h1 id="setup-title" tabIndex={-1} className="m-0 text-center text-[40px] font-bold tracking-[-0.01em] text-on-art outline-none">Welcome to CoD2 Unbound</h1>
            <p className="m-0 max-w-[560px] text-center text-[15px] leading-[1.45] text-on-art/82">
              Call of Duty 2, running in your browser. Setup takes about two minutes and uses your own copy of the game.
            </p>
            {link && (
              <LinkBanner className="mt-1.5">
                <span className="flex-1">
                  <span className="font-semibold">You opened a link to join <span className="font-mono">{link}</span>.</span>
                  <br />
                  <span className="text-muted-foreground">Set up first. When you’re done, the last step joins that server.</span>
                </span>
              </LinkBanner>
            )}
            <div className={cn(panel, "p-1.5")}>
              <Group inGlass>
                <Row tight icon={<FolderIcon aria-hidden />} strong title="Your Call of Duty 2 files" detail="From a folder on this computer. About 3.7 GB, kept in this browser." />
                <Row tight icon={<KeyRoundIcon aria-hidden />} strong title="Your CD key" detail="For multiplayer servers. Kept encrypted in this browser." />
                <Row tight icon={<KeyboardIcon aria-hidden />} strong title="A keyboard and a mouse" detail="The game plays as it does on a PC. Phones and tablets can’t run it." />
              </Group>
            </div>
            <span className="flex items-center gap-2 pt-1.5 text-xs text-muted-foreground">
              <LockIcon aria-hidden className="size-[13px]" />
              Your game files and your key stay on this computer during setup.
            </span>
          </>
        ) : (
          <Head eyebrow={stepNames[index]} view={view} />
        )}

        {view === "data" && (
          <div className={panel}>
            <div
              className="flex flex-col items-center gap-2.5 rounded-crate border border-dashed border-input bg-muted px-5 py-7"
              onDragOver={event => event.preventDefault()}
              onDrop={event => {
                event.preventDefault()
                const item: DataTransferItem & {
                  getAsFileSystemHandle?(): Promise<FileSystemDirectoryHandle | FileSystemFileHandle | null>
                } = event.dataTransfer.items[0]
                if (item?.getAsFileSystemHandle) {
                  const getHandle = item.getAsFileSystemHandle.bind(item)
                  setup.selectFolder(async () => ({ handle: await getHandle() }))
                }
              }}
            >
              <FolderIcon aria-hidden className="size-[34px] text-brand" strokeWidth={1.2} />
              <span className="text-[15px] font-semibold">
                {state.hosted ? "Multiplayer archives available" : state.ready ? "Game files ready" : Cod2Fs.hasFsAccess() ? "Drag your Call of Duty 2 folder here" : "Choose your Call of Duty 2 folder"}
              </span>
              <span role="status" className="t-help text-center">
                {state.ready || state.status || "It’s the folder that contains “main”. A Windows or a Mac copy both work."}
              </span>
              {!state.hosted && (
                <Button size="md" className="mt-1.5" disabled={state.busy} onClick={pick}>
                  {state.ready ? "Choose Another Folder…" : "Choose Folder…"}
                </Button>
              )}
              <input
                ref={folderInput}
                type="file"
                hidden
                aria-hidden
                tabIndex={-1}
                {...{ webkitdirectory: "" }}
                multiple
                onChange={event => {
                  const files = event.target.files
                  if (files?.length) setup.selectFolder(async () => ({ files }))
                  event.target.value = ""
                }}
              />
            </div>
            <Group inGlass>
              {[
                ["Where they go", "Into this browser’s storage on this computer. Nothing is uploaded."],
                ["Room needed", "About 3.7 GB. Your own folder is left as it is."],
                ["Once per browser", "Another browser, another profile or a private window starts setup again."],
              ].map(([k, v]) => (
                <div key={k} className="flex min-h-11 items-center gap-3.5 px-4 py-[9px]">
                  <span className="w-[150px] shrink-0 text-sm font-semibold">{k}</span>
                  <span className="flex-1 text-[13px] text-tertiary">{v}</span>
                </div>
              ))}
            </Group>
            <span className="self-center text-[13px] text-muted-foreground">
              Install Call of Duty 2 with Steam on a PC, then choose the game folder.{" "}
              <a href="https://cod2unbound.com/guides" target="_blank" rel="noopener noreferrer">Game files guide</a>
            </span>
          </div>
        )}

        {view === "copying" && state.progress && (
          <div className={panel}>
            <Group inGlass>
              <div className="flex flex-col gap-2.5 px-5 py-4">
                <div className="flex items-center justify-between gap-3">
                  <span className="text-sm font-semibold">{bytes(state.progress.done)} of {bytes(state.progress.total)}</span>
                  <span className="t-help truncate font-mono">{state.progress.file}</span>
                </div>
                <Progress value={Math.round((100 * state.progress.done) / state.progress.total)} aria-label={`Copying, ${bytes(state.progress.done)} of ${bytes(state.progress.total)}`} />
              </div>
            </Group>
            <Banner tone="tip" icon={<ShieldIcon aria-hidden />}>
              Your browser may ask whether this site can keep its files. Allow it, so the game is not cleared when this computer runs low on space.
            </Banner>
            <span className="t-help pl-2">Keep this tab open. Other tabs are fine to use meanwhile.</span>
          </div>
        )}

        {view === "dataError" && state.missing && (
          <div className={panel}>
            <Group inGlass>
              <Row tight icon={<FolderIcon aria-hidden className="text-negative" />}>
                <div className="flex min-w-0 flex-1 flex-col gap-[3px]">
                  <span className="font-mono text-sm font-bold">{state.missing.folder}</span>
                  <span className="t-help">No game archives found</span>
                </div>
                <Button disabled={state.busy} onClick={pick}>Choose Folder…</Button>
              </Row>
            </Group>
            <Banner tone="bad" icon={<TriangleAlertIcon aria-hidden />} role="alert">
              This folder has none of the game’s archives. Choose the Call of Duty 2 folder itself, the one that contains “main” with{" "}
              <span className="font-mono">iw_00.iwd</span> through <span className="font-mono">iw_15.iwd</span>.
            </Banner>
          </div>
        )}

        {view === "dataFull" && state.short && (
          <div className={panel}>
            <Group inGlass>
              <Row tight title="The game needs"><span className="text-[17px] font-[650] text-heading tabular-nums">{state.short.need ? bytes(state.short.need) : "About 3.7 GB"}</span></Row>
              <Row tight title="This browser can give this site" detail="Browsers allow a site a share of the free space on the disk.">
                <span className="text-[17px] font-[650] text-negative tabular-nums">{state.short.room ? bytes(state.short.room) : "Not enough"}</span>
              </Row>
            </Group>
            <Banner tone="bad" icon={<TriangleAlertIcon aria-hidden />} role="alert">
              There isn’t enough room. Nothing was copied. Free some space on this computer, then try again.
            </Banner>
            <div className="flex items-center gap-2">
              <Button size="md" onClick={pick}>Try Again</Button>
              <a className={buttonVariants({ size: "md" })} href="https://cod2unbound.com/download" target="_blank" rel="noopener noreferrer">Get the App Instead</a>
            </div>
          </div>
        )}

        {group === "key" && (state.keyStored && !state.replacing ? (
          <div className={panel}>
            <Group inGlass>
              <Row tight icon={<KeyRoundIcon aria-hidden />} strong title="A CD key is already stored in this browser" detail={<span className="font-mono">{maskKey(state.keyStored)}</span>}>
                <Status>Verified</Status>
                <Button onClick={() => setup.replaceKey()}>Replace…</Button>
              </Row>
            </Group>
            <span className="t-help pl-2">Continue keeps this key. You never have to type it again to move on.</span>
          </div>
        ) : (
          <div className={panel}>
            <form
              className="flex items-center gap-2.5"
              onSubmit={event => {
                event.preventDefault()
                if (!blocked) setup.next()
              }}
            >
              <input
                ref={keyInput}
                value={groupKey(state.key)}
                onChange={event => setup.setKey(event.target.value)}
                placeholder="XXXX XXXX XXXX XXXX XXXX"
                aria-label="CD key, twenty characters"
                aria-invalid={state.keyProblem ? true : undefined}
                autoComplete="off"
                spellCheck={false}
                className={cn(
                  "block h-[58px] min-w-0 flex-1 rounded-capsule border bg-muted px-6 font-mono text-[22px] font-bold tracking-[0.12em] text-heading uppercase outline-none placeholder:text-tertiary focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-2 focus-visible:outline-ring/75",
                  keyOk ? "border-positive" : state.keyProblem ? "border-negative" : "border-input"
                )}
              />
              <Button
                type="button"
                size="md"
                onClick={() => navigator.clipboard?.readText().then(text => setup.setKey(text), () => {})}
              >
                Paste
              </Button>
            </form>
            {keyOk ? (
              <Status className="pl-2" circle>Checksum verified.</Status>
            ) : state.keyProblem ? (
              <span role="alert" className="t-help pl-2 text-negative">{state.keyProblem}</span>
            ) : (
              <span className="t-help pl-2">Spaces and dashes are fine. Find it on the manual, the disc sleeve, or in Steam under Manage › CD keys.</span>
            )}
            <Group inGlass>
              <Row tight icon={<LockIcon aria-hidden />} strong title="Encrypted in this browser" detail="Locked with a key that only this browser on this computer holds. It is never written into your settings, a link, or a report." />
              <Row tight icon={<RadioIcon aria-hidden />} strong title="Sent only when you join a server" detail="To the game’s key check, as the original game does. It passes through the CoD2 Unbound relay on the way, which keeps no copy." />
              <Row tight icon={<Trash2Icon aria-hidden />} strong title="Yours to remove" detail="Settings › Privacy has Forget Key. Clearing this site’s data in your browser removes it too." />
            </Group>
          </div>
        ))}

        {group === "yours" && (
          <div className={cn(panel, "gap-4")}>
            <div role="radiogroup" aria-label="Your config" className="flex flex-col gap-2">
              <span className="t-sec pl-1.5">Your config</span>
              <div className="flex items-stretch gap-2.5">
                {[
                  { on: !state.config, t: "The game’s defaults", d: "Start as the game ships. Change anything later in its own options.", act: () => setup.useDefaults() },
                  { on: !!state.config, t: "My own config file", d: "A .cfg from your disk, such as config_mp.cfg from a PC install.", act: () => configInput.current?.click() },
                ].map(item => (
                  <button
                    key={item.t}
                    type="button"
                    role="radio"
                    aria-checked={item.on}
                    onClick={item.act}
                    disabled={state.busy}
                    className={cn(
                      "flex min-w-0 flex-1 cursor-pointer flex-col gap-1.5 rounded-crate border border-input bg-crate px-4 py-3.5 text-left outline-none focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-ring/75",
                      item.on && "border-selection-stroke bg-selection"
                    )}
                  >
                    <span className="text-sm font-semibold text-heading">{item.t}</span>
                    <span className="text-[11px] leading-[1.35] text-muted-foreground">{item.d}</span>
                  </button>
                ))}
              </div>
              <input
                ref={configInput}
                type="file"
                accept=".cfg"
                hidden
                aria-hidden
                tabIndex={-1}
                onChange={event => {
                  setup.readConfig(event.target.files?.[0])
                  event.target.value = ""
                }}
              />
            </div>
            {state.config && (
              <Group inGlass>
                <Row tight icon={<FileTextIcon aria-hidden />}>
                  <div className="flex min-w-0 flex-1 flex-col gap-[3px]">
                    <span className="font-mono text-sm font-bold">{state.configName || "config_mp.cfg"}</span>
                    <span className="t-help">{configSummary(state.config, state.fromConfig)}</span>
                  </div>
                  <Status circle>Ready</Status>
                  <Button onClick={() => configInput.current?.click()}>Choose Another…</Button>
                </Row>
              </Group>
            )}
            <label className="flex flex-col gap-2">
              <span className="t-sec pl-1.5">Name other players see</span>
              <span className="flex items-center gap-3">
                <Input className={cn(capsuleInput, "flex-1")} value={state.name} maxLength={31} autoComplete="off" placeholder="Use game profile" aria-label="In-game name" onChange={event => setup.setName(event.target.value)} />
                {state.name.trim() && (
                  <span className="t-help whitespace-nowrap">
                    {state.fromConfig ? "From your config. Shows as" : "Shows as"} <GameName runs={colourRuns(state.name.trim())} className="font-semibold text-foreground" />
                  </span>
                )}
              </span>
            </label>
            {state.problem && <span role="alert" className="t-help pl-1.5 text-negative">{state.problem}</span>}
            <span className="t-help pl-1.5">
              Your name is yours, not the file’s: CoD2 Unbound gives it to the game each time it starts. Both can be changed any time in Settings.
            </span>
          </div>
        )}

        {group === "ready" && state.summary && (
          <>
            <div className={cn(panel, "p-1.5")}>
              <Group inGlass>
                <Row tight icon={<FolderIcon aria-hidden />} strong title="Game files" detail={state.summary.files}>
                  {state.summary.filesDone ? <Status>Complete</Status> : <Status tone="none" icon={false}>At launch</Status>}
                </Row>
                <Row tight icon={<KeyRoundIcon aria-hidden />} strong title="CD key" detail={state.summary.key ? "Encrypted in this browser" : "Not entered. The game asks before online play."}>
                  {state.summary.key ? <Status>Verified</Status> : <Status tone="none" icon={false}>Later</Status>}
                </Row>
                <Row tight icon={<UserIcon aria-hidden />} strong title={<GameName runs={colourRuns(state.summary.name)} />} detail={state.summary.config}>
                  <Status>Set</Status>
                </Row>
                {state.summary.kept !== "unknown" && (
                  <Row tight icon={<ShieldIcon aria-hidden />} strong title="Kept when space runs low" detail={state.summary.kept === "kept" ? "This browser agreed to keep the files" : "This browser may clear the files when space runs low"}>
                    {state.summary.kept === "kept" ? <Status>Kept</Status> : <Status tone="warn" icon={false}>Not yet</Status>}
                  </Row>
                )}
              </Group>
            </div>
            {link && (
              <LinkBanner>
                <span className="flex-1">
                  <span className="font-semibold">Next, the server from your link: <span className="font-mono">{link}</span></span>
                  <br />
                  <span className="text-muted-foreground">Join Server checks that it answers, then the game opens and joins it.</span>
                </span>
              </LinkBanner>
            )}
            <span className="pt-1.5 text-xs text-muted-foreground">Run setup again any time from Settings › Game Data.</span>
          </>
        )}

        {(state.problem && group !== "yours") && <span role="alert" className="t-help text-negative">{state.problem}</span>}
      </div>

      <div className="glass fixed bottom-[22px] left-1/2 z-10 flex h-14 w-[860px] max-w-[calc(100vw-32px)] -translate-x-1/2 items-center gap-2 rounded-capsule px-2">
        {index > 0 && view !== "copying" && (
          <Button size="md" disabled={state.busy} onClick={() => setup.back()}>Back</Button>
        )}
        <div role="img" aria-label={`Step ${index + 1} of ${steps.length}, ${stepNames[index]}`} className="flex gap-1.5 pl-2.5">
          {steps.map((step: string, dot: number) => (
            <i key={step} className={cn("block h-[5px] w-3.5 rounded-[3px] bg-track", dot === index && "w-[26px] bg-brand", dot < index && "bg-positive")} />
          ))}
        </div>
        <span className="t-help pl-2">Step {index + 1} of {steps.length}</span>
        <div className="flex-1" />
        {alt && <Button size="md" disabled={state.busy} onClick={() => (link && group === "ready" ? setup.notNow() : setup.skip())}>{alt}</Button>}
        <Button variant="prominent" size="md" disabled={blocked} onClick={() => setup.next()}>
          {group === "ready" && <CheckIcon aria-hidden className="hidden" />}
          {primary}
        </Button>
      </div>
    </div>
  )
}

function configSummary(config: PlayerConfig, fromConfig: boolean) {
  const count = (n: number, noun: string) => n + " " + noun + (n === 1 ? "" : "s")
  return (
    count(config.settings, "setting") + " and " + count(config.bindings, "key binding") + " read" + (fromConfig ? ", and the name in it." : ".") +
    (config.omitted ? " " + count(config.omitted, "line") + " left out: they could carry a key or a password, or the game would not accept them." : "")
  )
}

/* This browser can't run the game: what is missing, and the app as the other way to play. */
export function CantRun({ checks, light }: { checks: { t: string; d: string; ok: boolean; state: string }[]; light: boolean }) {
  return (
    <div role="main" className="fixed inset-0 overflow-y-auto">
      <SetupBackdrop light={light} />
      <div className="relative flex flex-col items-center gap-3 px-4 pt-[128px] pb-24">
        <Head eyebrow="Before you start" view="cant" />
        <div className={panel}>
          <Group inGlass>
            {checks.map(check => (
              <Row tight key={check.t} strong title={check.t} detail={check.d}>
                <Status tone={check.ok ? "ok" : "bad"}>{check.state}</Status>
              </Row>
            ))}
          </Group>
          <div className="flex items-center justify-between">
            <span className="t-help pl-2">The app for Mac and Windows needs none of this.</span>
            <a className={buttonVariants({ variant: "prominent", size: "md" })} href="https://cod2unbound.com/download" target="_blank" rel="noopener noreferrer">Get the App</a>
          </div>
        </div>
      </div>
    </div>
  )
}

export type SetupState = React.ComponentProps<typeof SetupPage>
