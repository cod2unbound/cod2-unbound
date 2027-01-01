import type { LucideIcon } from "lucide-react"
import { cn } from "cn"
import {
  BugIcon,
  CheckIcon,
  CopyIcon,
  DownloadIcon,
  ExternalLinkIcon,
  FileTextIcon,
  FolderIcon,
  GlobeIcon,
  InfoIcon,
  LayersIcon,
  LightbulbIcon,
  LockIcon,
  MonitorIcon,
  SettingsIcon,
  SlidersHorizontalIcon,
  UsersIcon,
  XIcon,
} from "lucide-react"
import { useEffect, useRef, useState } from "react"
import type { ReactNode } from "react"

import type { Launcher } from "@/app-state"
import { Choice } from "@/components/choice"
import { dialogPanel, dialogTitle, paneContent, paneList, paneTab, switchLook } from "@/components/controls"
import { reportFacts } from "@/components/help"
import { NameInput, NameShown, usePlayerName } from "@/components/name-field"
import { Banner, Group, Mark, Row, Section, Status } from "@/components/parts"
import { Advanced } from "@/components/settings-advanced"
import { GameData } from "@/components/settings-data"
import { Privacy } from "@/components/settings-privacy"
import { PopUp } from "@/components/configs-parts"
import { Badge } from "@/components/ui/badge"
import { Button, buttonVariants } from "@/components/ui/button"
import { Dialog, DialogContent, DialogTitle } from "@/components/ui/dialog"
import { Switch } from "@/components/ui/switch"
import { Tabs, TabsContent, TabsList, TabsTrigger } from "@/components/ui/tabs"
import { reportWords } from "@/core/problem-report-words"
import { copyText } from "@/lib/copy.ts"
import { settingsPanes } from "@/lib/jump.ts"
import type { PaneName } from "@/lib/jump.ts"
import { renderScales, scaleName, slowScale } from "@/lib/render-scale.ts"
import { reportLines } from "@/lib/report.ts"
import { helpAddress, newsPageAddress, releaseNotesAddress } from "@/lib/sites.ts"
import { tips } from "@/lib/tips.ts"
import { useStore } from "@/lib/use-store"
import { savingWords } from "@/lib/storage-words.ts"

const icons = {
  general: SettingsIcon,
  display: MonitorIcon,
  data: FolderIcon,
  privacy: LockIcon,
  updates: DownloadIcon,
  advanced: SlidersHorizontalIcon,
  about: InfoIcon,
} satisfies Record<PaneName, LucideIcon>

/* Settings, opened over the page as a dialog: the Mac settings window's panes for a browser tab. Changes apply as
   they are made, as on the Mac. */
export function SettingsDialog({ launcher }: { launcher: Launcher }) {
  const page = useStore(launcher.page)
  const close = () => launcher.page.set({ settingsOpen: false })
  const dialog = useRef<HTMLDivElement>(null)
  return (
    <Dialog
      open={page.settingsOpen}
      onOpenChange={(open) => {
        if (!open) {
          close()
        }
      }}
    >
      <DialogContent
        ref={dialog}
        initialFocus={() => dialog.current?.querySelector<HTMLElement>("[role=tab][aria-selected=true]")}
        showCloseButton={false}
        className={cn(
          dialogPanel,
          "block w-225 sm:max-w-dialog overflow-hidden rounded-(--radius-window) bg-background shadow-settings in-data-[theme=light]:shadow-settings-light"
        )}
      >
        <SettingsBody
          launcher={launcher}
          pane={page.settingsPane}
          onPane={(pane) => launcher.page.set({ settingsPane: pane })}
          onClose={close}
        />
      </DialogContent>
    </Dialog>
  )
}

