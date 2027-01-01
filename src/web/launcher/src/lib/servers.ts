/* The server list behind the Servers page and the join links: which list is shown, refresh and its relay, filters,
 * selection, favorites, recent servers, Connect to Address and joining. Moved from the hand-written home.js with
 * its behaviour unchanged; the page draws `state` and calls the methods. No DOM here, so tests drive it directly. */
import { isPrivateAddress, readJoinCode } from "../core/join-code.ts"
import { canonicalAddress, defaultPort, parseServer, passwordProblem } from "../core/server-address.ts"
import { pageEnv } from "./env.ts"
import type { WatchedRecording } from "./env.ts"
import {
  customFiles,
  editionName,
  rosterCount,
  hasRoom,
  isFull,
  mapName,
  mapPlace,
  modeName,
  plainName,
  version,
} from "./names.ts"
import { initialServerState, idleStatus } from "./server-state.ts"
import type {
  JoinAnswers,
  JoinRequest,
  LaunchPreferences,
  ServerReply,
  ServerRow,
  ServerState,
} from "./server-state.ts"
import { wordsOf } from "./storage-words.ts"

const pageSize = 512

type Invite = NonNullable<ServerState["invite"]>
type Address = string | null
type Filter = "search" | "mode" | "version" | "ping" | "open" | "active" | "public" | "noPunkbuster"
type RecentServer = Pick<ServerReply, "name" | "map" | "mode" | "extended"> & { when?: number }

interface BrowserOptions {
  paired: boolean
  extended: boolean
  preferences(this: void): LaunchPreferences
  autoRefresh(this: void): boolean
  setupOpen(this: void): boolean
  /** Whether a CD key is stored here. A promise while the store is still being asked. */
  hasKey?(this: void): boolean | Promise<boolean>
  launch(
    this: void,
    address: Address,
    options: LaunchPreferences,
    folder: string,
    relay: string | null,
    password?: string,
    recording?: WatchedRecording
  ): void
}

// The classic directory script owns discovery and the lifetime of each reply.
export interface Directory {
  servers: ReadonlyMap<string, ServerReply>
  unresolved: ReadonlyMap<string, Extract<ServerRow, { unresolved: true; pending: true }>>
  unanswered: ReadonlySet<string>
  run: string | null
  stop(message: string, keepRows?: boolean): void
  halt(message?: string): void
  prioritize(address: Address, automatic?: boolean): void
  /** Whether a reply of this server's own is on its way. */
  asks(address: string): boolean
  preferList(addresses: Array<Address>): void
  refresh(
    relay: string,
    invite: { address: string; join(address: string): void; failed(result: string): void } | null,
    first: Array<Address>,
    saved: Array<string>
  ): Promise<void>
  /** Ask one server by address or host name. The list stays as it is, except for `keep`. */
  ask(relay: string, server: string, keep?: boolean): Promise<Answer>
  /** Put a server that answered `ask` on the list. */
  keep(server: ServerReply): void
  /** The servers that answered, for a later visit. */
  saved(): Array<KeptServer>
  /** Show such a list again, with nobody asked. */
  recall(list: Array<KeptServer>): void
}

/** A server of the last list as this browser keeps it: its reply, without the players. */
interface KeptServer {
  address: string
  ping: number
  info: string
}

interface Answer {
  /** `ready` with the server that answered, or the relay's word for why there is none. */
  result: string
  address?: string
  server?: ServerReply | null
}

/* The desktop waits as long after the last key before it asks. */
const typingPause = 600

const plain = (server: ServerReply) => server.name.replaceAll(/\^\d/g, "").toLowerCase()

export class ServerBrowser {
  readonly env
  readonly paired
  readonly extended
  readonly preferences
  readonly autoRefresh
  readonly setupOpen
  readonly hasKey
  readonly launchGame
  readonly list
  favorites
  recent
  readonly listeners = new Set<() => void>()
  state = initialServerState()
  selected: Address = null
  restoreSelection: Address = null
  page: ServerState["page"] = null
  refreshId = 0
  renderTimer: ReturnType<typeof setTimeout> | null = null
  measuring: AbortController | null = null
  choosing: Promise<string | null> | null = null
  typing: ReturnType<typeof setTimeout> | null = null
  connectId = 0
  joinId = 0
  /* The server that was typed or pasted into Connect to Address and is being joined. */
  typed: Address = null
  askId = 0
  listedRelay: string | null = null
  selectedByPlayer = false
  activeInvite: Invite | null = null
  visibleLimit = pageSize
  waitingForSetup: Invite | null = null

  constructor(
    { paired, extended, preferences, autoRefresh, setupOpen, hasKey = () => true, launch }: BrowserOptions,
    env = pageEnv
  ) {
    this.env = env
    this.paired = paired
    this.extended = extended
    this.preferences = preferences
    this.autoRefresh = autoRefresh
    this.setupOpen = setupOpen
    this.hasKey = hasKey
    this.launchGame = launch
    this.favorites = new Set(env.GameLaunch.readList("favorites"))
    this.recent = env.GameLaunch.readList("recent")
    this.list = new env.LauncherServers(new env.CoD2GameTransport(), extended, (message) => {
      if (message !== undefined) {
        this.state.status = message
        this.state.refreshing = message === "Refreshing…"
        // A list that ended early or lost its relay is as old as the rows that nobody answered for.
        const rows = [...this.list.servers.values()],
          ended = message === stopped || listLost(message)
        if (message.startsWith("Updated at ")) {
          this.state.updated = Date.now()
          if (!this.activeInvite) {
            keepList(this.env, this.state.updated, this.list.saved())
          }
        } else if (
          ended &&
          rows.length &&
          (this.state.updated === null || rows.every((row) => !row.pending))
        ) {
          this.state.updated = Date.now()
        }
      }
      // The end of a link's check shows at once, so that nobody reads of a failure while the game opens.
      if (message !== undefined && this.activeInvite && !this.state.refreshing) {
        return this.render(true)
      }
      if (!this.renderTimer) {
        this.renderTimer = env.setTimeout(() => {
          this.renderTimer = null
          this.render(true)
        }, 120)
      }
      this.emit()
    })
    this.recall()
  }

