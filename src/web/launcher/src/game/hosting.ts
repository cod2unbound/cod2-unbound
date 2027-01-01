import type { gameFiles } from "./files.ts"
import type { ServerStart } from "@/lib/server-start.ts"
interface RunningMatch {
  serverRunning(running: boolean): Promise<void>
  reported(rotation: boolean, roster: Uint8Array): void
  disconnected(): void
  leave(): void
}
interface StoredMatch {
  server: { listed?: boolean; names?: Record<string, string> }
  archives(): Promise<Map<string, File>>
  ran?: boolean
  over?: boolean
  broken?: { map?: string }
  running(on: boolean): void
}
export interface SavedServer extends StoredMatch {
  readonly idle: boolean
  readonly server: StoredMatch["server"] & { name: string }
  readonly log: ReadonlyArray<string>
  readonly missing?: string | null
  launched?: boolean
  stuck?: () => void
  claim(): Promise<boolean>
  mount(fs: Parameters<typeof gameFiles>[0]["fs"], own: Array<string>): void
  into(args: Array<string>): void
  leave(): void
  failed(reason: string): (ServerStart & { start?: boolean }) | null
  broke(reason: string, map?: string): void
  add(line: string): void
}
interface HostTransport {
  suspended: boolean
  workerHost?: { ready: boolean; failed?: boolean; stop(): void; leave(): void }
  socket: WebSocket
  close(): void
  host(address: URL): Promise<void>
  onDisconnect(): void
}
interface MatchOptions {
  transport: HostTransport
  command(line: string): boolean
  kickPlayer(id: number, session: number): void
  matchAddress(...ip: Array<number>): void
  matchFiles(address: string, names: string): void
  archives?(): Promise<Map<string, File>>
  edition?: string
  link(address: string): string
  notice: string
  start: { listed: boolean } | null
  names?: Record<string, string>
  changed(state: { phase: string }): void
}
interface PanelOptions {
  home: string
  control: RunningMatch
  closed(): void
  free(): boolean
  menu(): boolean
  leave(url?: string): void
}
interface HostPage {
  transport: HostTransport
  readonly engine: {
    _cod2_web_command?: () => void
    _cod2_web_kick?(id: number, session: number): void
    _cod2_web_match_address?(...ip: Array<number>): void
    _cod2_web_match_files?: () => void
    _cod2_web_stop_host(generation: number): void
    ccall(name: string, type: null, types: Array<string>, args: Array<string>): void
  }
  readonly launch: ReturnType<typeof GameLaunch.prepare>
  readonly relay?: string
  readonly savedServer?: StoredMatch
  readonly edition?: string
  readonly leaving: boolean
  readonly connectionState: number
  readonly wantsMouse: boolean
  acceptsGameInput(): boolean
  enableBackgroundHost(): void
  focus(): void
  leaveFor(url?: string): void
  serverStuck(): void
  showPanel(options: PanelOptions): { show(): void }
}
declare global {
  const CoD2GameHost: new (options: MatchOptions) => RunningMatch
  const CoD2HostedServer: {
    told(scope: string): void
    read(text: string, options: { scope: string; storage: typeof Cod2Fs.hosted }): SavedServer | null
  }
}

type StartWorker = (url: string, generation: number) => boolean

function hostNotice(message = "") {
  const notice = document.getElementById("hostError")
  if (notice) {
    notice.hidden = !message
    notice.textContent = message
  }
}