function SettingsBody({
  launcher,
  pane,
  onPane,
  onClose,
}: {
  launcher: Launcher
  pane: PaneName
  onPane: (pane: PaneName) => void
  onClose: () => void
}) {
  return (
    <Tabs
      value={pane}
      onValueChange={(value) => {
        const found = settingsPanes.find(({ id }) => id === value)
        if (found) {
          onPane(found.id)
        }
      }}
      className="max-h-dialog gap-0"
    >
      <div className="relative flex flex-col items-center gap-2.5 border-be border-separator px-4 pbs-4 pbe-3">
        <Button
          variant="icon"
          size="icon"
          className="absolute inset-bs-2.5 inset-e-3"
          aria-label="Close Settings"
          onClick={onClose}
        >
          <XIcon aria-hidden className="size-3.5" />
        </Button>
        <DialogTitle className={cn(dialogTitle, "text-control font-semibold text-muted-foreground")}>
          {settingsPanes.find(({ id }) => id === pane)?.label}
        </DialogTitle>
        <TabsList aria-label="Settings" className={paneList}>
          {settingsPanes.map(({ id, label }) => {
            const Icon = icons[id]
            return (
              <TabsTrigger key={id} value={id} className={paneTab}>
                <Icon aria-hidden strokeWidth={1.5} />
                {label}
              </TabsTrigger>
            )
          })}
        </TabsList>
      </div>
      <div className="flex min-h-0 flex-col gap-5 overflow-y-auto px-7 pbs-5 pbe-6.5">
        <TabsContent value="general" className={paneContent}>
          <General launcher={launcher} onClose={onClose} />
        </TabsContent>
        <TabsContent value="display" className={paneContent}>
          <Display launcher={launcher} onClose={onClose} />
        </TabsContent>
        <TabsContent value="data" className={paneContent}>
          <GameData launcher={launcher} onClose={onClose} />
        </TabsContent>
        <TabsContent value="privacy" className={paneContent}>
          <Privacy launcher={launcher} />
        </TabsContent>
        <TabsContent value="updates" className={paneContent}>
          <Updates launcher={launcher} />
        </TabsContent>
        <TabsContent value="advanced" className={paneContent}>
          <Advanced launcher={launcher} onClose={onClose} />
        </TabsContent>
        <TabsContent value="about" className={paneContent}>
          <About launcher={launcher} />
        </TabsContent>
      </div>
    </Tabs>
  )
}

/** Saves a change of one setting and keeps the reason when this browser refuses it. */
function useSave({ settings }: Launcher) {
  const attempt = useRef(0)
  const [problem, setProblem] = useState("")
  return {
    problem: problem && (
      <p role="alert" className="t-help m-0 px-1.5 text-negative">
        {problem}
      </p>
    ),
    save: (patch: Partial<typeof settings.preferences>, page: Partial<typeof settings.page> = {}) => {
      const current = ++attempt.current
      try {
        settings.save({ ...settings.preferences, ...patch }, undefined, { ...settings.page, ...page })
        setProblem("")
      } catch (error) {
        void savingWords(error, "Couldn’t save this setting.").then((message) => {
          if (current === attempt.current) {
            setProblem(message)
          }
        })
      }
    },
  }
}

/** Points to Configs for everything that a loadout holds. */
function LoadoutsTip({
  launcher,
  title,
  text,
  onClose,
}: {
  launcher: Launcher
  title: string
  text: string
  onClose: () => void
}) {
  return (
    <Banner tone="tip" icon={<LayersIcon aria-hidden />} className="items-center">
      <div className="flex items-center gap-3">
        <span className="flex-1">
          <span className="font-semibold">{title}</span>
          <br />
          <span className="text-muted-foreground">{text}</span>
        </span>
        <Button
          onClick={() => {
            onClose()
            launcher.goTo("configs")
          }}
        >
          Open Configs
        </Button>
      </div>
    </Banner>
  )
}