  /* The list of the last visit, until a refresh replaces it. Nothing is contacted for it. */
  private recall() {
    if (this.list.servers.size || this.state.updated !== null) {
      return
    }
    const kept = keptList(this.env)
    if (!kept) {
      return
    }
    this.list.recall(kept.servers)
    if (this.list.servers.size) {
      this.state.updated = kept.at
    }
  }
  /* Everything was removed from this browser: the list goes from the page too. */
  forgetList() {
    try {
      this.env.localStorage.removeItem(this.env.GameLaunch.scope + "serverList")
    } catch {
      /* Nothing was kept. */
    }
    this.stop()
    this.render()
  }

  subscribe(listener: () => void) {
    this.listeners.add(listener)
    return () => this.listeners.delete(listener)
  }
  emit() {
    const { list } = this
    let answered = 0
    for (const server of list.servers.values()) {
      if (!server.pending) {
        answered++
      }
    }
    const total = list.servers.size + list.unresolved.size + list.unanswered.size
    const progress = this.state.refreshing && !this.activeInvite && total ? { answered, total } : null
    // The link being joined, and the one waiting for setup to finish, for the page and setup to draw.
    const invite = this.activeInvite,
      waiting = this.waitingForSetup
    this.state = {
      ...this.state,
      invite: invite && { address: invite.address, name: invite.name || "" },
      waiting: waiting && waiting.address,
      progress,
    }
    for (const listener of this.listeners) {
      listener()
    }
  }
  folder(extended: boolean) {
    return extended ? "cod2x" : "stock"
  }

  /* How the player came to the server that is being joined now. */
  joinSource(address: string) {
    return this.activeInvite
      ? "from a link"
      : this.typed === address
        ? "from a typed address"
        : this.page === "favorites"
          ? "from a favourite"
          : "from the list"
  }

  /* Launch opens the game's menu; Join a server that answered. Either way the game page takes the tab.
     What would stop the player at the server is asked first, on every way in and in one order: PunkBuster, a missing
     CD key, the version when it needs another one, and a locked server's password. */
  start(address: Address, options = this.preferences(), answers: JoinAnswers = {}) {
    const server = address ? this.list.servers.get(address) : undefined
    if (address && !server) {
      return this.notify("Refresh the server list before joining.")
    }
    const id = ++this.joinId
    if (!address || !server) {
      return this.launch(null, options, this.paired ? this.folder(options.preferExtended) : "")
    }
    if (server.pending || server.relayed) {
      if (this.joinable(server)) {
        void this.startKept(address, options, id)
      } else {
        this.notify("Waiting for a fresh reply from this server.")
      }
      return
    }
    const request: JoinRequest = {
      address,
      name: plainName(server.name),
      options,
      answers,
      fromLink: !!this.activeInvite,
    }
    if (server.punkbuster && !answers.anyway) {
      this.state.punkbuster = request
      return this.emit()
    }
    const key = this.hasKey()
    if (key === true) {
      void this.startWithKey(request, server, id)
    } else {
      void this.checkKey(key, request, server, id)
    }
  }
  private async checkKey(
    answer: false | Promise<boolean>,
    request: JoinRequest,
    server: ServerReply,
    id: number
  ) {
    const stored = await answer
    if (id !== this.joinId) {
      return
    }
    if (stored) {
      return this.startWithKey(request, server, id)
    }
    this.state.keyJoin = request
    this.emit()
  }
  private startWithKey(request: JoinRequest, server: ServerReply, id: number) {
    const { address, options, answers } = request
    // CoD2x also speaks Original. Only an Original player can need a different client for this join.
    const needsSwitch = this.paired && !options.preferExtended && server.extended === true
    if (needsSwitch && !answers.switched) {
      this.state.switchJoin = request
      return this.emit()
    }
    if (server.locked && !answers.password) {
      return this.askPassword(request, id)
    }
    const folder = this.paired ? this.folder(options.preferExtended || needsSwitch) : ""
    this.rememberJoin(server)
    if (answers.password) {
      return this.launchLocked(address, options, folder, answers.password, !!answers.keep, id)
    } else {
      this.launch(address, options, folder)
    }
  }
  /* A server that answered this page or the relay, or one of an older list. All but the first are asked again first. */
  joinable(server: ServerReply) {
    if (!server.pending) {
      return !server.relayed || this.state.asking !== server.address
    }
    return !!server.kept && !this.state.refreshing && this.state.asking !== server.address
  }
  private async startKept(address: string, options: LaunchPreferences, id: number) {
    const answered = await this.askAgain(address)
    if (answered && id === this.joinId) {
      this.start(address, options)
    }
  }
  /* Starts the player's own version of the game with a recording. */
  watch(recording: WatchedRecording, options = this.preferences()) {
    ++this.joinId
    this.launch(null, options, this.paired ? this.folder(options.preferExtended) : "", undefined, recording)
  }
  private launch(
    address: Address,
    options: LaunchPreferences,
    folder: string,
    password?: string,
    recording?: WatchedRecording
  ) {
    try {
      this.launchGame(address, options, folder, this.listedRelay, password, recording)
    } catch (error) {
      this.notify(wordsOf(error, "Could not launch the game."))
    }
  }
  /* The password goes to the game page through the encrypted store. The launch request only names it. */
  private async launchLocked(
    address: Address,
    options: LaunchPreferences,
    folder: string,
    password: string,
    keep: boolean,
    id: number
  ) {
    let handed: string
    try {
      handed = await new this.env.ServerPasswords().hand(password, keep)
    } catch {
      return this.notify("Allow site storage in this browser to join with a password.")
    }
    if (id === this.joinId) {
      this.launch(address, options, folder, handed)
    }
  }
  private async askPassword(request: JoinRequest, id: number) {
    const saved = await new this.env.ServerPasswords().load(request.address).catch(() => "")
    if (id !== this.joinId) {
      return
    }
    this.state.password = { ...request, saved }
    this.emit()
  }
  /* The password sheet's Join. The game page keeps the password once the server has let the player in: a wrong one is never filled in again. */
  async answerPassword(password: string, remember: boolean) {
    const request = this.state.password
    if (!request || !password || passwordProblem(password)) {
      return
    }
    this.state.password = null
    this.emit()
    const id = this.joinId
    if (!remember && request.saved) {
      await new this.env.ServerPasswords().forget(request.address).catch(() => {})
    }
    if (id === this.joinId) {
      this.goOn(request, { password, keep: remember })
    }
  }
  cancelPassword() {
    this.leave(this.state.password)
  }
  /* Try Anyway, or Back to Servers. */
  answerPunkbuster(anyway: boolean) {
    const request = this.state.punkbuster
    if (!anyway || !request) {
      return this.leave(request)
    }
    this.state.punkbuster = null
    this.emit()
    this.goOn(request, { anyway })
  }
  /* The key is stored, or the player canceled. */
  answerKey(stored: boolean) {
    const request = this.state.keyJoin
    if (!stored || !request) {
      return this.leave(request)
    }
    this.state.keyJoin = null
    this.emit()
    this.goOn(request)
  }
  answerSwitch(accepted: boolean) {
    const request = this.state.switchJoin
    if (!accepted || !request) {
      return this.leave(request)
    }
    this.state.switchJoin = null
    this.emit()
    this.goOn(request, { switched: true })
  }
  private goOn({ address, options, answers }: JoinRequest, more: JoinAnswers = {}) {
    this.start(address, options, { ...answers, ...more })
  }
  /* The player doesn't join after all. A link that waited for the answer ends with it. */
  private leave(request: JoinRequest | null) {
    if (!request) {
      return
    }
    this.dropJoin()
    if (request.fromLink && this.activeInvite) {
      this.cancelLink()
    } else {
      this.emit()
    }
  }
  /* No question and no store that answers late may start a game after the player went elsewhere. */
  private dropJoin() {
    ++this.joinId
    this.typed = null
    this.state.punkbuster = this.state.keyJoin = this.state.switchJoin = this.state.password = null
  }
  join() {
    this.typed = null
    if (this.selected) {
      this.start(this.selected)
    }
  }
  notify(message: string) {
    this.state.notice = message
    this.emit()
  }

