import { useEffect, useLayoutEffect, useState, useSyncExternalStore } from "react"

import type { Launcher } from "@/app-state"
import { ConfigsDoor } from "@/components/configs-door"
import { ConfirmProvider } from "@/components/confirm"
import { useCommands } from "@/components/commands"
import { NewsSheet, ReportSheet, ShortcutsSheet } from "@/components/help"
import { Home } from "@/components/home"
import { HostingPage } from "@/components/hosting"
import { JumpPalette } from "@/components/jump"
import { KeySheet } from "@/components/key-sheet"
import { LibraryDoor } from "@/components/library-door"
import { PhoneNotice } from "@/components/phone"
import { Servers } from "@/components/servers"
import { SettingsDialog } from "@/components/settings"
import { AcknowledgementsSheet } from "@/components/acknowledgements"
import { LogSheet, ProblemReportSheet } from "@/components/problem-report"
import { QuestionSheet } from "@/components/questions"
import { CantRun, SetupPage } from "@/components/setup"
import { StartCard, type StartState } from "@/components/start-card"
import { TopBar } from "@/components/top-bar"
import type { WatchedRecording } from "@/lib/env"
import { useStore } from "@/lib/use-store"

function useLight() {
  return useSyncExternalStore(
    listener => {
      const observer = new MutationObserver(listener)
      observer.observe(document.documentElement, { attributes: true, attributeFilter: ["data-theme"] })
      return () => observer.disconnect()
    },
    () => document.documentElement.dataset.theme === "light"
  )
}

/* The faint contour lines behind the server list, as drawn. */
function Contours() {
  return (
    <svg width="1440" height="900" viewBox="0 0 1440 900" aria-hidden className="pointer-events-none absolute inset-bs-0 inset-s-0 -translate-x-57.5 opacity-50">
      <g fill="none" stroke="var(--accent)" strokeOpacity="0.07" strokeWidth="1.2">
        <path d="M260 120 C 420 60 620 90 760 150 S 1100 260 1440 180" />
        <path d="M260 170 C 430 110 610 140 770 200 S 1110 310 1440 230" />
        <path d="M260 225 C 440 165 600 195 780 255 S 1120 365 1440 285" />
        <path d="M260 285 C 450 225 590 255 790 315 S 1130 425 1440 345" />
        <path d="M980 520 C 1060 470 1180 470 1240 520 S 1300 640 1210 680 S 1010 640 980 520Z" />
      </g>
    </svg>
  )
}

/* The page as a whole: Home, Servers, Library or Configs under the top bar, Settings over them, setup over everything on a first
   visit, and the starting card after Launch. */
