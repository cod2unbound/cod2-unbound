import { cn } from "cn"
import {
  BugIcon,
  ChevronDownIcon,
  ClockIcon,
  CopyIcon,
  DownloadIcon,
  ExternalLinkIcon,
  FileTextIcon,
  FolderIcon,
  GlobeIcon,
  LightbulbIcon,
  LockIcon,
  SettingsIcon,
  SlidersHorizontalIcon,
  UsersIcon,
  LayersIcon,
  XIcon,
} from "lucide-react"
import { useEffect, useRef, useState } from "react"
import type * as React from "react"

import type { Launcher } from "@/app-state"
import { useConfirm } from "@/components/confirm"
import { Banner, GameName, Group, Mark, Row, Section, Status } from "@/components/parts"
import { Button, buttonVariants } from "@/components/ui/button"
import { Dialog, DialogClose, DialogContent, DialogDescription, DialogFooter, DialogTitle } from "@/components/ui/dialog"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuGroup,
  DropdownMenuItem,
  DropdownMenuLabel,
  DropdownMenuRadioGroup,
  DropdownMenuRadioItem,
  DropdownMenuShortcut,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import { Input } from "@/components/ui/input"
import { Switch } from "@/components/ui/switch"
import { Tabs, TabsContent, TabsList, TabsTrigger } from "@/components/ui/tabs"
import { ToggleGroup, ToggleGroupItem } from "@/components/ui/toggle-group"
import { dialogFooter, dialogPanel, dialogText, dialogTitle, fieldInput, sheetButton, sheetHead, sheetPanel, sheetProminent, sheetSymbol, paneContent, paneList, paneTab, segmentGroup, segmentItem, switchLook } from "@/components/controls"
import { checkFiles, type FileStatus } from "@/lib/game-files"
import { type DownloadReview, type ServerArchive, downloadSize, persistence, reviewDownloads, trimDownloads } from "@/lib/game-data.ts"
import { profileCopy, resetProfileConfig, type PlayerConfig } from "@/lib/profile-config"
import { maskKey, validKey } from "@/lib/key.ts"
import { colourRuns } from "@/lib/names"
import { downloadLimits, limitName } from "@/lib/settings.ts"
import { useStore } from "@/lib/use-store"


export const panes = [
  { id: "general", label: "General", icon: SettingsIcon },
  { id: "config", label: "Config", icon: SlidersHorizontalIcon },
  { id: "data", label: "Game Data", icon: FolderIcon },
  { id: "privacy", label: "Privacy", icon: LockIcon },
  { id: "updates", label: "Updates", icon: DownloadIcon },
  { id: "about", label: "About", icon: LightbulbIcon },
] as const

/* Settings, opened over the page as a dialog: the Mac settings window's panes for a browser tab. Changes apply as
   they are made, as on the Mac. */
export function SettingsDialog({ launcher }: { launcher: Launcher }) {
  const page = useStore(launcher.page)
  const close = () => {
    launcher.previewTheme(null)
    launcher.page.set({ settingsOpen: false })
  }
  return (
    <Dialog open={page.settingsOpen} onOpenChange={open => { if (!open) close() }}>
      <DialogContent
        showCloseButton={false}
        className={cn(
          dialogPanel,
          "block w-[900px] max-w-[calc(100vw-32px)] overflow-hidden rounded-(--radius-window) bg-background shadow-[0_0_0_1px_rgb(255_255_255/0.08),0_40px_90px_rgb(0_0_0/0.5)] in-data-[theme=light]:shadow-[0_0_0_1px_rgb(0_0_0/0.06),0_40px_90px_rgb(60_50_20/0.25)]"
        )}
      >
        <SettingsBody launcher={launcher} pane={page.settingsPane} onPane={pane => launcher.page.set({ settingsPane: pane })} onClose={close} />
      </DialogContent>
    </Dialog>
  )
}

export function SettingsBody({
  launcher,
  pane,
  onPane,
  onClose,
}: {
  launcher: Launcher
  pane: string
  onPane: (pane: string) => void
  onClose: () => void
}) {
  const title = panes.find(item => item.id === pane)?.label ?? "General"
  return (
    <Tabs value={pane} onValueChange={value => onPane(String(value))} className="max-h-[calc(100vh-32px)] gap-0">
      <div className="relative flex flex-col items-center gap-2.5 border-b border-separator px-4 pt-4 pb-3">
        <Button variant="icon" size="icon" className="absolute top-2.5 right-3" aria-label="Close Settings" onClick={onClose}>
          <XIcon aria-hidden className="size-3.5" />
        </Button>
        <DialogTitle className={cn(dialogTitle, "text-[13px] font-semibold text-muted-foreground")}>{title}</DialogTitle>
        <TabsList aria-label="Settings" className={paneList}>
          {panes.map(item => (
            <TabsTrigger key={item.id} value={item.id} className={paneTab}>
              <item.icon aria-hidden strokeWidth={1.5} />
              {item.label}
            </TabsTrigger>
          ))}
        </TabsList>
      </div>
      <div className="flex min-h-0 flex-col gap-5 overflow-y-auto px-7 pt-5 pb-[26px]">
        <TabsContent value="general" className={paneContent}><General launcher={launcher} /></TabsContent>
        <TabsContent value="config" className={paneContent}><Config launcher={launcher} /></TabsContent>
        <TabsContent value="data" className={paneContent}><GameData launcher={launcher} onClose={onClose} /></TabsContent>
        <TabsContent value="privacy" className={paneContent}><Privacy launcher={launcher} onClose={onClose} /></TabsContent>
        <TabsContent value="updates" className={paneContent}><Updates launcher={launcher} /></TabsContent>
        <TabsContent value="about" className={paneContent}><About launcher={launcher} /></TabsContent>
      </div>
    </Tabs>
  )
}