  private savedStatus(address: string) {
    if (this.list.unanswered.has(address)) {
      return "No compatible reply"
    }
    if (this.state.refreshing) {
      return "Checking server…"
    }
    return this.state.status === idleStatus || this.state.status === stopped
      ? "Not checked yet"
      : "Server unavailable"
  }

  details(unavailable = false) {
    const { list, selected } = this
    const server =
      selected && !unavailable ? list.servers.get(selected) || list.unresolved.get(selected) : undefined
    const saved =
      selected &&
      (this.page === "favorites"
        ? this.favorites.has(selected)
        : this.page === "recent" && this.recent.includes(selected))
    if (!selected || (!server && !unavailable && !saved)) {
      this.state.details = null
      return
    }
    const prefs = this.preferences()
    const canJoin = !!server && !server.unresolved && this.joinable(server)
    const info = {
      address: selected,
      unavailable: !server,
      pending: !!server && !canJoin,
      unresolved: !!server?.unresolved,
      canJoin,
      full: !!server && !server.unresolved && isFull(server),
      punkbuster: !!server && !server.unresolved && server.punkbuster,
      join: !server
        ? "Unavailable"
        : server.unresolved || !canJoin
          ? "Checking server…"
          : this.paired && server.extended === null
            ? "Join with " + editionName(prefs.preferExtended)
            : "Join",
      favorite: this.favorites.has(selected),
    }
    if (!server || server.unresolved) {
      let hostname = "Waiting for reply…"
      if (unavailable) {
        hostname = list.unanswered.has(selected)
          ? "No compatible reply"
          : list.servers.has(selected)
            ? "No longer matches filters"
            : "Server unavailable"
      } else if (!server) {
        hostname = this.savedStatus(selected)
      }
      this.state.details = {
        ...info,
        hostname,
        map: "",
        facts: [],
        rosterCount: "–",
        roster: [],
        rosterNote: "",
      }
    } else {
      this.state.details = {
        ...info,
        hostname: server.displayName || server.name,
        mapKey: server.map,
        map: mapName(server.map) + " · " + modeName(server.mode),
        facts: [
          ["Version", version(server)],
          ["Mod", server.mod || (canJoin ? "None" : "–")],
          ["Access", server.locked ? "Password" : canJoin ? "Open" : "–"],
          ["Ping, relay included", server.ping + " ms"],
        ],
        files: customFiles(server),
        claims: server.claims,
        extended: this.paired ? prefs.preferExtended || server.extended === true : this.extended,
        rosterCount: rosterCount(server),
        roster: server.roster || [],
        rosterNote: server.roster?.length
          ? ""
          : !canJoin || (server.relayed && list.asks(server.address))
            ? "Waiting for roster…"
            : server.pending
              ? "Refresh to see who’s playing."
              : server.roster === null
                ? "Roster unavailable."
                : "No players listed.",
      }
    }
  }

  choose(address: Address, automatic = false) {
    if (!automatic || this.selected !== address) {
      this.selectedByPlayer = !automatic
    }
    if (!automatic || address === this.restoreSelection) {
      this.restoreSelection = null
    }
    if (!automatic || this.selected !== address) {
      this.list.prioritize(address, automatic)
    }
    this.selected = address
    this.state.selected = address
    this.details()
    if (!automatic) {
      this.emit()
    }
  }