function General({ launcher, onClose }: { launcher: Launcher; onClose: () => void }) {
  const { settings, paired } = launcher
  const preferences = useStore(settings, () => settings.preferences)
  const page = useStore(settings, () => settings.page)
  const player = usePlayerName(launcher)
  const { problem, save } = useSave(launcher)
  return (
    <>
      <Section title="Player">
        <Group>
          <Row
            title="Name other players see"
            detail={
              <>
                <NameShown player={player} /> Given to the game each time it starts, so loading a config never
                changes it.
              </>
            }
          >
            <NameInput player={player} className="w-65" />
          </Row>
        </Group>
        {player.problem && (
          <p role="alert" className="t-help px-1.5 pbs-2 text-negative">
            {player.problem}
          </p>
        )}
      </Section>
      {paired && (
        <Section title="Game">
          <Group>
            <Row
              title="Game version"
              detail="CoD2x joins both versions. If you choose Original, you’ll be asked before switching to CoD2x for a server."
            >
              <Choice
                aria-label="Game version"
                value={preferences.preferExtended ? "cod2x" : "stock"}
                onValueChange={(value) => save({ preferExtended: value === "cod2x" })}
                options={[
                  { value: "cod2x", label: "CoD2x 1.4.6.8" },
                  { value: "stock", label: "Original 1.3" },
                ]}
              />
            </Row>
          </Group>
        </Section>
      )}
      <Section title="This page">
        <Group>
          <Row title="Appearance">
            <Choice
              aria-label="Appearance"
              value={page.appearance}
              onValueChange={(appearance) => save({}, { appearance })}
              options={[
                { value: "system", label: "Match System" },
                { value: "light", label: "Light" },
                { value: "dark", label: "Dark" },
              ]}
            />
          </Row>
          <Row
            title="Refresh the server list when Servers opens"
            detail={
              page.autoRefresh
                ? "On, opening Servers contacts the relay and checks listed servers."
                : "Off, nothing is contacted until you press Refresh."
            }
          >
            <Switch
              className={switchLook}
              aria-label="Refresh the server list when Servers opens"
              checked={page.autoRefresh}
              onCheckedChange={(autoRefresh) => save({}, { autoRefresh })}
            />
          </Row>
        </Group>
      </Section>
      {problem}
      <LoadoutsTip
        launcher={launcher}
        onClose={onClose}
        title="Looking for mouse, brightness, network, HUD or sound?"
        text="They live in your loadouts, so every loadout keeps its own."
      />
    </>
  )
}

/* The screen with the game on it: over all of it, or inside the page under the browser's own bar. */
function ScreenPicture({ inTab, scale }: { inTab: boolean; scale: number }) {
  return (
    <div
      className="flex w-75 shrink-0 flex-col items-center justify-center gap-3 rounded-panel border bg-card p-4.5"
      role="img"
      aria-label={`Preview: the game ${inTab ? "inside this page" : "fills the screen"}${scale === 100 ? "" : `, with the 3D picture drawn at ${scale}%`}`}
    >
      <div className="relative h-42 w-60">
        <svg viewBox="0 0 240 168" aria-hidden className="block size-full">
          <rect
            x="6"
            y="6"
            width="228"
            height="134"
            rx="10"
            className="fill-none stroke-muted-foreground"
            strokeWidth="2"
          />
          <path d="M100 140h40l6 20H94z" className="fill-track" />
          <rect x="76" y="160" width="88" height="4" rx="2" className="fill-track" />
          {inTab ? (
            <>
              <path d="M11 33V17a6 6 0 0 1 6-6h206a6 6 0 0 1 6 6v16z" className="fill-track" />
              <path d="M17 33V22a5 5 0 0 1 5-5h48a5 5 0 0 1 5 5v11z" className="fill-well" />
              <path
                d="M11.500 33.500h217v95a6 6 0 0 1-6 6h-205a6 6 0 0 1-6-6z"
                className="fill-selection stroke-selection-stroke"
              />
            </>
          ) : (
            <rect
              x="11.5"
              y="11.5"
              width="217"
              height="123"
              rx="6"
              className="fill-selection stroke-selection-stroke"
            />
          )}
        </svg>
        <span
          className={cn(
            "absolute inset-x-2.75 flex h-31 flex-col items-center justify-center gap-1.25",
            inTab ? "inset-bs-5.5" : "inset-bs-2.75"
          )}
        >
          <span className="stencil text-empty leading-none whitespace-nowrap text-brand">
            {inTab ? "In This Tab" : "Full Screen"}
          </span>
          <span className="text-caption text-muted-foreground">
            {inTab ? "inside the page" : "fills the screen"}
          </span>
          {scale !== 100 && (
            <span className="text-caption font-semibold text-brand">3D picture at {scale}%</span>
          )}
        </span>
      </div>
      <span className="t-help text-center">The screen this window is on</span>
    </div>
  )
}