export function installHosting(page: HostPage) {
  const { transport } = page
  let localServerRunning = false
  let hostGeneration = 0
  // A server in this tab that others can join through the site's relay, and
  // the page's own words about servers over the game.
  let gameHost: RunningMatch | undefined
  function serverLink(address: string) {
    const url = new URL(page.launch?.home ?? location.href)
    url.search = ""
    url.hash = "join=" + address
    return url.href
  }
  function gameCommand(line: string) {
    if (!page.engine._cod2_web_command) {
      return false
    }
    page.engine.ccall("cod2_web_command", null, ["string"], [line])
    return true
  }
  function prepareHosting() {
    const gameLaunch = page.launch
    if (!gameLaunch?.home || page.relay || location.protocol !== "https:") {
      return
    }
    // This tab's own note. A reload ends the match, and nothing else would say so.
    const note = gameLaunch.scope + "shared"
    let shared = false
    try {
      shared = !!sessionStorage.getItem(note)
      sessionStorage.removeItem(note)
    } catch {
      /* Only the notice after a reload is lost. */
    }
    const reloaded = shared && gameLaunch.reloaded
    if (reloaded) {
      CoD2HostedServer.told(gameLaunch.scope)
    }
    const savedServer = page.savedServer
    gameHost = new CoD2GameHost({
      transport,
      command: gameCommand,
      kickPlayer: (id, session) => page.engine._cod2_web_kick?.(id, session),
      matchAddress: (...ip) => page.engine._cod2_web_match_address?.(...ip),
      matchFiles: (address, names) =>
        page.engine._cod2_web_match_files &&
        page.engine.ccall("cod2_web_match_files", null, ["string", "string"], [address, names]),
      archives: savedServer && (() => savedServer.archives()),
      edition: page.edition,
      link: serverLink,
      notice: reloaded ? "reloaded" : "",
      start: savedServer ? { listed: !!savedServer.server.listed } : null,
      names: savedServer?.server.names,
      changed({ phase }) {
        if (phase === "open") {
          hostNotice()
        }
        if (!page.leaving) {
          try {
            if (phase === "open") {
              sessionStorage.setItem(note, "1")
            } else {
              sessionStorage.removeItem(note)
            }
          } catch {
            /* As above. */
          }
        }
        page.enableBackgroundHost()
        panel.show()
      },
    })
    // During play the page draws nothing over the game.
    const panel = page.showPanel({
      home: gameLaunch.home,
      control: gameHost,
      closed: () => page.focus(),
      free: () => page.connectionState === 8 && !page.wantsMouse && page.acceptsGameInput(),
      menu: () => page.connectionState < 3 && !page.wantsMouse && page.acceptsGameInput(),
      leave(url) {
        page.leaveFor(url)
        // The game saves the profile and closes itself, then goes on to the page.
        if (!gameCommand("quit")) {
          location.replace(url || gameLaunch.home)
        }
      },
    })
  }
  function hostRelayState(generation: number, state: number) {
    const host = transport.workerHost
    if (!host || generation !== hostGeneration) {
      return
    }
    host.ready = state === 1
    host.failed = state < 0
    if (host.ready) {
      page.enableBackgroundHost()
      return
    }
    transport.onDisconnect()
    hostNotice(
      state === 0
        ? "The hosting relay disconnected."
        : "Could not open the multiplayer port. Check that the local hosting relay is running."
    )
  }
  async function localServerState(running: boolean, startWorker?: StartWorker) {
    localServerRunning = running
    const generation = ++hostGeneration
    hostNotice()
    if (!page.relay) {
      // A page that is being left ends its server too, and the launcher tells about that.
      const saved = page.savedServer
      if (!page.leaving) {
        if (!running && saved?.ran && !saved.over && saved.broken?.map) {
          page.serverStuck()
        } else {
          saved?.running(running)
        }
      }
      try {
        await gameHost?.serverRunning(running)
      } catch {
        if (running && generation === hostGeneration && !page.leaving) {
          hostNotice("Could not share this match. Try again from the game menu.")
        }
      }
      return
    }
    if (!running) {
      transport.close()
      return
    }
    try {
      // The engine reads the returned generation synchronously during this callback.
      // Do not await before trying startWorker.
      const address = new URL(page.relay, location.href)
      if (
        startWorker &&
        !transport.suspended &&
        location.hostname === "127.0.0.1" &&
        address.hostname === "127.0.0.1" &&
        /^wss?:$/.test(address.protocol)
      ) {
        const workerURL = new URL(address)
        const match = address.pathname === "/host" && crypto.randomUUID?.()
        if (match) {
          workerURL.searchParams.set("match", match)
        }
        if (startWorker(workerURL.href, generation)) {
          transport.close()
          transport.workerHost = {
            ready: false,
            stop: () => page.engine._cod2_web_stop_host(generation),
            leave() {
              if (!match) {
                return
              }
              const endpoint = new URL("/host", address)
              endpoint.protocol = address.protocol === "wss:" ? "https:" : "http:"
              endpoint.searchParams.set("match", match)
              void fetch(endpoint, {
                method: "POST",
                keepalive: true,
                credentials: "omit",
                redirect: "error",
              }).catch(() => {})
            },
          }
          return
        }
      }
      await transport.host(address)
      if (generation !== hostGeneration) {
        return
      }
      page.enableBackgroundHost()
      transport.socket.addEventListener(
        "close",
        () => {
          if (generation !== hostGeneration) {
            return
          }
          hostNotice("The hosting relay disconnected.")
        },
        { once: true }
      )
    } catch (error) {
      if (generation !== hostGeneration) {
        return
      }
      hostNotice(
        "Could not open the multiplayer port. " + (error instanceof Error ? error.message : String(error))
      )
    }
  }

  return {
    get running() {
      return localServerRunning
    },
    get control() {
      return gameHost
    },
    quit() {
      hostGeneration++
      hostNotice()
    },
    serverLink,
    gameCommand,
    prepareHosting,
    hostRelayState,
    localServerState,
  }
}