  reloadSaved(key: string | null) {
    const { GameLaunch } = this.env
    const { scope } = GameLaunch
    // A match can update the map without changing the order of Recent.
    // Update the cached name without writing the directory back over another tab’s update.
    if (key === scope + "recentInfo") {
      if (this.page === "recent") {
        this.render(false, false)
      } else if (!this.page) {
        this.emit()
      }
      return
    }
    // Another tab removed everything. A newer list from there waits for the next visit.
    if (key === scope + "serverList" && !keptList(this.env)) {
      return this.forgetList()
    }
    if (key !== null && key !== scope + "favorites" && key !== scope + "recent") {
      return
    }
    if (key === null || key === scope + "favorites") {
      this.favorites = new Set(GameLaunch.readList("favorites"))
    }
    if (key === null || key === scope + "recent") {
      this.recent = GameLaunch.readList("recent")
    }
    if (this.state.refreshing) {
      this.list.preferList(this.priorityAddresses())
    }
    this.render()
  }

  async toggleFavorite(address: string) {
    // Another tab may have saved first. Apply the action shown on the star
    // to the latest list, even if the storage event has not arrived yet.
    const remove = this.favorites.has(address)
    const key = this.env.GameLaunch.scope + "favorites"
    const save = () => {
      const next = new Set(this.env.GameLaunch.readList("favorites"))
      if (remove) {
        next.delete(address)
      } else {
        next.add(address)
      }
      this.env.localStorage.setItem(key, JSON.stringify([...next]))
      this.favorites = next
      this.render()
    }
    try {
      const locks = this.env.navigator?.locks
      if (locks) {
        await locks.request(key, save)
      } else {
        save()
      }
    } catch {
      this.notify("Could not save your favorites.")
    }
  }

  showMore() {
    this.visibleLimit += pageSize
    this.render(true)
  }

  /* Recompute the rows from the replies, the list and the filters, as the old page redrew its table. */
  render(updatingPings = false, remember = true) {
    const { list, state } = this
    if (!this.page) {
      return this.emit()
    }
    const search = state.search.toLowerCase().trim()
    const servers = [...list.servers.values()]
    if (!state.refreshing && state.modes.length) {
      const current = new Set(servers.map((s) => s.mode))
      state.modes = state.modes.filter((mode) => mode === state.mode || current.has(mode))
    }
    const knownModes = new Set(state.modes)
    const versionFilter = this.paired && state.version
    const needsDetails =
      state.mode ||
      versionFilter ||
      state.ping ||
      state.open ||
      state.active ||
      state.public ||
      state.noPunkbuster
    const recent = this.recent,
      favorites = this.favorites,
      page = this.page
    const inList = (address: string) => {
      if (page === "favorites") {
        return favorites.has(address)
      }
      if (page !== "recent") {
        return true
      }
      // Jump back in supplies a complete saved address. Never substitute
      // another server that happens to contain it in its port or title.
      return recent.includes(search) ? address === search : recent.includes(address)
    }
    const replies = servers.filter((s) => {
      if (s.mode && !knownModes.has(s.mode)) {
        state.modes = [...state.modes, s.mode]
        knownModes.add(s.mode)
      }
      if (!inList(s.address)) {
        return false
      }
      if (state.mode && state.mode !== s.mode) {
        return false
      }
      if (versionFilter && (s.extended === null || versionFilter !== this.folder(s.extended))) {
        return false
      }
      if (state.ping && s.ping >= Number(state.ping)) {
        return false
      }
      if (state.open && !hasRoom(s)) {
        return false
      }
      if (state.active && !s.players) {
        return false
      }
      if (state.public && s.locked) {
        return false
      }
      if (state.noPunkbuster && s.punkbuster) {
        return false
      }
      return [
        s.name,
        s.address,
        s.mode,
        modeName(s.mode),
        s.map,
        mapName(s.map),
        mapPlace(s.map),
        s.mod,
      ].some((value) => value.toLowerCase().includes(search))
    })
    if (page !== "recent") {
      // Ping, lowest first, unless the player sorts by a column heading; a second click reverses it.
      const { key, reverse } = state.sort

      const order: (a: ServerReply, b: ServerReply) => number =
        key === "name"
          ? (a, b) => plain(a).localeCompare(plain(b)) || a.ping - b.ping
          : key === "players"
            ? (a, b) => (b.players ?? -1) - (a.players ?? -1) || a.ping - b.ping
            : (a, b) => a.ping - b.ping
      replies.sort(reverse ? (a, b) => order(b, a) : order)
    }
    const info = recentInfo(this.env)
    const saved = page === "favorites" ? favorites : page === "recent" ? recent : []
    const rows: Array<ServerRow> = replies
    let waiting = 0,
      hidden = 0
    if (!needsDetails) {
      // Recent and Favorites retain saved addresses even when the directory drops them.
      // Cached names are labels only. Discovery, live filters and Join require a reply.
      const lastName = (address: string) =>
        (page === "favorites" || page === "recent") && info[address]
          ? plainName(info[address].name)
          : undefined
      const matches = (address: string) =>
        inList(address) && (address.includes(search) || lastName(address)?.toLowerCase().includes(search))
      for (const [address, row] of list.unresolved) {
        if (!matches(address)) {
          continue
        }
        if (
          ++waiting <= this.visibleLimit ||
          address === this.selected ||
          address === this.restoreSelection
        ) {
          const known = lastName(address)
          rows.push(known === undefined ? row : { ...row, lastName: known })
        } else {
          hidden++
        }
      }
      for (const address of saved) {
        if (list.servers.has(address) || list.unresolved.has(address) || !matches(address)) {
          continue
        }
        rows.push({
          address,
          unresolved: true,
          pending: false,
          lastName: lastName(address),
          reason: this.savedStatus(address),
        })
      }
    }
    if (page === "recent") {
      rows.sort((a, b) => recent.indexOf(a.address) - recent.indexOf(b.address))
    }
    if (remember) {
      this.rememberRecent(servers, info)
    }
    state.rows = rows
    state.count = rows.length ? String(rows.length + hidden) : ""
    state.empty = rows.length === 0
    const hasSaved = page === "favorites" ? favorites.size > 0 : page === "recent" && recent.length > 0
    state.showFirst = !state.refreshing && list.servers.size === 0 && !hasSaved
    const retry = state.showFirst && this.activeInvite
    state.firstLabel = retry ? "Retry Join" : "Refresh Server List"
    state.emptyTitle = retry
      ? "Couldn’t join " + retry.address
      : list.servers.size || hasSaved
        ? "No matching servers"
        : state.refreshing
          ? "Checking servers"
          : "Find a server"
    state.more = !!hidden
    state.hidden = hidden
    const previous = this.selected
    const restored = this.restoreSelection ? rows.find((s) => s.address === this.restoreSelection) : undefined
    const retained = rows.find((s) => s.address === previous)
    // Never let an unanswered address displace a usable automatic choice.
    const first = rows.find((s) => !s.unresolved)
    // A refresh can remove a server or change its filter match. Keep the
    // player's target until it returns or the player chooses a different one.
    if (updatingPings && this.selectedByPlayer && !retained) {
      this.details(true)
      return this.emit()
    }
    this.choose(restored?.address || retained?.address || first?.address || null, true)
    this.emit()
  }

