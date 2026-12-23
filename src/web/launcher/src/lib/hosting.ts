/* Servers > Hosting: the servers a player keeps in this browser. The list is in plain storage and never holds a
 * password; those are encrypted, by server (HostedPasswords). Every change reads the stored list first, so two tabs
 * can edit different servers. Nothing is contacted here. */
import type {GameEdition} from '../core/game-settings.ts';
import {missingModMessage, serverGameTypes} from '../core/hosted-content.ts';
import type {HostedContent} from '../core/hosted-content.ts';
import {gameTypes, matchModes, newHostedServer, randomPassword} from '../core/hosted-server.ts';
import type {HostedServer} from '../core/hosted-server.ts';
import {isMapName, safePassword, safeValue} from '../core/hosting-config.ts';
import {passwordProblem} from '../core/server-address.ts';
import {pageEnv} from './env.ts';

/** The games a browser can host for others. CoD2x joins when its host checks who joins, as the relay requires. */
export const hostEngines: readonly GameEdition[] = ['original'];
/** How a server starts: in the player's game, so Start opens it. When a server runs beside the game, this is what changes. */
export const hostStart = {label: 'Start and Play', hint: 'The game opens here, with you as the first player.'};
export const playerCounts = [2, 4, 6, 8, 10, 12, 14, 16, 20, 24, 32];
export const nameLength = 64;
export const passwordLength = 32;

export type HostPhase =
  | {at: 'stopped' | 'starting' | 'running'}
  /** The site refused or didn't answer, or the server ended with an error. */
  | {at: 'failed'; why: 'busy' | 'limit' | 'offline' | 'error'}
  /** The page was reloaded while it ran. */
  | {at: 'reloaded'}
  /** It runs in another tab of this browser. */
  | {at: 'elsewhere'};

export type ZpamState =
  | {at: 'missing'; version?: string; bytes?: number}
  | {at: 'getting'; version: string; bytes: number; received: number}
  | {at: 'ready'; version: string};

/** Why a server can't be started as it is. */
export type Blocker = 'edition' | 'password' | 'lost' | 'mod' | 'zpam' | 'second' | 'elsewhere';

export interface HostingState {
  open: boolean;
  servers: HostedServer[];
  /** The server shown, or null while the new one is in front. */
  selection: string | null;
  /** A new server, not saved yet. */
  draft: HostedServer | null;
  /** The running server whose settings are shown. */
  editing: string | null;
  phases: Record<string, HostPhase>;
  contents: Record<string, HostedContent>;
  zpam: ZpamState;
  /** The passwords are still being read. */
  reading: boolean;
  /** Servers whose password to join this browser no longer has. */
  lost: string[];
}

/* What plain storage holds of a server. */
type SavedServer = Omit<HostedServer, 'joinPassword' | 'adminPassword'> & {
  /** It has a password to join. Without it the server must not start: it would be open to everyone. */
  locked: boolean;
  /** When its passwords were kept, 0 when they could not be. */
  saved: number;
};
interface Passwords { join: string; admin: string }

interface Environment {
  GameLaunch: Pick<typeof GameLaunch, 'scope'>;
  HostedPasswords: new () => Pick<HostedPasswords, 'load' | 'save' | 'forget'>;
  localStorage: Pick<Storage, 'getItem' | 'setItem'>;
  location: Pick<Location, 'hash'>;
}
interface Options {
  env?: Environment;
  notify: (message: string) => void;
  /** Starts a saved server. */
  play?: (server: HostedServer) => void;
}

const empty: HostedContent = [];
/** Whether the server's config takes this password as it is typed, and players can type it to join. */
export const passwordFits = (password: string) => safePassword(password) === password && passwordProblem(password) === null;
const stopped: HostPhase = {at: 'stopped'};