function useSettings(launcher: Launcher) {
  return useStore(launcher.settings, () => launcher.settings.preferences)
}

/* One choice of a few, as the registry's toggle group: choosing the chosen segment again keeps it chosen. */
function Choice<Value extends string>({
  options,
  value,
  onValueChange,
  ...props
}: {
  "aria-label": string
  options: readonly { value: Value; label: string }[]
  value: Value
  onValueChange: (value: Value) => void
}) {
  return (
    <ToggleGroup
      {...props}
      className={segmentGroup}
      value={[value]}
      onValueChange={next => { if (next[0]) onValueChange(next[0] as Value) }}
    >
      {options.map(option => (
        <ToggleGroupItem key={option.value} value={option.value} className={segmentItem}>
          {option.label}
        </ToggleGroupItem>
      ))}
    </ToggleGroup>
  )
}

function General({ launcher }: { launcher: Launcher }) {
  const { settings, paired } = launcher
  const preferences = useSettings(launcher)
  const pageSettings = useStore(settings, () => settings.page)
  const [name, setName] = useState(preferences.name)
  const [problem, setProblem] = useState("")
  useEffect(() => setName(preferences.name), [preferences.name])
  const save = (patch: Partial<typeof settings.preferences>, page = settings.page) => {
    try {
      settings.save({ ...settings.preferences, ...patch }, undefined, page)
      setProblem("")
      return true
    } catch (error) {
      setProblem((error as Error).message)
      return false
    }
  }
  const saveName = () => {
    if (name.trim() !== preferences.name) save({ name: name.trim() })
  }
  return (
    <>
      <Section title="Player">
        <Group>
          <Row
            title="Name other players see"
            detail={
              name.trim() ? (
                <>
                  Shows as <GameName runs={colourRuns(name.trim())} className="font-semibold text-foreground" />.{" "}
                  <AddColours onAdd={code => { const next = (name + code).slice(0, 31); setName(next); save({ name: next.trim() }) }} /> Given to the
                  game each time it starts, so loading a config never changes it.
                </>
              ) : (
                "Blank uses the name in your game profile. Given to the game each time it starts, so loading a config never changes it."
              )
            }
          >
            <Input
              className={cn(fieldInput, "w-[260px]")}
              value={name}
              maxLength={31}
              autoComplete="off"
              placeholder="Use game profile"
              aria-label="In-game name"
              aria-invalid={!!problem || undefined}
              onChange={event => setName(event.target.value)}
              onBlur={saveName}
              onKeyDown={event => { if (event.key === "Enter") saveName() }}
            />
          </Row>
        </Group>
        {problem && <p role="alert" className="t-help px-1.5 pt-2 text-negative">{problem}</p>}
      </Section>
      <Section title="Game">
        <Group>
          {paired && (
            <Row title="Game version" detail="CoD2x joins both versions. If you choose Original, you’ll be asked before switching to CoD2x for a server.">
              <Choice
                aria-label="Game version"
                value={preferences.preferExtended ? "cod2x" : "stock"}
                onValueChange={value => save({ preferExtended: value === "cod2x" })}
                options={[{ value: "cod2x", label: "CoD2x 1.4.6.8" }, { value: "stock", label: "Original 1.3" }]}
              />
            </Row>
          )}
          <Row
            title="Open the game"
            detail="Full screen gives the game the whole screen. In browsers that allow it, it also gives the game the keys a browser otherwise keeps for itself."
          >
            <Choice
              aria-label="Open the game"
              value={preferences.display}
              onValueChange={value => save({ display: value })}
              options={[{ value: "fullscreen", label: "Full Screen" }, { value: "window", label: "In This Tab" }]}
            />
          </Row>
          <Row title="Graphics" detail="The game’s own two ways of drawing. DirectX 7 is the lighter one, kept for older graphics cards.">
            <Choice
              aria-label="Graphics"
              value={preferences.renderer}
              onValueChange={value => save({ renderer: value })}
              options={[{ value: "dx9", label: "DirectX 9" }, { value: "dx7", label: "DirectX 7" }]}
            />
          </Row>
        </Group>
      </Section>
      <Section
        title="This page"
        foot="Mouse, brightness, network, HUD and sound are set in the game’s own options, which Launch opens. They travel with your config."
      >
        <Group>
          <Row title="Appearance">
            <Choice
              aria-label="Appearance"
              value={pageSettings.appearance}
              onValueChange={value => save({}, { ...settings.page, appearance: value })}
              options={[{ value: "system", label: "Match System" }, { value: "light", label: "Light" }, { value: "dark", label: "Dark" }]}
            />
          </Row>
          <Row
            title="Refresh the server list when Servers opens"
            detail={pageSettings.autoRefresh ? "On, opening Servers contacts the relay and checks listed servers." : "Off, nothing is contacted until you press Refresh."}
          >
            <Switch
              className={switchLook}
              aria-label="Refresh the server list when Servers opens"
              checked={pageSettings.autoRefresh}
              onCheckedChange={value => save({}, { ...settings.page, autoRefresh: value })}
            />
          </Row>
        </Group>
      </Section>
    </>
  )
}