  /* When the player last joined a server, for the date on its Jump back in row. */
  rememberJoin({ address, name, map, mode, extended }: ServerReply) {
    const info = recentInfo(this.env)
    info[address] = { name, map, mode, extended, when: Date.now() }
    try {
      this.env.localStorage.setItem(this.env.GameLaunch.scope + "recentInfo", JSON.stringify(info))
    } catch {
      /* Only the date on Home is lost. */
    }
  }

  /* Jump back in on Home shows a saved server's name and map: keep the last reply of each recent and favorite one. */
  rememberRecent(servers: Array<ServerReply>, info: Record<string, RecentServer>) {
    let changed = false
    const kept = (address: string) => this.recent.includes(address) || this.favorites.has(address)
    for (const server of servers) {
      // An older reply names a new favorite, but never replaces what is known.
      if (!kept(server.address) || (server.pending && !(server.kept && !info[server.address]))) {
        continue
      }
      const next = {
        name: server.name,
        map: server.map,
        mode: server.mode,
        extended: server.extended,
        when: info[server.address]?.when,
      }
      if (JSON.stringify(info[server.address]) === JSON.stringify(next)) {
        continue
      }
      info[server.address] = next
      changed = true
    }
    if (!changed) {
      return
    }
    for (const address of Object.keys(info)) {
      if (!kept(address)) {
        delete info[address]
      }
    }
    try {
      this.env.localStorage.setItem(this.env.GameLaunch.scope + "recentInfo", JSON.stringify(info))
    } catch {
      /* Only a nicer Home row is lost. */
    }
  }

  setFilter<Key extends Filter>(name: Key, value: ServerState[Key]) {
    this.state[name] = value
    this.render()
    // The directory queue only accepts exact addresses. Give a search
    // edited during refresh the same priority as one entered before it.
    if (name === "search" && !this.activeInvite && this.state.refreshing) {
      this.list.preferList(this.priorityAddresses())
    }
  }
  toggleFilters() {
    this.state.filtersShown = !this.state.filtersShown
    this.emit()
  }
  resetFilters() {
    Object.assign(this.state, {
      public: false,
      noPunkbuster: false,
      active: false,
      open: false,
      mode: "",
      version: "",
      ping: "",
      search: "",
    })
  }
  /* Filters › Reset: every filter off; the search stays. */
  clearFilters() {
    Object.assign(this.state, {
      public: false,
      noPunkbuster: false,
      active: false,
      open: false,
      mode: "",
      version: "",
      ping: "",
    })
    this.render()
  }
  /* A column heading: sort by it, or reverse the order when it already sorts. */
  setSort(key: ServerState["sort"]["key"]) {
    const { sort } = this.state
    this.state.sort = { key, reverse: sort.key === key ? !sort.reverse : false }
    this.render()
  }

  private end() {
    this.dropJoin()
    ++this.refreshId
    ++this.askId
    this.state.asking = null
    this.activeInvite = null
    this.waitingForSetup = null
    this.visibleLimit = pageSize
    this.measuring?.abort()
    this.measuring = this.choosing = null
  }
  stop(keepRows = false) {
    this.end()
    this.listedRelay = null
    this.list.stop(idleStatus, keepRows)
    if (this.renderTimer !== null) {
      this.env.clearTimeout(this.renderTimer)
    }
    this.renderTimer = null
    if (keepRows) {
      return
    }
    this.state.updated = null
    this.selected = this.restoreSelection = null
    this.state.selected = null
    this.selectedByPlayer = false
    this.state.rows = []
    this.state.details = null
  }
  priorityAddresses() {
    const saved =
      this.page === "favorites"
        ? this.favorites
        : this.page === "recent"
          ? this.recent
          : [...this.recent, ...this.favorites]
    return [this.state.search.trim(), this.restoreSelection || this.selected, ...saved]
  }

  /* Stop: the refresh ends where it is, and the servers that answered stay. */
  halt() {
    if (this.activeInvite) {
      return this.cancelLink()
    }
    this.end()
    this.list.halt(this.state.refreshing ? stopped : undefined)
    this.render()
  }