/* One saved server, or null when it is not one. A value this version doesn't know becomes the default. */
function readServer(value: unknown): SavedServer | null {
  if (!value || typeof value !== 'object') return null;
  const saved: Partial<Record<keyof SavedServer, unknown>> = value;
  const {joinPassword: _join, adminPassword: _admin, ...base} = newHostedServer('', 'original');
  const text = (field: unknown, fallback: string, limit: number) => typeof field === 'string' ? field.slice(0, limit) : fallback;
  if (typeof saved.id !== 'string' || !/^[\w-]{1,64}$/.test(saved.id)) return null;
  const rotation = Array.isArray(saved.maps) ? [...new Set(saved.maps.filter(map => typeof map === 'string' && isMapName(map)))] : [];
  const mod = text(saved.mod, '', 32), gameType = text(saved.gameType, base.gameType, 64);
  return {
    ...base,
    id: saved.id,
    name: text(saved.name, '', nameLength),
    engine: saved.engine === 'cod2x' ? 'cod2x' : 'original',
    reach: saved.reach === 'listed' ? 'listed' : 'network',
    players: playerCounts.find(count => count === saved.players) ?? base.players,
    rules: saved.rules === 'zpam' ? 'zpam' : 'public',
    gameType: mod && isMapName(gameType) || gameTypes.some(type => type.id === gameType) ? gameType : base.gameType,
    friendlyFire: saved.friendlyFire === true,
    matchMode: matchModes.find(mode => mode.id === saved.matchMode)?.id ?? base.matchMode,
    maps: rotation.length ? rotation : base.maps,
    mod,
    allowDownload: saved.allowDownload !== false,
    downloadAddress: text(saved.downloadAddress, '', 256),
    locked: saved.locked === true,
    saved: typeof saved.saved === 'number' ? saved.saved : 0,
  };
}

export class Hosting {
  readonly env;
  readonly key;
  readonly notify;
  readonly play;
  readonly listeners = new Set<() => void>();
  state: HostingState = {
    open: false, servers: [], selection: null, draft: null, editing: null, phases: {}, contents: {},
    zpam: {at: 'missing'}, reading: false, lost: [],
  };
  private saved: SavedServer[];
  /* The last write failed: the list in memory is the newer one. */
  private ahead = false;
  private passwords = new Map<string, Passwords>();
  /* Which save of a server's passwords is in memory. */
  private known = new Map<string, number>();
  private unsaved = new Set<string>();
  private saving: Promise<void> = Promise.resolve();
  private reads = 0;

  constructor({env = pageEnv, notify, play}: Options) {
    this.env = env;
    this.notify = notify;
    this.play = play;
    this.key = env.GameLaunch.scope + 'hosting';
    this.saved = this.stored() ?? [];
    this.show({selection: this.saved[0]?.id ?? null});
  }

  subscribe(listener: () => void) {
    this.listeners.add(listener);
    return () => this.listeners.delete(listener);
  }
  private show(patch: Partial<HostingState> = {}) {
    const next = {...this.state, ...patch};
    next.servers = this.saved.map(({locked: _locked, saved: _saved, ...server}) => {
      const {join = '', admin = ''} = this.passwords.get(server.id) ?? {};
      return {...server, joinPassword: join, adminPassword: admin};
    });
    const has = (id: string | null) => next.servers.some(server => server.id === id);
    if (!has(next.selection)) next.selection = next.draft ? null : next.servers[0]?.id ?? null;
    if (!has(next.editing)) next.editing = null;
    next.lost = next.lost.filter(has);
    this.state = next;
    for (const listener of this.listeners) listener();
  }

  /* The stored list, or null when this browser doesn't give it. */
  private stored(): SavedServer[] | null {
    if (this.ahead) return null;
    try {
      const list: unknown = JSON.parse(this.env.localStorage.getItem(this.key) || '[]');
      if (!Array.isArray(list)) return null;
      const servers = new Map(list.map(readServer).filter(server => server !== null).map(server => [server.id, server]));
      return [...servers.values()];
    } catch { return null; }
  }
  private change(edit: (servers: SavedServer[]) => SavedServer[], patch?: Partial<HostingState>) {
    this.saved = edit(this.stored() ?? this.saved);
    try {
      this.env.localStorage.setItem(this.key, JSON.stringify(this.saved));
      this.ahead = false;
    } catch {
      this.ahead = true;
      this.notify('Your servers couldn’t be saved in this browser. They are kept until you close this page.');
    }
    this.show(patch);
  }

  /* Follow the address bar. The passwords are read when the page is first shown. */
  navigate() {
    const open = this.env.location.hash === '#hosting';
    if (open !== this.state.open) this.show({open});
    if (open) void this.readPasswords();
  }
  /* Another tab changed the list. */
  reload(key: string | null) {
    if (key !== null && key !== this.key) return;
    this.saved = this.stored() ?? this.saved;
    this.show();
    if (this.state.open) void this.readPasswords();
  }