const gameColours = [
  ["1", "Red", "bg-game-red"], ["2", "Green", "bg-game-green"], ["3", "Yellow", "bg-game-yellow"], ["4", "Blue", "bg-game-blue"],
  ["5", "Cyan", "bg-game-cyan"], ["6", "Pink", "bg-game-violet"], ["7", "White, back to normal", "bg-heading"],
] as const

/* The game's colour codes as a menu: each one adds its code to the end of the name, so the colour starts there. */
function AddColours({ onAdd }: { onAdd: (code: string) => void }) {
  return (
    <DropdownMenu>
      <DropdownMenuTrigger className="cursor-pointer text-link outline-none hover:underline focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-ring/75">
        Add colours…
      </DropdownMenuTrigger>
      <DropdownMenuContent className="min-w-[230px]">
        <DropdownMenuGroup>
          <DropdownMenuLabel>Colour from here on</DropdownMenuLabel>
          {gameColours.map(([code, label, swatch]) => (
            <DropdownMenuItem key={code} onClick={() => onAdd("^" + code)}>
              <i aria-hidden className={cn("block size-3 rounded-full", swatch)} />
              {label}
              <DropdownMenuShortcut className="font-mono">^{code}</DropdownMenuShortcut>
            </DropdownMenuItem>
          ))}
        </DropdownMenuGroup>
      </DropdownMenuContent>
    </DropdownMenu>
  )
}

