import { cn } from "cn"
import { useEffect, useLayoutEffect, useState } from "react"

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
import { AllowReportsSheet } from "@/components/report-blocked"
import { SettingsDialog } from "@/components/settings"
import { AcknowledgementsSheet } from "@/components/acknowledgements"
import { LogSheet, ProblemReportSheet } from "@/components/problem-report"
import { QuestionSheet } from "@/components/questions"
import { CantRun, SetupPage } from "@/components/setup"
import { StartCard } from "@/components/start-card"
import { TopBar } from "@/components/top-bar"
import type { WatchedRecording } from "@/lib/env"
import type { StartState } from "@/lib/start-card.ts"
import { useLight } from "@/lib/use-light"
import { useStore } from "@/lib/use-store"

/* The faint contour lines behind the server list, as drawn. */
function Contours() {
  return (
    <svg
      width="1440"
      height="900"
      viewBox="0 0 1440 900"
      aria-hidden
      className="pointer-events-none absolute inset-bs-0 inset-s-0 -translate-x-57.5 opacity-50"
    >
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

/* A reload ends a server that runs beside the page, and its players with it. */
function reloadAsk(hosting: Launcher["hosting"]) {
  const server = hosting.running(),
    players = hosting.state.live?.host.players.filter((player) => !player.host).length ?? 0
  return (
    server &&
    hosting.state.live && {
      title: `Stop “${server.name}” and reload?`,
      body: `${players ? `${players === 1 ? "1 player is" : `${players} players are`} on it and will be disconnected. ` : ""}The server stays stopped after the reload. Start it again in Servers › Hosting.`,
      action: "Stop and Reload",
      danger: true,
    }
  )
}

/* The page as a whole: Home, Servers, Library or Configs under the top bar, Settings over them, setup over everything on a first
   visit, and the starting card after Launch. */
export function App({
  launcher,
  start,
}: {
  launcher: Launcher
  start?: { state: StartState; leave: (setup?: StartState["offerSetup"]) => void }
}) {
  const light = useLight()
  const page = useStore(launcher.page)
  const servers = useStore(launcher.servers)
  const hosting = useStore(launcher.hosting)
  const setup = useStore(launcher.setup)
  const { stopper } = useStore(launcher.crashes)
  const pageSettings = useStore(launcher.settings, () => launcher.settings.page)
  const [starting, setStarting] = useState<StartState | null>(null)
  const [stopped, setStopped] = useState(() => {
    try {
      return sessionStorage.getItem(GameLaunch.scope + "stopped")
    } catch {
      return null
    }
  })
  const notice = servers.notice || page.notice
  useEffect(() => {
    if (!notice) {
      return
    }
    const timer = setTimeout(() => {
      launcher.page.set({ notice: "" })
      launcher.servers.notify("")
    }, 8000)
    return () => clearTimeout(timer)
  }, [launcher, notice])

  // Paint the card before navigating. Dismissing it cancels either pending frame.
  useLayoutEffect(() => {
    if (!starting) {
      return
    }
    let frame = requestAnimationFrame(() => {
      frame = requestAnimationFrame(() => {
        const { watching } = launcher.page.state
        launcher.page.set({ watching: null })
        if (watching) {
          launcher.servers.watch(watching)
        } else {
          launcher.servers.start(null)
        }
        if (launcher.servers.state.notice) {
          setStarting(null)
        }
      })
    })
    return () => cancelAnimationFrame(frame)
  }, [launcher, starting])

  const dismissStopped = () => {
    setStopped(null)
    try {
      sessionStorage.removeItem(GameLaunch.scope + "stopped")
    } catch {
      /* Nothing to forget. */
    }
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

  if (launcher.phone && !start) {
    return <PhoneNotice light={light} />
  }
  if (launcher.unsupported && !start) {
    return <CantRun checks={launcher.unsupported} light={light} />
  }

  const onHosting = hosting.open && !start
  const onServers = (!!servers.page || onHosting) && !start
  const onConfigs = page.page === "configs" && !start
  const onLibrary = page.page === "library" && !start
  const current = page.settingsOpen
    ? "settings"
    : onServers
      ? "servers"
      : onLibrary
        ? "library"
        : onConfigs
          ? "configs"
          : "home"
  const top = (
    <TopBar
      current={current}
      newer={page.newer && pageSettings.newerNotice && !start}
      onSettings={() => launcher.openSettings()}
      onSheet={(sheet) => launcher.page.set({ sheet })}
      onReload={() => location.reload()}
      reloadAsk={reloadAsk(launcher.hosting)}
    />
  )
  const cardState = start?.state ?? starting
  const closeSheet = () => launcher.page.set({ sheet: null })
  return (
    <ConfirmProvider>
      {onServers ? (
        // Setup can open over Servers too, when a join link is the first visit: nothing behind it takes focus.
        <div
          className={`relative flex h-screen flex-col overflow-clip ${!onHosting && servers.rows.length && !servers.invite ? "min-h-120" : "min-h-150"}`}
          inert={!!cardState || setup.open}
        >
          <Contours />
          {top}
          <div className="min-h-0 flex-1">
            {onHosting ? (
              <HostingPage hosting={launcher.hosting} />
            ) : (
              <Servers
                browser={launcher.servers}
                settings={launcher.settings}
                paired={launcher.paired}
                choices={launcher.choices}
                hasLoadouts={page.loadouts.length > 0}
              />
            )}
          </div>
        </div>
      ) : onLibrary ? (
        <div
          className="relative flex h-screen min-h-150 flex-col overflow-clip"
          inert={!!cardState || setup.open}
        >
          {top}
          <LibraryDoor launcher={launcher} onWatch={watch} />
        </div>
      ) : onConfigs ? (
        <div
          className="relative flex h-screen min-h-150 flex-col overflow-clip"
          inert={!!cardState || setup.open}
        >
          <Contours />
          {top}
          <ConfigsDoor launcher={launcher} />
        </div>
      ) : (
        <Home
          launcher={launcher}
          light={light}
          onLaunch={launch}
          stopped={start ? null : stopped}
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
      {page.sheet === "report" && (
        <ReportSheet launcher={launcher} overDialog={page.settingsOpen} onClose={closeSheet} />
      )}
      {page.sheet === "key" && (
        <KeySheet
          launcher={launcher}
          onStored={() => {
            if (stopped === "key") {
              dismissStopped()
            }
          }}
          onClose={closeSheet}
        />
      )}
      {servers.keyJoin && !start && (
        <KeySheet
          launcher={launcher}
          joining={
            servers.keyJoin.fromLink
              ? servers.keyJoin.address
              : `“${servers.keyJoin.name || servers.keyJoin.address}”`
          }
          onStored={() => launcher.servers.answerKey(true)}
          onClose={() => launcher.servers.answerKey(false)}
        />
      )}
      {page.sheet === "saveReport" && (
        <ProblemReportSheet launcher={launcher} overDialog={page.settingsOpen} onClose={closeSheet} />
      )}
      {page.sheet === "log" && (
        <LogSheet
          overDialog={page.settingsOpen}
          onClose={closeSheet}
          onReport={() => launcher.page.set({ sheet: "saveReport" })}
        />
      )}
      {page.sheet === "allowReports" && <AllowReportsSheet crashes={launcher.crashes} onClose={closeSheet} />}
      {page.sheet === "acknowledgements" && (
        <AcknowledgementsSheet overDialog={page.settingsOpen} onClose={closeSheet} />
      )}
      {(page.sheet === "crash" || page.sheet === "usage") && (
        <QuestionSheet
          key={page.sheet}
          launcher={launcher}
          question={page.sheet}
          onClose={() => launcher.asked()}
        />
      )}
      {setup.open && !start && <SetupPage launcher={launcher} light={light} link={servers.waiting} />}
      {cardState && (
        <StartCard
          state={cardState}
          onCancel={() => {
            if (start) {
              start.leave()
            } else {
              setStarting(null)
            }
          }}
          onSetup={start ? () => start.leave(start.state.offerSetup) : undefined}
        />
      )}
      {notice && !cardState && (
        <output
          role="alert"
          className={cn(
            "glass fixed inset-s-1/2 z-30 max-w-180 -translate-x-1/2 rounded-capsule px-4.5 py-2.5 text-control",
            !stopped || page.page !== "home" ? "inset-be-6" : stopper === null ? "inset-be-24" : "inset-be-36"
          )}
        >
          {notice}
        </output>
      )}
    </ConfirmProvider>
  )
}