  private async readPasswords() {
    const due = this.saved.filter(server => this.known.get(server.id) !== server.saved);
    if (!due.length) return;
    for (const server of due) this.known.set(server.id, server.saved);
    this.reads++;
    this.show({reading: true});
    const store = new this.env.HostedPasswords();
    await Promise.all(due.map(async ({id, saved, locked}) => {
      const kept = saved ? await store.load(id).catch(() => null) : null;
      // Typed in this tab, or saved again in the other one, while this was read.
      if (this.unsaved.has(id) || this.known.get(id) !== saved) return;
      if (kept) this.passwords.set(id, {join: String(kept.join ?? ''), admin: String(kept.admin ?? '')});
      else this.passwords.delete(id);
      const lost = this.state.lost.filter(other => other !== id);
      this.state = {...this.state, lost: locked && !kept?.join ? [...lost, id] : lost};
    }));
    this.show({reading: --this.reads > 0});
  }
  private keepPasswords(id: string, passwords: Passwords) {
    this.passwords.set(id, passwords);
    this.unsaved.add(id);
    this.saving = this.saving.then(async () => {
      // One write for everything typed since the last one.
      const latest = this.passwords.get(id);
      if (!this.unsaved.has(id) || !latest) return;
      let saved = 0;
      try {
        await new this.env.HostedPasswords().save(id, latest);
        saved = Date.now();
      } catch { this.notify('The passwords couldn’t be saved in this browser. They are kept until you close this page.'); }
      // More was typed meanwhile: its own turn is next.
      if (this.passwords.get(id) !== latest) return;
      this.unsaved.delete(id);
      this.known.set(id, saved);
      this.change(servers => servers.map(server => server.id === id ? {...server, locked: !!latest.join, saved} : server));
    });
    return this.saving;
  }

  phase(id: string) { return this.state.phases[id] ?? stopped; }
  content(id: string) { return this.state.contents[id] ?? empty; }
  /** The server in front: the new one, or the chosen one. */
  current() {
    const {draft, selection, servers} = this.state;
    return selection === null ? draft : servers.find(server => server.id === selection) ?? null;
  }
  /** The server that runs in this tab. A tab runs one. */
  running() {
    return this.state.servers.find(({id}) => ['starting', 'running'].includes(this.phase(id).at)) ?? null;
  }
  blocker(server: HostedServer): Blocker | null {
    const running = this.running();
    if (running && running.id !== server.id) return 'second';
    if (this.phase(server.id).at === 'elsewhere') return 'elsewhere';
    if (!hostEngines.includes(server.engine)) return 'edition';
    if (this.state.lost.includes(server.id)) return 'lost';
    if (!passwordFits(server.joinPassword) || !passwordFits(server.adminPassword)) return 'password';
    if (missingModMessage(server, this.content(server.id)) !== null) return 'mod';
    if (server.rules === 'zpam' && this.state.zpam.at !== 'ready') return 'zpam';
    return null;
  }

  select(id: string | null) { this.show({selection: id, editing: null}); }
  edit(id: string | null) { this.show({editing: id}); }

  /* A name no saved server has: "My Server", then "My Server 2". */
  private freeName(base: string) {
    const names = new Set(this.saved.map(server => server.name.toLowerCase()));
    let name = base;
    for (let count = 2; names.has(name.toLowerCase()); count++) name = `${base} ${count}`;
    return name;
  }
  /* A new server that was already begun is shown again, not replaced. */
  create() {
    const draft = this.state.draft ?? {...newHostedServer(crypto.randomUUID(), hostEngines[0]), name: this.freeName('My Server')};
    this.show({draft, selection: null, editing: null});
  }
  cancelDraft() { this.show({draft: null, selection: this.state.selection ?? this.saved[0]?.id ?? null}); }