function Config({ launcher }: { launcher: Launcher }) {
  const { settings } = launcher
  useSettings(launcher)
  const input = useRef<HTMLInputElement>(null)
  const [problem, setProblem] = useState("")
  const [review, setReview] = useState("")
  const confirm = useConfirm()
  const [resetting, setResetting] = useState(false)
  const [copying, setCopying] = useState(false)
  const [notice, setNotice] = useState("")
  let pending: PlayerConfig | null = null
  let unreadable = false
  try { pending = settings.pending() } catch { unreadable = true }
  const configName = settings.page.configName
  const reset = async () => {
    setProblem("")
    setNotice("")
    setResetting(true)
    try {
      const removed = await resetProfileConfig(settings, name => confirm({
        title: "Reset this config?",
        body: `This permanently deletes the saved multiplayer settings and key bindings for “${name}” in both editions. Your launcher choices stay in place.`,
        action: "Reset",
        danger: true,
      }))
      if (removed) {
        setReview("")
        setNotice("The game will load its defaults at the next launch.")
      }
    } catch (error) {
      setProblem(error instanceof Error ? error.message : "Couldn’t reset the saved config.")
    } finally {
      setResetting(false)
    }
  }
  const download = async () => {
    setProblem("")
    setNotice("")
    setCopying(true)
    try {
      const copy = await profileCopy()
      const link = document.createElement("a")
      link.download = "config_mp.cfg"
      link.href = URL.createObjectURL(new Blob([copy.script], { type: "text/plain" }))
      try {
        link.click()
      } finally {
        setTimeout(() => URL.revokeObjectURL(link.href), 30_000)
      }
      const settingsCount = copy.settings === 1 ? "1 setting" : `${copy.settings} settings`
      const bindingsCount = copy.bindings === 1 ? "1 key binding" : `${copy.bindings} key bindings`
      setNotice(`The copy includes ${settingsCount} and ${bindingsCount}.`)
    } catch (error) {
      setProblem(error instanceof Error ? error.message : "Couldn’t read the saved config.")
    } finally {
      setCopying(false)
    }
  }
  const choose = async (file: File | undefined) => {
    if (!file) return
    setProblem("")
    try {
      setNotice("")
      const parsed = await GameConfig.read(file)
      settings.save(settings.preferences, parsed, { ...settings.page, configName: file.name })
      setReview(GameConfig.summary(parsed))
    } catch (error) {
      setProblem((error as Error).message)
    } finally {
      if (input.current) input.current.value = ""
    }
  }
  const clear = () => {
    try {
      settings.cancelImport()
      setReview("")
      setNotice("")
      setProblem("")
    } catch {
      setProblem("Couldn’t cancel the import. Check your browser storage and try again.")
    }
  }
  return (
    <>
      <Section title="Your config" foot="Anything in a loaded file that could carry a key or a password is left out, and the game checks the rest as it would its own.">
        <Group>
          {(pending || unreadable) && (
            <Row
              icon={<FileTextIcon aria-hidden />}
              strong
              title={configName || "Your config"}
              detail={pending ? review || GameConfig.summary(pending) : "Choose the config again."}
            >
              {pending && !review && <Status tone="none" icon={<ClockIcon aria-hidden />}>Loads at next launch</Status>}
              <Button onClick={clear}>Cancel Import</Button>
            </Row>
          )}
          <Row
            icon={<FileTextIcon aria-hidden />}
            strong
            title={pending || unreadable ? "Saved game profile" : configName || "Game profile"}
            detail="Save supported settings and key bindings from your last game. The copy leaves out your name and CD key."
          >
            <Button disabled={copying || resetting} onClick={download}>{copying ? "Reading…" : "Download a Copy"}</Button>
          </Row>
          <Row
            title="Load a config file"
            detail={
              <>
                A <span className="font-mono">.cfg</span> from your disk, such as <span className="font-mono">config_mp.cfg</span> from a PC install. Supported settings and key bindings load at the next launch. Your name and CD key stay as they are.
              </>
            }
          >
            <Button disabled={resetting} onClick={() => input.current?.click()}>Choose File…</Button>
            <input ref={input} type="file" accept=".cfg" hidden aria-hidden tabIndex={-1} onChange={event => choose(event.target.files?.[0])} />
          </Row>
          <Row
            title="Start from the game’s defaults"
            detail={pending || unreadable ? "Cancel the import or launch the game before resetting." : "Reset this profile’s multiplayer settings and key bindings for both editions. Launcher choices still apply."}
          >
            <Button variant="danger" disabled={resetting || copying || !!pending || unreadable} onClick={reset}>Reset…</Button>
          </Row>
        </Group>
        {notice && <p role="status" className="t-help px-1.5 pt-2 text-muted-foreground">{notice}</p>}
        {problem && <p role="alert" className="t-help px-1.5 pt-2 text-negative">{problem}</p>}
      </Section>
      <Section title="From other players">
        <Group>
          <Row icon={<UsersIcon aria-hidden />} strong title="Player Setups" detail="Setups from known players on cod2unbound.com. Each one has a file you can load here.">
            <a className={buttonVariants()} href="https://cod2unbound.com/setups" target="_blank" rel="noopener noreferrer">
              Browse Setups
              <ExternalLinkIcon aria-hidden />
            </a>
          </Row>
        </Group>
      </Section>
      <Banner tone="tip" icon={<LayersIcon aria-hidden />} className="items-center">
        <div className="flex items-center gap-3">
          <span className="flex-1">
            <span className="font-semibold">One config here, not loadouts.</span>
            <br />
            <span className="text-muted-foreground">Several loadouts, the guided editor, key binding pictures and Check-up are in the app.</span>
          </span>
          <a className={buttonVariants()} href="https://cod2unbound.com/download" target="_blank" rel="noopener noreferrer">Get the App</a>
        </div>
      </Banner>
    </>
  )
}

/* Sizes as the boards write them: decimal megabytes and gigabytes. */
const size = (count: number) => (count >= 1e9 ? (count / 1e9).toFixed(2) + " GB" : Math.max(1, Math.round(count / 1e6)) + " MB")
const day = (time: number) => new Date(time).toLocaleDateString("en-GB", { day: "numeric", month: "short" })