  /* Follow the address bar: #home, #servers, #favorites, #recent and #join links. */
  navigate(find = false) {
    this.dropJoin()
    const { env } = this
    // A link checks only its own server. Changing lists cancels that join
    // and follows the normal refresh preference for the new list.
    const link = this.activeInvite,
      entering = !this.page || link
    let invite: Invite | null = null
    // A link that names no server the relay could reach gets one plain notice on Servers.
    try {
      invite = env.GameLaunch.invitation(env.location.hash)
      this.state.badLink = false
    } catch {
      this.state.badLink = true
      env.history.replaceState(null, "", "#servers")
    }
    if (invite) {
      env.history.replaceState(null, "", "#servers")
    } else {
      // The list is still there after a link, which showed only its own server.
      if (link) {
        this.stop()
      }
      this.recall()
    }
    const tab = env.location.hash.slice(1)
    this.page = tab === "servers" || tab === "favorites" || tab === "recent" ? tab : null
    this.state.page = this.page
    if (!this.page) {
      this.closeConnect()
      if (!link) {
        this.halt()
      }
      this.emit()
    } else if (invite) {
      void this.refresh(invite)
    } else if (find || (entering && this.autoRefresh() && this.stale())) {
      void this.refresh()
    } else {
      if (this.state.refreshing) {
        this.list.preferList(this.priorityAddresses())
      }
      this.render()
    }
  }

  /* Opening Servers again soon after a refresh shows that list, as on the desktop. */
  private stale() {
    const { updated } = this.state
    return updated === null || Date.now() - updated >= listLifetime
  }

  // Never leave an open walkthrough, even if a link was already resolving
  // when Setup opened. Recheck the latest invitation with the saved settings.
  waitForSetup(invite: Invite) {
    this.stop()
    this.activeInvite = invite
    this.waitingForSetup = invite
    this.emit()
  }
  setupClosed(finished: boolean) {
    const invite = this.waitingForSetup
    if (!invite) {
      return
    }
    this.waitingForSetup = null
    if (finished && this.env.location.hash === "#servers") {
      void this.refresh(invite)
    } else {
      this.cancelLink()
    }
  }

  async refresh(invite: Invite | null = null) {
    if (invite && this.setupOpen()) {
      return this.waitForSetup(invite)
    }
    const previous = this.selected
    this.stop(!invite && !this.activeInvite)
    if (!invite) {
      this.recall()
    }
    // Stopping the directory publishes a new snapshot synchronously.
    // Keep Refresh active while the relay is still being chosen.
    const { state } = this
    this.activeInvite = invite
    if (!invite) {
      this.restoreSelection = previous
    }
    const id = this.refreshId
    state.notice = state.linkProblem = ""
    state.status = "Refreshing…"
    state.refreshing = true
    if (invite) {
      state.modes = []
    }
    this.render(true)
    const relay = this.fixedRelay() || (await this.relay())
    if (id !== this.refreshId) {
      return
    }
    if (relay) {
      await this.list.refresh(
        relay,
        invite && {
          address: invite.address,
          join: (address) => {
            if (id !== this.refreshId) {
              return
            }
            if (this.setupOpen()) {
              return this.waitForSetup(invite)
            }
            const prefs = this.preferences()
            this.start(address, invite.name ? { ...prefs, name: invite.name } : prefs)
          },
          failed: (result) => {
            if (id !== this.refreshId) {
              return
            }
            this.state.linkProblem = result
            this.emit()
          },
        },
        invite ? [] : this.priorityAddresses(),
        [...this.recent, ...this.favorites]
      )
    } else {
      this.list.stop("No relay configured. You can still launch the game from Home.", !invite)
    }
  }

  /* A local page can name its relay in the address. */
  private fixedRelay() {
    return new URLSearchParams(this.env.location.search).get("relay")
  }
  /* The relay this page uses until the next refresh. A refresh and Connect to Address share one choice. */
  relay() {
    this.choosing ??= this.chooseRelay().then((relay) => {
      if (!relay) {
        this.choosing = null
      }
      return relay
    })
    return this.choosing
  }
  private async chooseRelay() {
    const { env } = this
    const measuring = (this.measuring = new env.AbortController())
    try {
      const relay = await env.GameLaunch.siteRelay(null, measuring.signal)
      if (measuring.signal.aborted) {
        return null
      }
      this.measuring = null
      this.listedRelay = relay
      if (relay) {
        return relay
      }
      const directory = this.paired ? new URL("stock/game-data/", env.document.baseURI) : undefined
      return (await env.HostedAssets.manifest(directory))?.relay ?? null
    } catch {
      return null /* The same error as an absent operator configuration. */
    }
  }

  /* Whether a link's own server answered. The list's filters can hide its row, so the rows don't tell. */
  linkAnswered() {
    return !!this.activeInvite && [...this.list.servers.values()].some((server) => !server.pending)
  }

  // Keep the address and optional name only for an explicit retry. The
  // toolbar refresh and list changes still cancel the invitation.
  retry() {
    return this.refresh(this.activeInvite)
  }
  /* Cancel on a link being checked: stop asking and leave the list as it was before the link. */
  cancelLink() {
    this.stop()
    this.recall()
    this.render()
  }
  /* Show All Servers after a link failed: the ordinary list, refreshed. */
  showAll() {
    this.stop()
    return this.refresh()
  }
  /* Refresh This Server: ask that one again and say what came of it. The list and a running refresh go on. */
  async refreshServer(address: string) {
    const server = await this.askAgain(address)
    if (server) {
      this.notify(
        `${plainName(server.name)} answered: ${server.players ?? "–"} of ${server.capacity || "–"} players, ${server.ping} ms.`
      )
    }
  }
  /* The server's fresh reply. Without one it says why, unless the player asked for something else meanwhile. */
  private async askAgain(address: string) {
    const id = ++this.askId
    this.state.asking = address
    this.render(true)
    const known = this.list.servers.get(address)?.name || recentInfo(this.env)[address]?.name
    const relay = this.fixedRelay() || (await this.relay())
    if (id !== this.askId) {
      return null
    }
    const { result, server } = relay
      ? await this.list.ask(relay, address, true)
      : { result: "offline", server: null }
    if (id !== this.askId) {
      return null
    }
    this.state.asking = null
    if (server) {
      this.list.keep(server)
    }
    this.render(true)
    if (server) {
      return server
    }
    const problem = serverProblem(result, address)
    this.notify(
      problem && result !== "silent"
        ? `${problem.text} ${problem.help}`
        : `${plainName(known || address)} didn’t answer. It may be offline or busy; try again in a moment.`
    )
    return null
  }

