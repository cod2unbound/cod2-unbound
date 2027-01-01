/** Replies and unconfirmed addresses, optionally with a name from Recent. */
export interface ServerReply {
  address: string
  roster: ServerDetails["roster"] | null
  unresolved?: false
  pending: boolean
  /** An older reply, from before this refresh or from the last visit. Only a fresh one lets the player join. */
  kept?: boolean
  /** The relay asked this server for everybody who looks at the list, without the players' names. */
  relayed?: boolean
  name: string
  displayName?: string
  map: string
  mode: string
  mod: string
  extended: boolean | null
  checkingEdition: boolean
  lastKnownEdition: boolean
  players: number | null
  capacity: number | null
  ping: number
  locked: boolean
  punkbuster: boolean
  /** What the server says about itself, as it sent it. Only the ready check reads this. */
  claims?: ServerClaims
}

export interface ServerClaims {
  readonly fields: Readonly<Record<string, string>>
  /** Fields on which its two replies disagree. */
  readonly conflicts: ReadonlyArray<string>
  /** In milliseconds since 1970. */
  readonly observedAt: number
}

export type ServerRow =
  | ServerReply
  | { address: string; unresolved: true; pending: true; lastName?: string; reason?: never }
  | { address: string; unresolved: true; pending: false; lastName?: string; reason: string }

interface ServerDetails {
  address: string
  hostname: string
  mapKey?: string
  map: string
  pending: boolean
  unavailable: boolean
  unresolved: boolean
  canJoin: boolean
  full: boolean
  /** The server lets nobody in without PunkBuster. */
  punkbuster?: boolean
  files?: string
  join: string
  favorite: boolean
  facts: Array<[string, string]>
  roster: Array<{ name: string; displayName?: string; score: string; ping: string }>
  rosterCount: string
  rosterNote: string
  claims?: ServerClaims
  /** Whether a join starts CoD2x. */
  extended?: boolean
}

export interface LaunchPreferences {
  name: string
  display: "" | "window" | "fullscreen"
  renderer: "" | "dx7" | "dx9"
  /** How much of the display's size the 3D picture is drawn with, in percent: one of lib/render-scale.ts. */
  renderScale: number
  preferExtended: boolean
  /** One "dvar value" per line, as typed in Settings › Advanced. */
  extraOptions: string
  matchSummaries: boolean
}

/** What the player has already said on the way into a server. */
export interface JoinAnswers {
  /** Try Anyway, for a server that needs PunkBuster. */
  readonly anyway?: boolean
  /** The other version of the game, for this match. */
  readonly switched?: boolean
  readonly password?: string
  /** The game page keeps the password once the server has let the player in. */
  readonly keep?: boolean
}

/** A join that waits for an answer. */
export interface JoinRequest {
  readonly address: string
  readonly name: string
  readonly options: LaunchPreferences
  readonly answers: JoinAnswers
  readonly fromLink: boolean
}

export interface ServerState {
  page: "servers" | "favorites" | "recent" | null
  search: string
  mode: string
  modes: Array<string>
  version: string
  ping: string
  open: boolean
  active: boolean
  public: boolean
  /** Hides servers that need PunkBuster. */
  noPunkbuster: boolean
  filtersShown: boolean
  refreshing: boolean
  /** How far a refresh of the list has come. */
  progress: { answered: number; total: number } | null
  /** The one server that is being asked again. */
  asking: string | null
  status: string
  rows: Array<ServerRow>
  count: string
  empty: boolean
  showFirst: boolean
  firstLabel: string
  emptyTitle: string
  more: boolean
  selected: string | null
  details: ServerDetails | null
  notice: string
  updated: number | null
  hidden: number
  badLink: boolean
  /** The relay's word for why the server of a link can't be reached. Empty when it just didn't answer. */
  linkProblem: string
  sort: { key: "ping" | "players" | "name"; reverse: boolean }
  invite: { address: string; name: string } | null
  waiting: string | null
  /** The server that needs PunkBuster, and the one whose join lacks a CD key. */
  punkbuster: JoinRequest | null
  keyJoin: JoinRequest | null
  switchJoin: JoinRequest | null
  /** The locked server whose password is being asked for. `saved` is the one kept in this browser, or empty. */
  password: (JoinRequest & { readonly saved: string }) | null
  connect: {
    open: boolean
    target: string
    /** What the sheet knows about the address: "checking", "ready" or the relay's word for why not. */
    check: string
    /** The address or name being asked, with its port. */
    asked: string
    server: ServerReply | null
    password: string
    favorite: boolean
  }
}

export const idleStatus = "Refresh to check listed servers through the relay."

export function initialServerState(): ServerState {
  return {
    page: null,
    search: "",
    mode: "",
    modes: [],
    version: "",
    ping: "",
    open: false,
    active: false,
    public: false,
    noPunkbuster: false,
    filtersShown: false,
    refreshing: false,
    progress: null,
    asking: null,
    status: idleStatus,
    rows: [],
    count: "",
    empty: true,
    showFirst: true,
    firstLabel: "Refresh Server List",
    emptyTitle: "Find a server",
    more: false,
    selected: null,
    details: null,
    notice: "",
    updated: null,
    hidden: 0,
    badLink: false,
    linkProblem: "",
    sort: { key: "ping", reverse: false },
    invite: null,
    waiting: null,
    punkbuster: null,
    keyJoin: null,
    switchJoin: null,
    password: null,
    connect: { open: false, target: "", check: "", asked: "", server: null, password: "", favorite: false },
  }
}