function GameData({ launcher, onClose }: { launcher: Launcher; onClose: () => void }) {
  const { settings, paired } = launcher
  const confirm = useConfirm()
  const [files, setFiles] = useState<(FileStatus & { busy?: boolean }) | null>(null)
  const [kept, setKept] = useState("unknown")
  const [downloads, setDownloads] = useState<DownloadReview>({ info: "Checking downloads…", entries: null })
  const [reviewOpen, setReviewOpen] = useState(false)
  const [busy, setBusy] = useState(false)
  const [limit, setLimit] = useState(settings.storedLimit())
  const checking = useRef<object | null>(null)
  const reviewing = useRef<object | null>(null)
  const direct = document.body.dataset.storage === "direct"
  const run = async (verify: boolean) => {
    const current = (checking.current = {})
    setFiles({ text: "Checking saved files…", state: "none", bytes: 0, folderBytes: 0, busy: true })
    const result = await checkFiles(verify, paired, () => checking.current === current)
    if (result && checking.current === current) setFiles(result)
  }
  // The downloads list, read when the pane opens and again after a removal.
  const review = async (remove?: ServerArchive) => {
    const current = (reviewing.current = {})
    setBusy(true)
    const result = await reviewDownloads(remove, () => reviewing.current === current)
    if (reviewing.current !== current) return
    setDownloads(result)
    setBusy(false)
  }
  useEffect(() => {
    run(false)
    review()
    persistence().then(setKept)
    return () => { checking.current = reviewing.current = null }
  }, [])
  const entries = downloads.entries || []
  const total = entries.reduce((sum, entry) => sum + entry.bytes, 0)
  const count = (n: number) => n + (n === 1 ? " file" : " files")
  const removeOne = async (entry: ServerArchive) => {
    if (await confirm({ title: `Remove “${entry.handle.name}”?`, body: `${downloadSize(entry.bytes)}, for both game versions. A server that needs it downloads it again when you join.`, action: "Remove", danger: true }))
      review(entry)
  }
  const removeAll = async () => {
    if (!entries.length || !await confirm({ title: `Remove all ${count(entries.length)}?`, body: `${downloadSize(total)}, for both game versions. A server that needs one downloads it again when you join.`, action: "Remove All", danger: true })) return
    for (const entry of entries) {
      const current = (reviewing.current = {})
      const result = await reviewDownloads(entry, () => reviewing.current === current)
      if (reviewing.current !== current) return
      setDownloads(result)
      if (!result.entries && result.info !== "No downloaded maps or mods.") break
    }
  }
  const chooseLimit = async (value: number) => {
    if (value === limit) return
    if (value) {
      // Oldest first: what would go now to fit under the new limit.
      let excess = total - value * 1024 * 1024
      const going = entries.filter(entry => excess > 0 && entry.bytes > 0 && (excess -= entry.bytes, true))
      const now = going.length
        ? `They take ${downloadSize(total)} now. This removes the ${going.length === 1 ? "oldest" : going.length + " oldest"} now, ${downloadSize(going.reduce((sum, entry) => sum + entry.bytes, 0))}.`
        : `They take ${downloadSize(total)} now, so nothing is removed yet.`
      if (!await confirm({
        title: `Keep server downloads under ${limitName(value)}?`,
        body: `${now} Past ${limitName(value)}, the oldest are removed each time this page opens, and a server you join downloads what it needs again.`,
        action: "Set Limit",
      })) return
    }
    settings.save(settings.preferences, undefined, { ...settings.page, downloadLimit: value })
    setLimit(value)
    const notice = await trimDownloads(() => settings.storedLimit())
    if (notice) launcher.page.set({ notice })
    review()
  }
  const removeTitle = files && files.bytes > files.folderBytes ? "Remove imported game files" : "Remove the game files"
  const removeDetail = files && files.folderBytes > 0
    ? `Frees ${size(files.folderBytes)}. Your config and CD key stay. ` + (files.bytes > files.folderBytes
      ? "Game files saved from this site stay too."
      : "To play again, setup asks for the files once more.")
    : ""
  const removeFiles = async () => {
    if (!files?.folderBytes || !await confirm({ title: removeTitle + " from this browser?", body: removeDetail, action: "Remove", danger: true })) return
    try {
      await Cod2Fs.clearCache()
      run(false)
    } catch {
      setFiles({ text: "Could not remove the files. Close the game in other tabs and try again.", state: "bad", bytes: 0, folderBytes: 0 })
    }
  }
  const downloadsDetail = downloads.entries
    ? `${count(entries.length)} · ${downloadSize(total)}, from servers you joined. Both game versions share them.`
    : downloads.info === "No downloaded maps or mods."
      ? "None yet. Maps and mods from servers you join are kept here, for both game versions."
      : downloads.info
  return (
    <>
      <Section title="Game files">
        <Group>
          <Row title="Call of Duty 2" detail={<span role="status">{files?.text ?? "Checking saved files…"}</span>}>
            {files?.state === "ok" && <Status>Complete</Status>}
            {files?.state === "bad" && <Status tone="bad">Check</Status>}
            <Button disabled={files?.busy} onClick={() => run(true)}>Check Files</Button>
          </Row>
          {!direct && (
            <Row
              title="Kept when space runs low"
              detail={kept === "kept" ? "This browser agreed to keep this site’s files. Without that, a browser may clear them when the disk fills up." :
                kept === "not-kept" ? "This browser may clear the game files when the disk fills up, and setup would then ask for them again. Ask it to keep them." :
                  "This browser does not say whether it keeps this site’s files."}
            >
              {kept === "kept" && <Status>Kept</Status>}
              {kept === "not-kept" && <Status tone="warn">Not kept</Status>}
              {kept === "not-kept" && <Button onClick={() => persistence(true).then(setKept)}>Ask to Keep</Button>}
            </Row>
          )}
          {!direct && files && files.folderBytes > 0 && (
            <Row title={removeTitle} detail={removeDetail}>
              <Button variant="danger" onClick={removeFiles}>Remove…</Button>
            </Row>
          )}
        </Group>
      </Section>
      <Section title="Your files" foot="During a game, downloads can grow past the limit. They’re trimmed the next time this page opens.">
        <Group>
          <Row icon={<DownloadIcon aria-hidden />} title="Server downloads" detail={<span role="status">{downloadsDetail}</span>}>
            <Button aria-haspopup="dialog" disabled={busy && !downloads.entries} onClick={() => { setReviewOpen(true); review() }}>Review…</Button>
          </Row>
          <Row title="Download storage limit" detail="When downloads grow past it, the oldest maps and mods are removed each time this page opens.">
            <DropdownMenu>
              <DropdownMenuTrigger className={cn(buttonVariants(), "gap-2 pr-2.5")} aria-label={`Download storage limit, ${limit ? limitName(limit) : "keep all"}`}>
                {limit ? limitName(limit) : "Keep All"}
                <ChevronDownIcon aria-hidden className="size-3 text-muted-foreground" />
              </DropdownMenuTrigger>
              <DropdownMenuContent align="end">
                <DropdownMenuRadioGroup value={String(limit)} onValueChange={value => chooseLimit(Number(value))}>
                  <DropdownMenuRadioItem value="0" closeOnClick>Keep All</DropdownMenuRadioItem>
                  {downloadLimits.map(value => <DropdownMenuRadioItem key={value} value={String(value)} closeOnClick>{limitName(value)}</DropdownMenuRadioItem>)}
                </DropdownMenuRadioGroup>
              </DropdownMenuContent>
            </DropdownMenu>
          </Row>
        </Group>
      </Section>
      <Section foot="Clearing this site’s data in your browser’s own settings removes everything on this page, and the CD key.">
        <Group>
          <Row title="Set up again" detail="Walks through game files and CD key once more. Your config stays. You can cancel at any step.">
            <Button onClick={() => { onClose(); launcher.setup.open() }}>Set Up Again…</Button>
          </Row>
        </Group>
      </Section>
      <Dialog open={reviewOpen} onOpenChange={setReviewOpen}>
        <DialogContent showCloseButton={false} className={cn(dialogPanel, sheetPanel, "top-[70px] z-[55] w-[640px] translate-y-0")}>
          <div className={sheetHead}>
            <span className={sheetSymbol}><DownloadIcon aria-hidden /></span>
            <div className="flex flex-col gap-1">
              <DialogTitle className={cn(dialogTitle, "text-[17px] font-[650]")}>Server downloads</DialogTitle>
              <DialogDescription className={dialogText}>
                Maps and mods the game downloaded from servers you joined, oldest first. If a server needs one again, the game downloads it again.
              </DialogDescription>
            </div>
          </div>
          {downloads.entries ? (
            <div className="flex flex-col">
              <div role="row" className={cn(reviewGrid, "px-4 pb-2 text-[11px] font-semibold text-tertiary")}>
                <span role="columnheader">Folder</span>
                <span role="columnheader">Name</span>
                <span role="columnheader" className="text-right">Size</span>
                <span role="columnheader">Downloaded</span>
                <span />
              </div>
              <div role="table" aria-label="Server downloads" className="max-h-[320px] overflow-y-auto rounded-crate border border-input bg-muted">
                {entries.map(entry => (
                  <div key={entry.path} role="row" className={cn(reviewGrid, "min-h-10 border-b border-separator px-4 py-1.5 last:border-b-0")}>
                    <span role="cell" className="truncate text-[13px] text-muted-foreground">{entry.folders.join("/")}</span>
                    <span role="cell" className="truncate text-[13px]">{entry.handle.name}</span>
                    <span role="cell" className="t-help text-right tabular-nums">{downloadSize(entry.bytes)}</span>
                    <span role="cell" className="t-help tabular-nums">{day(entry.time)}</span>
                    <span role="cell" className="text-right">
                      <Button size="sm" className={sheetButton} aria-haspopup="dialog" aria-label={`Remove ${entry.handle.name}`} disabled={busy} onClick={() => removeOne(entry)}>
                        Remove…
                      </Button>
                    </span>
                  </div>
                ))}
              </div>
            </div>
          ) : (
            <p role="status" className="t-sub m-0 px-1.5">{downloads.info === "No downloaded maps or mods." ? "No maps or mods downloaded yet." : downloads.info}</p>
          )}
          {downloads.entries && (
            <span className="t-help px-1.5">{count(entries.length)}, {downloadSize(total)}. Both game versions share them. Removing one deletes it from this browser.</span>
          )}
          <DialogFooter className={dialogFooter}>
            <Button size="md" variant="danger" className={cn(sheetButton, "mr-auto")} disabled={!entries.length || busy} onClick={removeAll}>Remove All…</Button>
            <DialogClose render={<Button size="md" variant="prominent" className={sheetProminent} />}>Done</DialogClose>
          </DialogFooter>
        </DialogContent>
      </Dialog>
    </>
  )
}