type SlowHint = {
  readonly shown: boolean
  readonly dismiss: () => void
}

/** The hint after a match that ran slowly: once, the next time Display is opened. Shown is seen, whatever is done then. */
function useSlowHint({ settings, page }: Launcher): SlowHint {
  const { match, settingsOpen } = useStore(page)
  const [open, setOpen] = useState(() => !settings.page.slowHintSeen)
  const shown = open && settingsOpen && match?.slow === true && settings.preferences.renderScale > slowScale
  useEffect(() => {
    if (!shown) {
      return
    }
    try {
      settings.save(settings.preferences, undefined, { ...settings.page, slowHintSeen: true })
    } catch {
      // Nothing can be saved in this browser now, so the hint may come again with the next visit.
    }
    // Whatever took it away, it does not come back.
    return () => setOpen(false)
  }, [shown, settings])
  return { shown, dismiss: () => setOpen(false) }
}

function SlowHint({ onSet, onDismiss }: { onSet: () => void; onDismiss: () => void }) {
  return (
    <div role="note" className="flex items-center gap-2.5 px-2 pbs-2 text-control text-muted-foreground">
      <LightbulbIcon aria-hidden className="size-4 shrink-0" />
      <span className="min-w-0">
        Your last match ran slowly. Render scale {scaleName(slowScale)} can help.
      </span>
      <Button onClick={onSet}>Set to {scaleName(slowScale)}</Button>
      <Button variant="ghost" size="icon-sm" aria-label="Dismiss" className="ms-auto" onClick={onDismiss}>
        <XIcon aria-hidden />
      </Button>
    </div>
  )
}

function Display({ launcher, onClose }: { launcher: Launcher; onClose: () => void }) {
  const { settings } = launcher
  const { display, renderer, renderScale } = useStore(settings, () => settings.preferences)
  const { problem, save } = useSave(launcher)
  const inTab = display === "window"
  const hint = useSlowHint(launcher)
  return (
    <>
      <div className="flex items-stretch gap-5 max-lg:flex-col max-lg:items-center">
        <ScreenPicture inTab={inTab} scale={renderScale} />
        <Section
          className="flex-1"
          foot="The game has no control for these three, so they are set here and apply to every loadout."
        >
          <Group>
            <Row
              title="Open the game"
              detail={
                inTab
                  ? "The game fills this page and keeps the browser’s own bar in view. Some keys stay with the browser."
                  : "Your first click or key in the game fills the screen, and does so again after Esc has left it. In browsers that allow it, the game also gets the keys a browser otherwise keeps for itself. To stay in the page, choose In This Tab."
              }
            >
              <Choice
                aria-label="Open the game"
                value={inTab ? "window" : "fullscreen"}
                onValueChange={(value) => save({ display: value })}
                options={[
                  { value: "fullscreen", label: "Full Screen" },
                  { value: "window", label: "In This Tab" },
                ]}
              />
            </Row>
            <Row
              title="Graphics"
              detail="The game’s own two ways of drawing. DirectX 7 is the lighter one, kept for older graphics cards."
            >
              <Choice
                aria-label="Graphics"
                value={renderer === "dx7" ? "dx7" : "dx9"}
                onValueChange={(value) => save({ renderer: value })}
                options={[
                  { value: "dx9", label: "Direct3D 9" },
                  { value: "dx7", label: "DirectX 7" },
                ]}
              />
            </Row>
            <Row
              title="Render scale"
              detail="Draws the 3D picture with fewer pixels, then scales it up to fit. The HUD, text and menus stay sharp. Meant for 4K and 5K displays."
            >
              <PopUp
                label="Render scale"
                value={String(renderScale)}
                options={renderScales.map((scale) => ({ value: String(scale), label: scaleName(scale) }))}
                onPick={(value) => save({ renderScale: Number(value) })}
              />
            </Row>
          </Group>
          {hint.shown && <SlowHint onSet={() => save({ renderScale: slowScale })} onDismiss={hint.dismiss} />}
        </Section>
      </div>
      <LoadoutsTip
        launcher={launcher}
        onClose={onClose}
        title="Resolution, vertical sync and picture quality belong to each loadout."
        text="Change them in Configs or in the game’s own Graphics menu. Either way they stay as you set them."
      />
      {problem || (
        <div className="flex items-center justify-between gap-3">
          <span className="t-help flex items-center gap-1.5">
            <CheckIcon aria-hidden className="size-3.25" />
            Saved. Applies the next time the game starts.
          </span>
          <Button
            disabled={!inTab && renderer !== "dx7" && renderScale === 100}
            onClick={() => save({ display: "fullscreen", renderer: "dx9", renderScale: 100 })}
          >
            Restore Defaults
          </Button>
        </div>
      )}
    </>
  )
}