  /* Recent › Clear Recent Servers. Favorites and saved passwords stay. */
  clearRecent() {
    const { GameLaunch, localStorage } = this.env
    try {
      localStorage.setItem(GameLaunch.scope + "recent", "[]")
      const starred = Object.entries(recentInfo(this.env))
        .filter(([address]) => this.favorites.has(address))
        .map(([address, server]) => [address, { ...server, when: undefined }])
      localStorage.setItem(GameLaunch.scope + "recentInfo", JSON.stringify(Object.fromEntries(starred)))
    } catch {
      return this.notify("Could not clear your recent servers.")
    }
    this.recent = []
    this.render()
  }
  /* The last few servers joined, for Connect to Address. */
  recentAddresses() {
    const info = recentInfo(this.env)
    return this.recent
      .slice(0, 4)
      .map((address) => ({ address, name: plainName(info[address]?.name ?? ""), when: info[address]?.when }))
  }

  dismissBadLink() {
    this.state.badLink = false
    this.emit()
  }

  /* Jump back in on Home: find a recent server in Recent. */
  findRecent(address: string) {
    this.find(address, "recent")
  }
  /* Show one server in the list that has it, and ask it again. */
  find(
    address: string,
    tab = this.recent.includes(address) ? "recent" : this.favorites.has(address) ? "favorites" : "servers"
  ) {
    this.resetFilters()
    this.state.search = address
    this.env.location.hash = tab
    this.navigate(true)
  }

  /* Connect to an address: once typing pauses, ask that one server. Join joins the one that answered. */
  openConnect() {
    this.state.connect = { ...this.state.connect, open: true }
    this.checkTarget()
  }
  closeConnect() {
    if (!this.state.connect.open) {
      return
    }
    this.stopTyping()
    this.state.connect = { ...this.state.connect, open: false, password: "", favorite: false }
    this.emit()
  }
  setTarget(value: string) {
    const { connect } = this.state
    // A desktop link can carry the password. It fills an empty field and stays out of the address.
    this.state.connect = {
      ...connect,
      target: value,
      password: connect.password || parseServer(value)?.password || "",
    }
    this.checkTarget()
  }
  setPassword(value: string) {
    this.state.connect = { ...this.state.connect, password: value }
    this.emit()
  }
  setFavorite(favorite: boolean) {
    this.state.connect = { ...this.state.connect, favorite }
    this.emit()
  }
  private stopTyping() {
    ++this.connectId
    if (this.typing !== null) {
      this.env.clearTimeout(this.typing)
    }
    this.typing = null
  }
  checkTarget() {
    this.stopTyping()
    const { connect } = this.state
    // A join code is read here and nowhere else.
    const code = readJoinCode(connect.target)
    const input = code
      ? code.address && !isPrivateAddress(code.address)
        ? code
        : null
      : parseServer(connect.target)
    const check = input
      ? "checking"
      : code
        ? code.address
          ? "code-network"
          : "code-wrong"
        : connect.target.trim()
          ? "invalid"
          : ""
    this.state.connect = { ...connect, check, asked: input?.address ?? "", server: null }
    if (input) {
      const id = this.connectId
      this.typing = this.env.setTimeout(() => {
        this.typing = null
        void this.askTarget(input.address, id)
      }, typingPause)
    }
    this.emit()
  }
  private async askTarget(address: string, id: number) {
    const relay = this.fixedRelay() || (await this.relay())
    if (id !== this.connectId) {
      return
    }
    const { result, server } = relay
      ? await this.list.ask(relay, address)
      : { result: "offline", server: null }
    // A refresh that starts meanwhile ends the question without an answer.
    if (id !== this.connectId) {
      return
    }
    this.state.connect = {
      ...this.state.connect,
      check: connectChecks.has(result) ? result : "silent",
      server: server ?? null,
    }
    this.emit()
  }
  /* What the sheet says under the address. */
  connectLine(): { tone: "ok" | "none" | "warn" | "bad"; text: string; help?: string } | null {
    const { check, target, asked, server } = this.state.connect
    const code = readJoinCode(target)
    if (check === "checking") {
      return { tone: "none", text: `Asking ${asked}…` }
    }
    if (check === "ready" && server) {
      const players = `${server.players ?? "–"} of ${server.capacity || "–"} players`
      const parts = [
        `${server.name.replaceAll(/\^\d/g, "")} answered`,
        mapName(server.map),
        players,
        `${server.ping} ms`,
      ]
      if (server.locked) {
        parts.push("needs a password")
      }
      if (server.punkbuster) {
        return {
          tone: "warn",
          text: [...parts, "needs PunkBuster"].join(" · "),
          help: "CoD2 Unbound doesn’t include it, and this server lets nobody in without it.",
        }
      }
      const input = parseServer(target)
      const named = canonicalAddress(asked) !== server.address
      return {
        tone: "ok",
        text: parts.join(" · "),
        help: code
          ? `This code stands for ${server.address}.`
          : input?.link
            ? `The link names ${server.address}.`
            : named
              ? `${asked.replace(/:\d+$/, "")} is ${server.address}.`
              : undefined,
      }
    }
    if (check === "invalid") {
      return {
        tone: "bad",
        text: "Use a host name or IP address, with an optional port from 1 to 65535. For example, 203.0.113.24:28960.",
      }
    }
    if (check === "code-wrong") {
      return {
        tone: "bad",
        text: "This join code can’t be right.",
        help: "Compare it with the one your friend sent, or ask for the address.",
      }
    }
    if (check === "code-network") {
      return {
        tone: "bad",
        text: "This code is for people on the host’s own network.",
        help: "A web page reaches only servers on the internet. CoD2 Unbound for Mac and Windows can join this one from that network.",
      }
    }
    const problem = serverProblem(check, asked)
    if (code && problem && check === "silent") {
      problem.help =
        "The code itself is right. The server may have stopped, or its router doesn’t let you in. A browser can join only a server that answers."
    }
    return problem && { tone: check === "network" ? "bad" : "warn", ...problem }
  }
  /* Join in the sheet: the game opens and joins the server that answered. */
  async joinTarget() {
    const { check, server, password, favorite } = this.state.connect
    if (check !== "ready" || !server || passwordProblem(password)) {
      return
    }
    this.closeConnect()
    this.list.keep(server)
    if (favorite && !this.favorites.has(server.address)) {
      const id = this.joinId
      await this.toggleFavorite(server.address)
      if (id !== this.joinId) {
        return
      }
    }
    this.typed = server.address
    this.start(server.address, this.preferences(), { password })
  }