const reviewGrid = "grid grid-cols-[108px_minmax(0,1fr)_64px_72px_82px] items-center gap-3"

function Privacy({ launcher, onClose }: { launcher: Launcher; onClose: () => void }) {
  const confirm = useConfirm()
  const [stored, setStored] = useState<string | null>(null)
  const [problem, setProblem] = useState("")
  const keys = useRef(typeof PlayerKeyStore === "undefined" ? null : new PlayerKeyStore())
  useEffect(() => {
    keys.current?.load().then((key: string) => setStored(key && validKey(key) ? key.slice(-4) : ""), () => setStored(""))
  }, [])
  const forget = async () => {
    if (!await confirm({ title: "Forget your CD key?", body: "It’s removed from this browser. The game asks for it again before you play online.", action: "Forget Key", danger: true })) return
    try {
      await keys.current?.forget()
      setStored("")
    } catch { setProblem("Could not remove the key from this browser’s storage.") }
  }
  const contacts = [
    ["This site", "This page and its files."],
    ["The CoD2 Unbound relay", "A browser cannot send the game’s own kind of traffic, so everything the game sends goes through the relay, which passes it on. It sees where each message is going. It keeps no record of your key, your name or the servers you join."],
    ["Master servers", "Through the relay: Activision’s and the CoD2x project’s, asked for server addresses when the server list refreshes, on the Servers page or in the game."],
    ["Activision’s key server", "Through the relay, when the game checks your key for online play, as the original game does: your CD key, a hash of it and your anonymous-play setting."],
    ["Game servers", "Through the relay. Servers in the list are asked for their status when it refreshes. A server you join gets your player name, a hash of your CD key, game settings and a server password if used. It sees the relay’s network address, not yours."],
    ["Addresses a server names", "A server can name a web address for the game to download maps and mods from. These are fetched through the relay as well."],
    ["The CoD2x project", "With CoD2x, its own update check each time the game’s menu opens, through the relay."],
  ]
  return (
    <>
      <Section title="CD key">
        <Group>
          <Row title="Your key" detail={<span className="font-mono">{stored ? maskKey(stored) : stored === "" ? "No key in this browser. The game asks for it before online play." : "Checking…"}</span>}>
            {stored && <Status>Verified</Status>}
            <Button onClick={() => { onClose(); launcher.setup.open(); launcher.setup.show(2); launcher.setup.replaceKey() }}>{stored ? "Replace…" : "Add…"}</Button>
            {stored && <Button variant="danger" onClick={forget}>Forget Key…</Button>}
          </Row>
          <Row
            icon={<LockIcon aria-hidden />}
            title="How it is kept"
            detail="Encrypted in this browser, locked with a key that only this browser on this computer holds. It is never written into your config, a link or a report, and this page never shows it in full again."
          />
        </Group>
        {problem && <p role="alert" className="t-help px-1.5 pt-2 text-negative">{problem}</p>}
      </Section>
      <Section title="Sharing">
        <Group>
          <Row title="Crash reports and usage data" detail="CoD2 Unbound in the browser sends neither. There is nothing to switch off.">
            <Status tone="none" icon={false}>Never sent</Status>
          </Row>
        </Group>
      </Section>
      <Section title="What CoD2 Unbound contacts">
        <Group>
          {contacts.map(([who, when]) => (
            <div key={who} className="flex min-h-10 items-center gap-3.5 px-5 py-[9px]">
              <span className="w-[190px] shrink-0 text-sm">{who}</span>
              <span className="flex-1 text-[13px] leading-[1.4] text-muted-foreground">{when}</span>
            </div>
          ))}
        </Group>
      </Section>
    </>
  )
}