function Updates({ launcher }: { launcher: Launcher }) {
  const { problem, save } = useSave(launcher)
  const page = useStore(launcher.page)
  const pageSettings = useStore(launcher.settings, () => launcher.settings.page)
  const newer = page.revision === "newer"
  const title = newer
    ? "A new version of CoD2 Unbound is ready"
    : page.revision === "failed"
      ? "Could not check for a newer version"
      : "This is the newest CoD2 Unbound"
  const sub =
    page.revision === "checking"
      ? "Checking this site…"
      : newer
        ? "Already on this site. Reloading takes a few seconds and keeps your files, loadouts and key."
        : page.revision === "failed"
          ? "Try again later."
          : page.revisionTime
            ? `Checked ${page.revisionOnOpen ? "when this page opened, " : ""}today at ${page.revisionTime}.`
            : "Not checked yet."
  return (
    <>
      <div className="flex items-center gap-4 rounded-panel border bg-card px-5 py-4">
        <Mark size={52} />
        <div className="flex min-w-0 flex-1 flex-col gap-0.75">
          <span className="t-panel">{title}</span>
          <span role="status" className="t-sub">
            {sub}
          </span>
        </div>
        {newer && (
          <a
            className={buttonVariants({ variant: "quiet", size: "md" })}
            href={newsPageAddress}
            target="_blank"
            rel="noopener noreferrer"
          >
            What’s New
          </a>
        )}
        {newer ? (
          <Button variant="prominent" size="md" onClick={() => location.reload()}>
            Reload
          </Button>
        ) : (
          <Button
            size="md"
            disabled={page.revision === "checking"}
            onClick={() => void launcher.checkUpdate(true)}
          >
            Check Now
          </Button>
        )}
      </div>
      <Section>
        <Group>
          <Row
            title="How updates arrive"
            detail="There is nothing to install. A newer version is fetched when the page opens and takes over on the next reload, never during a game."
          />
          <Row
            title="Tell me when a newer version is ready"
            detail="A line in the bar at the top of every page, with Reload."
          >
            <Switch
              className={switchLook}
              aria-label="Tell me when a newer version is ready"
              checked={pageSettings.newerNotice}
              onCheckedChange={(newerNotice) => save({}, { newerNotice })}
            />
          </Row>
        </Group>
        {problem}
      </Section>
      <Section title="Game versions">
        <Group>
          <Row
            title="CoD2x 1.4.6.8"
            detail="The version current CoD2x servers expect. Updates arrive with the page."
          >
            <Status>Current</Status>
          </Row>
          <Row title="Original 1.3" detail="The final official patch. It doesn’t change.">
            <Status tone="none" icon={false}>
              Final
            </Status>
          </Row>
        </Group>
      </Section>
      <a
        href={releaseNotesAddress}
        target="_blank"
        rel="noopener noreferrer"
        className="flex items-center gap-2 ps-1.5 text-control"
      >
        Release notes for every version
        <ExternalLinkIcon aria-hidden className="size-3.25" />
      </a>
    </>
  )
}

const builtOn = [
  { name: "opencod2", what: "The reconstructed engine this port is built on.", licence: "No licence" },
  {
    name: "CoD2x",
    what: "The community patch multiplayer runs on. Rebuilt from how it behaves; none of its code ships.",
    licence: "",
  },
  { name: "React and Base UI", what: "The parts these pages are built from.", licence: "MIT" },
  { name: "Typefaces", what: "Big Shoulders Stencil and Courier Prime.", licence: "OFL-1.1" },
]

const link = (href: string, icon: ReactNode, label: string) => (
  <a className={buttonVariants({ size: "md" })} href={href} target="_blank" rel="noopener noreferrer">
    {icon}
    {label}
  </a>
)