export function App({ launcher, start }: { launcher: Launcher; start?: { state: StartState; leave: (setup?: boolean) => void } }) {
  const light = useLight()
  const page = useStore(launcher.page)
  const servers = useStore(launcher.servers)
  const hosting = useStore(launcher.hosting)
  const setup = useStore(launcher.setup)
  const pageSettings = useStore(launcher.settings, () => launcher.settings.page)
  const [starting, setStarting] = useState<StartState | null>(null)
  const [stopped, setStopped] = useState(() => {
    try { return !!sessionStorage.getItem(GameLaunch.scope + "stopped") } catch { return false }
  })
  const notice = servers.notice || page.notice
  useEffect(() => {
    if (!notice) return
    const timer = setTimeout(() => { launcher.page.set({ notice: "" }); launcher.servers.notify("") }, 8000)
    return () => clearTimeout(timer)
  }, [notice])

  // Paint the card before navigating. Dismissing it cancels either pending frame.
  useLayoutEffect(() => {
    if (!starting) return
    let frame = requestAnimationFrame(() => {
      frame = requestAnimationFrame(() => {
        const { watching } = launcher.page.state
        launcher.page.set({ watching: null })
        if (watching) launcher.servers.watch(watching)
        else launcher.servers.start(null)
        if (launcher.servers.state.notice) setStarting(null)
      })
    })
    return () => cancelAnimationFrame(frame)
  }, [launcher, starting])

  const dismissStopped = () => {
    setStopped(false)
    try { sessionStorage.removeItem(GameLaunch.scope + "stopped") } catch { /* Nothing to forget. */ }
  }
  const launch = () => {
    dismissStopped()
    setStarting({ progress: 0 })
  }
  const watch = (recording: WatchedRecording) => {
    launcher.page.set({ watching: recording })
    launch()
  }
  const busy = !!start || !!starting || setup.open || launcher.phone || !!launcher.unsupported
  const go = useCommands(launcher, { enabled: !busy, launch })

  if (launcher.phone && !start) return <PhoneNotice light={light} />
  if (launcher.unsupported && !start) return <CantRun checks={launcher.unsupported} light={light} />

  const onHosting = hosting.open && !start
  const onServers = (!!servers.page || onHosting) && !start
  const onConfigs = page.page === "configs" && !start
  const onLibrary = page.page === "library" && !start
  const current = page.settingsOpen ? "settings" : onServers ? "servers" : onLibrary ? "library" : onConfigs ? "configs" : "home"
  const top = (
    <TopBar
      current={current}
      newer={page.newer && pageSettings.newerNotice && !start}
      onSettings={() => launcher.openSettings()}
      onSheet={sheet => launcher.page.set({ sheet })}
      onReload={() => location.reload()}
    />
  )
  const cardState = start?.state ?? starting
  const closeSheet = () => launcher.page.set({ sheet: null })
  return (
    <ConfirmProvider>
      {onServers ? (
        // Setup can open over Servers too, when a join link is the first visit: nothing behind it takes focus.
        <div
          className={`relative flex h-screen flex-col overflow-hidden ${!onHosting && servers.rows.length && !servers.invite ? "min-h-120" : "min-h-150"}`}
          inert={!!cardState || setup.open}
        >
          <Contours />
          {top}
          <div className="min-h-0 flex-1">
            {onHosting
              ? <HostingPage hosting={launcher.hosting} />
              : <Servers browser={launcher.servers} settings={launcher.settings} paired={launcher.paired} />}
          </div>
        </div>
      ) : onLibrary ? (
        <div className="relative flex h-screen min-h-150 flex-col overflow-hidden" inert={!!cardState || setup.open}>
          {top}
          <LibraryDoor onWatch={watch} />
        </div>
      ) : onConfigs ? (
        <div className="relative flex h-screen min-h-150 flex-col overflow-hidden" inert={!!cardState || setup.open}>
          <Contours />
          {top}
          <ConfigsDoor launcher={launcher} />
        </div>
      ) : (
        <Home
          launcher={launcher}
          light={light}
          onLaunch={launch}
          stopped={stopped && !start}
          onDismissStopped={dismissStopped}
          inert={!!cardState || setup.open}
        >
          {top}
        </Home>
      )}
      <SettingsDialog launcher={launcher} />
      {page.sheet === "jump" && <JumpPalette launcher={launcher} onClose={closeSheet} onGo={go} />}
      {page.sheet === "shortcuts" && <ShortcutsSheet onClose={closeSheet} />}
      {page.sheet === "news" && <NewsSheet launcher={launcher} onClose={closeSheet} />}
      {page.sheet === "report" && <ReportSheet launcher={launcher} onClose={closeSheet} />}
      {page.sheet === "key" && <KeySheet launcher={launcher} onClose={closeSheet} />}
      {page.sheet === "saveReport" && <ProblemReportSheet launcher={launcher} overDialog={page.settingsOpen} onClose={closeSheet} />}
      {page.sheet === "log" && <LogSheet overDialog={page.settingsOpen} onClose={closeSheet} onReport={() => launcher.page.set({ sheet: "saveReport" })} />}
      {page.sheet === "acknowledgements" && <AcknowledgementsSheet overDialog={page.settingsOpen} onClose={closeSheet} />}
      {(page.sheet === "crash" || page.sheet === "usage") && (
        <QuestionSheet key={page.sheet} launcher={launcher} question={page.sheet} onClose={() => launcher.asked()} />
      )}
      {setup.open && !start && <SetupPage launcher={launcher} light={light} link={servers.waiting} />}
      {cardState && (
        <StartCard
          state={cardState}
          onCancel={() => {
            if (start) start.leave()
            else setStarting(null)
          }}
          onSetup={start ? () => start.leave(true) : undefined}
        />
      )}
      {notice && !cardState && (
        <output role="alert" className="glass fixed inset-be-6 inset-s-1/2 z-30 max-w-180 -translate-x-1/2 rounded-capsule px-4.5 py-2.5 text-control">
          {notice}
        </output>
      )}
    </ConfirmProvider>
  )
}