function Updates({ launcher }: { launcher: Launcher }) {
  const page = useStore(launcher.page)
  const pageSettings = useStore(launcher.settings, () => launcher.settings.page)
  const newer = page.revision === "newer"
  const title = newer ? "A new version of CoD2 Unbound is ready" : page.revision === "failed" ? "Could not check for a newer version" : "This is the newest CoD2 Unbound"
  const sub = page.revision === "checking" ? "Checking this site…" : newer
    ? "Already on this site. Reloading takes a few seconds and keeps your files, config and key."
    : page.revision === "failed" ? "Try again later." : page.revisionTime
      ? `Checked ${page.revisionOnOpen ? "when this page opened, " : ""}today at ${page.revisionTime}.`
      : "Not checked yet."
  return (
    <>
      <div className="flex items-center gap-4 rounded-panel border bg-card px-5 py-4">
        <Mark size={52} />
        <div className="flex min-w-0 flex-1 flex-col gap-[3px]">
          <span className="t-panel">{title}</span>
          <span role="status" className="t-sub">{sub}</span>
        </div>
        {newer && <a className={buttonVariants({ variant: "quiet", size: "md" })} href="https://cod2unbound.com/whats-new" target="_blank" rel="noopener noreferrer">What’s New</a>}
        {newer ? (
          <Button variant="prominent" size="md" onClick={() => location.reload()}>Reload</Button>
        ) : (
          <Button size="md" disabled={page.revision === "checking"} onClick={() => launcher.checkUpdate(true)}>Check Now</Button>
        )}
      </div>
      <Section>
        <Group>
          <Row title="How updates arrive" detail="There is nothing to install. A newer version is fetched when the page opens and takes over on the next reload, never during a game." />
          <Row title="Tell me when a newer version is ready" detail="A line at the top of Home, with Reload.">
            <Switch
              className={switchLook}
              aria-label="Tell me when a newer version is ready"
              checked={pageSettings.newerNotice}
              onCheckedChange={value => launcher.settings.save(launcher.settings.preferences, undefined, { ...launcher.settings.page, newerNotice: value })}
            />
          </Row>
        </Group>
      </Section>
      <Section title="Game versions">
        <Group>
          <Row title="CoD2x 1.4.6.8" detail="The version current CoD2x servers expect. Updates arrive with the page."><Status>Current</Status></Row>
          <Row title="Original 1.3" detail="The final official patch. It doesn’t change."><Status tone="none" icon={false}>Final</Status></Row>
        </Group>
      </Section>
      <a href="https://github.com/cod2unbound/cod2-unbound/releases" target="_blank" rel="noopener noreferrer" className="flex items-center gap-2 pl-1.5 text-[13px]">
        Release notes for every version
        <ExternalLinkIcon aria-hidden className="size-[13px]" />
      </a>
    </>
  )
}