function About({ launcher }: { launcher: Launcher }) {
  const [copied, setCopied] = useState("")
  const [details] = useState(() => reportFacts(launcher))
  const facts = [
    {
      k: "Game versions",
      v: details.editions.join(" · "),
      d: launcher.paired ? "Both included" : "This site’s version",
    },
    { k: "Requires", v: "A current desktop browser", d: "With a keyboard and a mouse" },
    { k: "Also for", v: "Mac and Windows", d: "Get the app at cod2unbound.com" },
  ]
  const revision = document.body.dataset.revision?.slice(0, 8)
  const copy = async () =>
    setCopied(
      (await copyText([...reportLines(details), `Build: ${revision ?? "unknown"}`].join("\n")))
        ? "Copied"
        : "Couldn’t Copy"
    )

  return (
    <>
      <div className="flex items-center gap-5.5 px-1 pbs-1">
        <Mark size={112} />
        <div className="flex min-w-0 flex-1 flex-col gap-2">
          <span className="stencil text-splash text-heading">CoD2 Unbound</span>
          <span className="flex flex-wrap items-center gap-2">
            <span className="text-sm text-muted-foreground">Version {details.version}, in your browser</span>
            <Button size="sm" onClick={() => void copy()}>
              <CopyIcon aria-hidden />
              {copied || "Copy Version Info"}
            </Button>
            <Button
              size="sm"
              aria-haspopup="dialog"
              onClick={() => launcher.page.set({ sheet: "saveReport" })}
            >
              <BugIcon aria-hidden />
              {reportWords.action}
            </Button>
          </span>
          <p className="t-sub m-0 max-w-130">
            Call of Duty 2 multiplayer, on every platform. Free and open source. You bring your own copy of
            the game.
          </p>
        </div>
      </div>
      <div className="grid grid-cols-3 rounded-panel border bg-card">
        {facts.map((fact, index) => (
          <div
            key={fact.k}
            className={cn("flex flex-col gap-1.25 px-5 py-3.5", index && "border-s border-separator")}
          >
            <span className="t-label">{fact.k}</span>
            <span className="text-sm font-semibold">{fact.v}</span>
            <span className="t-help">{fact.d}</span>
          </div>
        ))}
      </div>
      <div className="flex flex-wrap items-center gap-2">
        {link(newsPageAddress, <FileTextIcon aria-hidden />, "Release Notes")}
        {link("https://cod2unbound.com", <GlobeIcon aria-hidden />, "Website")}
        <Button size="md" aria-haspopup="dialog" onClick={() => launcher.page.set({ sheet: "report" })}>
          <BugIcon aria-hidden />
          Report a Problem…
        </Button>
        <Button
          size="md"
          aria-haspopup="dialog"
          onClick={() => launcher.page.set({ sheet: "acknowledgements" })}
        >
          <UsersIcon aria-hidden />
          Acknowledgements
        </Button>
        {link(helpAddress, <LightbulbIcon aria-hidden />, "Help")}
      </div>
      {tips.page !== null && (
        <Group>
          <Row title={tips.title} detail={`${tips.before}${tips.link}${tips.after} ${tips.opens}`}>
            <a
              className={buttonVariants({ size: "md" })}
              href={tips.page}
              target="_blank"
              rel="noopener noreferrer"
            >
              {tips.action}
            </a>
          </Row>
        </Group>
      )}
      <Section title="Built on">
        <Group>
          {builtOn.map(({ name, what, licence }) => (
            <div key={name} className="flex min-h-10.5 items-center gap-3.5 px-5 py-2.25">
              <span className="w-42.5 shrink-0 text-sm font-semibold">{name}</span>
              <span className="flex-1 text-control text-muted-foreground">{what}</span>
              {licence && <Badge>{licence}</Badge>}
            </div>
          ))}
        </Group>
      </Section>
      <p className="t-help m-0 px-1.5">
        Call of Duty is a registered trademark of Activision Publishing, Inc. CoD2 Unbound is a community
        project and is not affiliated with or endorsed by Activision. No game content is included.
      </p>
    </>
  )
}