  pagehide() {
    this.page = null
    this.stop()
  }
}

const stopped = "Refresh stopped"
const listLifetime = 120_000
const connectChecks = new Set([
  "ready",
  "silent",
  "network",
  "name",
  "port",
  "address",
  "invalid",
  "busy",
  "full",
  "offline",
])

/** Why there is no server at an address, from the relay's word for it. A link and the sheet say the same. */
export function serverProblem(result: string, address: string) {
  switch (result) {
    case "silent":
      return {
        text: `Nothing answered at ${address}.`,
        help: "Check the address and port. A browser can join only a server that answers.",
      }
    case "network":
      return {
        text: "This address is inside your own network.",
        help: "A web page reaches only servers on the internet. CoD2 Unbound for Mac and Windows can join this one.",
      }
    case "name":
      return {
        text: `No server is known as ${address.replace(/:\d+$/, "")}.`,
        help: "Check the name with whoever sent it.",
      }
    case "port":
      return {
        text: `The relay can’t reach port ${address.split(":").at(-1)} there.`,
        help: `Check the port. Most servers use ${defaultPort}.`,
      }
    case "address":
      return {
        text: "No server on the public lists has this address.",
        help: "This site reaches only servers on the public lists. CoD2 Unbound for Mac and Windows can join any address.",
      }
    case "busy":
      return { text: "Too many servers were asked in a short time.", help: "Wait a minute, then try again." }
    case "full":
      return {
        text: "All places for players on this site are taken right now.",
        help: "Try again in a few minutes. CoD2 Unbound for Mac and Windows can join any time.",
      }
    case "offline":
      return { text: "The relay didn’t answer.", help: "Check your connection, then try again." }
    default:
      return null
  }
}

/** Whether the list's words say that the relay didn't bring it. */
export const listLost = (status: string) =>
  /^(?:Relay disconnected|Server list unavailable|No relay)/.test(status)

const isKeptServer = (value: unknown): value is KeptServer =>
  !!value &&
  typeof value === "object" &&
  "address" in value &&
  typeof value.address === "string" &&
  "ping" in value &&
  typeof value.ping === "number" &&
  "info" in value &&
  typeof value.info === "string"

/** The last finished list and its time. What it says about a server is still that server's own text. */
function keptList(
  env: Pick<typeof pageEnv, "GameLaunch" | "localStorage">
): { at: number; servers: Array<KeptServer> } | null {
  try {
    const kept: unknown = JSON.parse(env.localStorage.getItem(env.GameLaunch.scope + "serverList") ?? "null")
    if (
      !kept ||
      typeof kept !== "object" ||
      !("at" in kept) ||
      typeof kept.at !== "number" ||
      !(kept.at > 0) ||
      !("servers" in kept) ||
      !Array.isArray(kept.servers)
    ) {
      return null
    }
    return { at: Math.min(kept.at, Date.now()), servers: kept.servers.filter(isKeptServer) }
  } catch {
    return null
  }
}
function keepList(
  env: Pick<typeof pageEnv, "GameLaunch" | "localStorage">,
  at: number,
  servers: Array<KeptServer>
) {
  try {
    env.localStorage.setItem(env.GameLaunch.scope + "serverList", JSON.stringify({ at, servers }))
  } catch {
    /* The next visit starts without a list. */
  }
}

// Home can still offer the address if an old record has no usable map or mode.
function isRecentServer(value: unknown): value is RecentServer {
  return (
    !!value &&
    typeof value === "object" &&
    "name" in value &&
    typeof value.name === "string" &&
    "map" in value &&
    typeof value.map === "string" &&
    "mode" in value &&
    typeof value.mode === "string" &&
    "extended" in value &&
    (typeof value.extended === "boolean" || value.extended === null) &&
    (!("when" in value) || typeof value.when === "number")
  )
}

/** What the launcher last heard from each recent server, by address. */
export function recentInfo(env = pageEnv): Record<string, RecentServer> {
  try {
    const info: unknown = JSON.parse(env.localStorage.getItem(env.GameLaunch.scope + "recentInfo") || "{}")
    if (!info || typeof info !== "object" || Array.isArray(info)) {
      return {}
    }
    const entries: Array<[string, unknown]> = Object.entries(info)
    return Object.fromEntries(
      entries.filter((entry): entry is [string, RecentServer] => isRecentServer(entry[1]))
    )
  } catch {
    return {}
  }
}