  /** Change the server in front. A saved one is saved at once, a running one uses it the next time it starts. */
  update(id: string, patch: Partial<Omit<HostedServer, 'id'>>) {
    if (this.state.draft?.id === id) return this.show({draft: {...this.state.draft, ...patch}});
    const server = this.state.servers.find(one => one.id === id);
    if (!server) return;
    const {joinPassword, adminPassword, ...rest} = patch;
    if ((joinPassword !== undefined || adminPassword !== undefined) && !this.state.reading) {
      if (joinPassword !== undefined) this.state = {...this.state, lost: this.state.lost.filter(other => other !== id)};
      void this.keepPasswords(id, {join: joinPassword ?? server.joinPassword, admin: adminPassword ?? server.adminPassword});
    }
    if (Object.keys(rest).length) this.change(servers => servers.map(one => one.id === id ? {...one, ...rest} : one));
    else this.show();
  }
  /** A server always has a name once its field is left. */
  finishName(id: string) {
    const server = this.current();
    if (server?.id === id && !safeValue(server.name)) this.update(id, {name: this.freeName('My Server')});
  }

  /* The rotation of the server in front. It always keeps one map. */
  addMap(map: string) {
    const server = this.current();
    if (server && isMapName(map) && !server.maps.includes(map)) this.update(server.id, {maps: [...server.maps, map]});
  }
  removeMap(map: string) {
    const server = this.current();
    if (server && server.maps.length > 1) this.update(server.id, {maps: server.maps.filter(other => other !== map)});
  }
  /** Put a map in another map's place. Gives its new place, or null when nothing moved. */
  moveMap(map: string, place: number) {
    const server = this.current(), from = server?.maps.indexOf(map) ?? -1;
    if (!server || from < 0 || place === from || place < 0 || place >= server.maps.length) return null;
    const maps = server.maps.toSpliced(from, 1).toSpliced(place, 0, map);
    this.update(server.id, {maps});
    return place;
  }
  /** The mod the server starts with. A game type that only the old one had goes back to the first. */
  chooseMod(mod: string) {
    const server = this.current();
    if (!server) return;
    const types = serverGameTypes({...server, mod}, this.content(server.id));
    this.update(server.id, {mod, ...(types.some(type => type.id === server.gameType) ? {} : {gameType: gameTypes[0]!.id})});
  }

  private add({joinPassword, adminPassword, ...server}: HostedServer, patch: Partial<HostingState> = {}) {
    const lost = this.state.lost.includes(server.id);
    // Before the list: whoever reads the new server next gets it with its passwords.
    this.passwords.set(server.id, {join: joinPassword, admin: adminPassword});
    this.change(servers => [...servers, {...server, locked: lost || !!joinPassword, saved: 0}], {...patch, selection: server.id});
    if (lost) this.known.set(server.id, 0);
    else void this.keepPasswords(server.id, {join: joinPassword, admin: adminPassword});
    return server.id;
  }
  /** Keep the new server. Gives its id. */
  saveDraft() {
    const {draft} = this.state;
    if (!draft) return null;
    return this.add({
      ...draft, name: safeValue(draft.name) ? draft.name : this.freeName('My Server'), adminPassword: draft.adminPassword || randomPassword(),
    }, {draft: null});
  }
  duplicate(id: string) {
    const server = this.state.servers.find(one => one.id === id);
    // Its passwords come along, so they have to be read first.
    if (!server || this.state.reading) return null;
    const copy = {...server, id: crypto.randomUUID(), name: this.freeName(('Copy of ' + server.name).slice(0, nameLength - 4))};
    if (this.state.lost.includes(id)) this.state = {...this.state, lost: [...this.state.lost, copy.id]};
    return this.add(copy);
  }
  /** Delete a server for good. One that runs is stopped first, by its own button. */
  async remove(id: string) {
    if (['starting', 'running', 'elsewhere'].includes(this.phase(id).at)) return false;
    this.unsaved.delete(id);
    this.passwords.delete(id);
    this.known.delete(id);
    const {[id]: _phase, ...phases} = this.state.phases, {[id]: _content, ...contents} = this.state.contents;
    this.change(servers => servers.filter(server => server.id !== id), {phases, contents});
    try {
      // A save under way would put them back.
      await this.saving;
      await new this.env.HostedPasswords().forget(id);
    } catch { this.notify('The server is deleted, but this browser kept its encrypted passwords. Clear this site’s data to remove them.'); }
    return true;
  }

  /** Start the server in front, keeping it first when it is new. */
  start() {
    const server = this.current();
    if (!server || this.state.reading || this.blocker(server)) return;
    const id = this.state.selection === null ? this.saveDraft() : server.id;
    const saved = this.state.servers.find(one => one.id === id);
    if (!saved) return;
    if (this.play) this.play(saved);
    else this.notify('Your server is saved. This build can’t start one yet.');
  }
}