function About({ launcher }: { launcher: Launcher }) {
  const [copied, setCopied] = useState(false)
  const revision = document.body.dataset.revision
  const build = revision && /^[a-f0-9]{64}$/.test(revision) ? revision : null
  const info = () =>
    ["CoD2 Unbound in the browser", "Launcher " + (build || "unknown"),
      "Game versions: " + (launcher.paired ? "CoD2x 1.4.6.8 and Original 1.3" : launcher.edition), navigator.userAgent].join("\n")
  const facts = [
    { k: "Game versions", v: launcher.paired ? "CoD2x 1.4.6.8 · Original 1.3" : launcher.edition === "CoD2x" ? "CoD2x 1.4.6.8" : "Original 1.3", d: launcher.paired ? "Both included" : "This site’s version" },
    { k: "Requires", v: "A current desktop browser", d: "With a keyboard and a mouse" },
    { k: "Also for", v: "Mac and Windows", d: "As an app, with loadouts and hosting" },
  ]
  const link = (href: string, icon: React.ReactNode, label: string) => (
    <a className={buttonVariants({ size: "md" })} href={href} target="_blank" rel="noopener noreferrer">{icon}{label}</a>
  )
  return (
    <>
      <div className="flex items-center gap-[22px] px-1 pt-1">
        <Mark size={112} />
        <div className="flex min-w-0 flex-1 flex-col gap-2">
          <span className="stencil text-[50px] text-heading">CoD2 Unbound</span>
          <span className="flex items-center gap-2">
            <span className="text-sm text-muted-foreground">{build ? `Build ${build.slice(0, 8)}, in your browser` : "In your browser"}</span>
            <Button size="sm" onClick={() => navigator.clipboard?.writeText(info()).then(() => setCopied(true), () => {})}>
              <CopyIcon aria-hidden />
              {copied ? "Copied" : "Copy Version Info"}
            </Button>
          </span>
          <p className="t-sub m-0 max-w-[520px]">Call of Duty 2 multiplayer, on every platform. Free and open source. You bring your own copy of the game.</p>
        </div>
      </div>
      <div className="grid grid-cols-3 rounded-panel border bg-card">
        {facts.map((fact, index) => (
          <div key={fact.k} className={cn("flex flex-col gap-[5px] px-5 py-3.5", index && "border-l border-separator")}>
            <span className="t-label">{fact.k}</span>
            <span className="text-sm font-semibold">{fact.v}</span>
            <span className="t-help">{fact.d}</span>
          </div>
        ))}
      </div>
      <div className="flex flex-wrap items-center gap-2">
        {link("https://cod2unbound.com/whats-new", <FileTextIcon aria-hidden />, "Release Notes")}
        {link("https://cod2unbound.com", <GlobeIcon aria-hidden />, "Website")}
        {link("https://github.com/cod2unbound/cod2-unbound/issues", <BugIcon aria-hidden />, "Report a Problem…")}
        <div className="flex-1" />
        {link("https://cod2unbound.com/download", <DownloadIcon aria-hidden />, "Get the App")}
      </div>
      <p className="t-help m-0 px-1.5">
        Call of Duty is a registered trademark of Activision Publishing, Inc. CoD2 Unbound is a community project and is not affiliated with or endorsed by
        Activision. No game content is included.
      </p>
    </>
  )
}
