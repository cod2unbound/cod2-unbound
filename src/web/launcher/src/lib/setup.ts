/* First visit and Settings › Game Data › Set Up Again: welcome, game files, CD key, name and config, the two questions
 * about reports and usage data in a build that can send them, ready.
 * The file checks and copying are moved from the hand-written setup.js with their rules unchanged; the key step
 * stores the key with the game page's own encrypted key store (player_key.js). The engine loads only on Launch. */
import type {PlayerConfig} from './profile-config.ts';
import {room} from './attention.ts';
import type {LauncherSettings} from './settings.ts';
import {pageEnv} from './env.ts';
import {bytes} from './game-data.ts';
import {normalizeKey, validKey} from './key.ts';

export const stepNames = {
  welcome: 'Welcome', data: 'Game files', key: 'CD key', yours: 'Make it yours', crash: 'Crash reports', usage: 'Usage data', ready: 'Ready',
} as const;
export type Step = keyof typeof stepNames;
const steps = ['welcome', 'data', 'key', 'yours', 'crash', 'usage', 'ready'] as const satisfies readonly Step[];

/** The two things a player is asked. Each answer is kept at once and can be changed in Settings. */
export type Question = 'crash' | 'usage';
export interface Questions {
  /** Which of them this run asks. A build that has nowhere to send to asks nothing. */
  readonly asked: () => readonly Question[];
  /** Keeps the answer. False when this browser couldn't. */
  readonly answer: (question: Question, yes: boolean) => boolean;
}
type FolderFiles = {files: {size: number}[]};
export type ImportFile = {file: File; path: string};
type Selection = {handle: FileSystemDirectoryHandle | FileSystemFileHandle | null} |
  {files: FileList};
type CopyEvent = {phase: 'scan' | 'done'; bytesTotal?: never} | {
  phase: 'copy' | 'skip' | 'progress';
  bytesDone: number; bytesTotal: number; fileName: string; fileIndex: number; fileCount: number;
};
export type OnCopy = (info: CopyEvent) => void;
export interface CopyOptions {
  /** Refuse a folder that lacks one of the game's sixteen archives. */
  whole?: boolean;
  signal?: AbortSignal;
}

interface SetupEnvironment {
  GameLaunch: Pick<typeof GameLaunch, 'scope'>;
  GameConfig: Pick<typeof GameConfig, 'read'>;
  HostedAssets: Pick<typeof HostedAssets, 'manifest'>;
  Cod2Fs: Pick<typeof Cod2Fs, 'getSavedHandle' | 'hasOpfs' | 'getCacheMeta' | 'enumerateInstall' |
    'ingestHandle' | 'folderFiles' | 'cacheFolderFiles'>;
  PlayerKeyStore?: typeof PlayerKeyStore;
  location: Pick<Location, 'hash'>;
  localStorage: Pick<Storage, 'getItem' | 'setItem'>;
  sessionStorage: Pick<Storage, 'getItem'>;
  document: Pick<Document, 'body' | 'baseURI' | 'createElement'>;
  navigator: Pick<Navigator, 'storage'>;
  Element: typeof Element;
  matchMedia?: typeof matchMedia;
}

interface SetupState {
  open: boolean; steps: readonly Step[]; step: number; busy: boolean; view: Step | 'copying';
  ready: string; hosted: boolean; inspected: boolean; problem: string; status: string;
  /** `left` is about how many seconds the copy still takes, once that can be told. */
  progress: {done: number; total: number; file: string; index: number; count: number; left: number | null} | null;
  /** A folder that isn't the whole game. `names` are the archives it lacks; empty when it has none at all. */
  missing: {folder: string; names: readonly string[]} | null;
  /** What this browser can give this site, when it says. */
  room: number | null;
  short: {need: number; room: number} | null;
  key: string; keyStored: string; keyProblem: string; replacing: boolean;
  config: PlayerConfig | null; configName: string; changed: boolean; name: string; fromConfig: boolean;
  display: 'fullscreen' | 'window';
  summary: {
    files: string; filesDone: boolean; key: boolean; name: string; config: string;
    kept: 'unknown' | 'kept' | 'not-kept';
    /** Whether crash reports are sent, or null when that was not asked. */
    reports: boolean | null;
  } | null;
  result: '' | 'finish';
}

/* Whether the first visit opens setup: on the plain address, #home or a join link (the link then waits for setup and
 * its last step offers to join), never once dismissed, never after a game was started from this tab. */
export function firstVisit(env: SetupEnvironment = pageEnv) {
  const hash = env.location.hash;
  // Match GameLaunch.invitation even when the optional name precedes the address.
  let first = !hash || hash === '#home' || new URLSearchParams(hash.slice(1)).has('join');
  try {
    first = first && !env.localStorage.getItem(env.GameLaunch.scope + 'setup') &&
      !env.localStorage.getItem(env.GameLaunch.scope + 'preferences');
  } catch { /* Allow setup even without persistent storage. */ }
  try { first = first && !env.sessionStorage.getItem(env.GameLaunch.scope + 'launched'); }
  catch { /* Tab storage can also be unavailable. */ }
  return first;
}

// What a full set of the original archives takes.
const gameSize = 3.7e9;

/* What the game needs from a browser. Returns the rows of "This browser can't run the game", or null when it can. */
export function browserCheck(env: SetupEnvironment = pageEnv) {
  let webgl = false;
  try { webgl = !!env.document.createElement('canvas').getContext('webgl2'); } catch { /* Reported below. */ }
  const pointer = typeof env.document.body?.requestPointerLock === 'function' ||
    typeof env.Element?.prototype?.requestPointerLock === 'function';
  const storage = !!env.navigator.storage?.getDirectory || env.document.body.dataset.storage === 'direct';
  if (webgl && pointer && storage) return null;
  return [
    {t: '3D graphics', d: webgl ? 'WebGL 2, which the game draws with.' :
      'The game draws with WebGL 2. It is turned off or missing in this browser.', ok: webgl, state: webgl ? 'Found' : 'Missing'},
    {t: 'Keyboard and mouse', d: 'A mouse the page can capture, so looking around works as in the game.',
      ok: pointer, state: pointer ? 'Found' : 'Missing'},
    {t: 'Room for the game', d: storage ? 'The game needs about 3.7 GB of this browser’s storage on this computer.' :
      'The game needs about 3.7 GB, and this browser gives a site no place to keep it.',
      ok: storage, state: storage ? 'Not measured' : 'Missing'},
  ];
}

/* The same rows with the room this browser really offers. A browser that won't say leaves the row as it is. */
export async function measureRoom<Row extends {t: string; d: string; ok: boolean; state: string}>(rows: Row[], env: SetupEnvironment = pageEnv) {
  const last = rows.at(-1);
  if (!last?.ok) return rows;
  let estimate: StorageEstimate = {};
  try { estimate = await env.navigator.storage.estimate(); } catch { /* Not every browser says. */ }
  const {quota, usage = 0} = estimate;
  if (quota === undefined) return rows;
  const left = Math.max(0, quota - usage), ok = left >= gameSize;
  const size = roomWords(left);
  return [...rows.slice(0, -1), {...last, ok, state: ok ? 'Enough' : 'Too little',
    d: `The game needs about 3.7 GB. This browser can give this site about ${size}.`}];
}

export const roomWords = (left: number) => left >= 1e10 ? Math.floor(left / 1e9) + ' GB' : bytes(left);

/* A phone or tablet: touch only, no fine pointer and no hover. */
export function phone(env: SetupEnvironment = pageEnv) {
  const query = (q: string) => env.matchMedia?.(q).matches;
  return !!query('(pointer: coarse)') && !query('(any-pointer: fine)') && !query('(hover: hover)');
}

export class Setup {
  readonly env;
  readonly paired;
  readonly settings;
  readonly direct;
  readonly listeners;
  readonly keys;
  readonly questions;
  check: object | null;
  state: SetupState;
  /** Told of a step the player passed over. */
  skipped: ((step: Step) => void) | null = null;
  private copying: AbortController | null = null;
  private copyStart = 0;

  constructor(
    {paired, settings, questions = {asked: () => [], answer: () => true}}: {paired: boolean; settings: LauncherSettings; questions?: Questions},
    env: SetupEnvironment = pageEnv,
  ) {
    this.questions = questions;
    this.env = env;
    this.paired = paired;
    this.settings = settings;
    this.direct = env.document.body.dataset.storage === 'direct';
    this.listeners = new Set<() => void>();
    this.check = null;
    this.keys = env.PlayerKeyStore ? new env.PlayerKeyStore() : null;
    this.state = this.initial();
  }
  initial(): SetupState {
    const asked = this.questions.asked();
    return {
      open: false, steps: steps.filter(step => (step !== 'crash' && step !== 'usage') || asked.includes(step)), step: 0, busy: false, view: 'welcome', ready: '', hosted: false, inspected: false,
      problem: '', status: '', progress: null, missing: null, short: null, room: null,
      key: '', keyStored: '', keyProblem: '', replacing: false,
      config: null, configName: '', changed: false, name: '', fromConfig: false, display: 'fullscreen',
      summary: null, result: '',
    };
  }
  subscribe(listener: () => void) {
    this.listeners.add(listener);
    return () => this.listeners.delete(listener);
  }
  set(patch: Partial<SetupState>) {
    this.state = {...this.state, ...patch};
    for (const listener of this.listeners) listener();
  }

  private savedYours() {
    const name = this.settings.preferences.name;
    const display = this.settings.preferences.display || 'fullscreen';
    try {
      const config = this.settings.pending();
      const configName = config ? this.settings.page.configName || 'config_mp.cfg' : '';
      return {name, display, config, configName, changed: false, fromConfig: false};
    } catch {
      return {name, display, config: null, configName: '', changed: true, fromConfig: false};
    }
  }

  open() {
    this.set({...this.initial(), ...this.savedYours(), open: true});
    this.loadKey();
    room(this.env).then(found => { if (found) this.set({room: found.left}); });
  }
  async loadKey() {
    if (!this.keys) return;
    try {
      const saved = await this.keys.load();
      if (saved && validKey(saved)) this.set({keyStored: saved.slice(-4)});
    } catch { /* A missing or unreadable key leaves the field empty. */ }
  }
  show(step: number) {
    this.set({step, view: this.state.steps[step], problem: '', keyProblem: '', missing: null, short: null});
  }

  rememberDismissal() {
    try { this.env.localStorage.setItem(this.env.GameLaunch.scope + 'setup', '1'); }
    catch { /* Continue without a saved preference. */ }
  }
  /* Close setup. `servers` goes to the Servers page (Find a Server on the last step). */
  finish(result: SetupState['result'] = 'finish', servers = false) {
    this.rememberDismissal();
    this.set({open: false, result});
    if (servers) this.env.location.hash = 'servers';
  }
  /* Not Now on the last step after a join link: setup is done, the link is dropped, and Home shows. */
  notNow() {
    this.finish('');
    this.env.location.hash = 'home';
  }
  cancel() {
    if (this.check) this.check = null;
    else if (this.state.busy) return false;
    this.finish('');
    return true;
  }

  private get at() { return this.state.steps[this.state.step]; }
  private forward() {
    const next = this.state.step + 1;
    if (this.state.steps[next] === 'ready') return this.summary();
    this.show(next);
  }
  async next() {
    if (this.state.busy) return;
    switch (this.at) {
      case 'welcome': return this.filesStep();
      case 'data': return this.state.ready && this.forward();
      case 'key': return this.saveKey();
      case 'yours': return this.saveYours();
      case 'crash': case 'usage': return this.answer(this.at, true);
      case 'ready': return this.finish('finish');
    }
  }
  back() {
    if (this.state.busy || this.state.step === 0) return;
    this.show(this.state.step - 1);
  }
  /* The second button of each step: Cancel while files are copied, Skip for Now on the key and name steps, Don’t Send on
     the questions, Find a Server on the last. */
  skip() {
    if (this.copying) return this.copying.abort(new DOMException('Cancelled', 'AbortError'));
    if (this.at !== 'ready') this.skipped?.(this.at);
    switch (this.at) {
      case 'key': return this.forward();
      case 'yours':
        this.resetYours();
        return this.forward();
      case 'crash': case 'usage': return this.answer(this.at, false);
      case 'ready': return this.finish('finish', true);
    }
  }
  private answer(question: Question, yes: boolean) {
    if (this.questions.answer(question, yes)) return this.forward();
    this.set({problem: 'This browser couldn’t save your answer, so nothing is sent. Choose Don’t Send to go on, or allow site storage and try again.'});
    // A no needs nothing to be saved: without an answer nothing is sent either.
    if (!yes) this.forward();
  }

  dataReady(message: string, hosted = false) {
    this.set({ready: message, hosted, status: message, missing: null, short: null});
  }

  async filesStep() {
    this.show(1);
    if (this.state.inspected) return;
    const env = this.env;
    this.set({busy: true, status: 'Checking game files…'});
    const current = this.check = {};
    try {
      const folders = this.paired ? ['stock/', 'cod2x/'] : [''];
      const available = [];
      for (const path of folders) {
        const manifest = await env.HostedAssets.manifest(new URL(path + 'game-data/', env.document.baseURI));
        if (this.check !== current) return;
        if (manifest) available.push(path);
      }
      if (available.length === folders.length) {
        this.dataReady(this.paired ? 'File lists found for both editions.' : 'Multiplayer file list found.', true);
        return;
      }
      if (available.length) this.set({problem: 'Only one edition has a file list. Choose a folder for the other edition.'});
      this.set({status: ''});
      if (this.direct) {
        const handle = await env.Cod2Fs.getSavedHandle();
        if (current === this.check && handle) this.dataReady('Folder remembered. You may need to allow access at launch.');
      } else if (env.Cod2Fs.hasOpfs()) {
        const meta = await env.Cod2Fs.getCacheMeta();
        if (current === this.check && meta?.files.length) this.dataReady(describe(meta.files) + ' in this browser’s storage.');
      }
    } catch {
      if (this.check !== current) return;
      this.set({status: '', problem: 'Could not check saved files. You can try again when you launch.'});
    } finally {
      if (this.check === current) {
        this.check = null;
        this.set({inspected: true, busy: false});
      }
    }
  }

  progress(info: CopyEvent) {
    if (info.phase === 'scan') this.set({status: 'Checking the selected folder…'});
    if (!info.bytesTotal) return;
    this.copyStart ||= Date.now();
    const spent = (Date.now() - this.copyStart) / 1000;
    // The first files say little about the rest.
    const left = info.bytesDone > 0 && spent > 2 ? spent * (info.bytesTotal - info.bytesDone) / info.bytesDone : null;
    this.set({view: 'copying', progress: {done: info.bytesDone, total: info.bytesTotal, file: info.fileName || '',
      index: info.fileIndex, count: info.fileCount, left}});
  }

  /* Add your game files: a folder picked with the File System Access API, from a folder input, or dropped. */
  async selectFolder(getSelection: () => Promise<Selection>) {
    const env = this.env;
    if (this.state.busy || this.at !== 'data' || this.state.hosted) return;
    this.set({busy: true, problem: '', missing: null, short: null});
    this.copyStart = 0;
    let folder = '';
    try {
      const selection = await getSelection();
      const fs = env.Cod2Fs;
      const progress: OnCopy = info => this.progress(info);
      let meta: FolderFiles;
      if ('handle' in selection) {
        const {handle} = selection;
        if (handle?.kind !== 'directory') throw Error('Choose a folder containing the game.');
        folder = handle.name;
        if (this.direct) {
          const install = await fs.enumerateInstall(handle, {whole: true});
          this.dataReady(describe(install.files) + ' in the selected folder.');
          return;
        }
        if (!fs.hasOpfs()) throw Error('Browser storage is unavailable. Choose the folder at launch.');
        this.copying = new AbortController();
        meta = await fs.ingestHandle(handle, progress, {whole: true, signal: this.copying.signal});
      } else {
        if (this.direct) throw Error('Choose your folder when the game starts on this browser.');
        if (!fs.hasOpfs()) throw Error('Browser storage is unavailable. Choose the folder at launch.');
        const wanted = fs.folderFiles(selection.files);
        folder = selection.files[0]?.webkitRelativePath?.split('/')[0] ?? '';
        if (!wanted.length) {
          this.set({status: this.state.ready, missing: {folder: folder || 'That folder', names: []}});
          return;
        }
        this.copying = new AbortController();
        meta = await fs.cacheFolderFiles(wanted, progress, {whole: true, signal: this.copying.signal});
      }
      this.dataReady(describe(meta.files) + ' in this browser’s storage.');
    } catch (cause) {
      const error = cause instanceof Error || cause instanceof DOMException ? cause : Error(String(cause));
      if (error.name === 'AbortError') this.set({status: this.state.ready || ''});
      else if (error.name === 'InstallSpaceError' &&
               'need' in error && typeof error.need === 'number' && 'room' in error && typeof error.room === 'number') {
        this.set({status: this.state.ready || '', short: {need: error.need, room: error.room}});
      } else if (error.name === 'QuotaExceededError') {
        let estimate: StorageEstimate = {};
        try { estimate = await env.navigator.storage.estimate(); } catch { /* Shown without numbers. */ }
        const {quota, usage} = estimate;
        const room = quota === undefined || usage === undefined ? 0 : Math.max(0, quota - usage);
        this.set({status: this.state.ready || '', short: {need: this.state.progress?.total || 0, room}});
      } else if (error.name === 'InstallPartError' && 'missing' in error && Array.isArray(error.missing)) {
        this.set({status: this.state.ready || '', missing: {folder: folder || 'That folder', names: error.missing.map(String)}});
      } else if (/does not look like|No game archives|No nonempty/.test(error.message)) {
        this.set({status: this.state.ready || '', missing: {folder: folder || 'That folder', names: []}});
      } else this.set({status: this.state.ready || '', problem: error.message});
    } finally {
      this.copying = null;
      this.set({busy: false, view: 'data', progress: null});
    }
  }

  setKey(value: string) { this.set({key: value, keyProblem: ''}); }
  /* Continue on the CD key step: a typed key must pass the game's own checksum; it is then stored encrypted. */
  async saveKey() {
    const key = normalizeKey(this.state.key);
    if (!key) {
      if (this.state.keyStored && !this.state.replacing) return this.forward();
      return this.set({keyProblem: 'Enter your key, or choose Skip for Now.'});
    }
    if (!validKey(key)) return this.set({keyProblem: 'That key doesn’t match its checksum. Check each character and try again.'});
    if (!this.keys) return this.set({keyProblem: 'This browser cannot store the key. Enter it in the game instead.'});
    this.set({busy: true});
    try {
      await this.keys.save(key);
      this.set({key: '', keyStored: key.slice(-4), replacing: false});
      this.forward();
    } catch {
      this.set({keyProblem: 'This browser could not store the key. Enter it in the game instead.'});
    } finally { this.set({busy: false}); }
  }
  replaceKey() { this.set({replacing: true, key: ''}); }

  useDefaults() {
    this.set({config: null, configName: '', changed: true, problem: '',
      name: this.state.fromConfig ? '' : this.state.name, fromConfig: false});
  }
  async readConfig(file: File | undefined) {
    if (!file || this.state.busy) return;
    this.set({busy: true});
    try {
      const config = await this.env.GameConfig.read(file);
      const name = configuredName(await file.text());
      const patch = {config, configName: file.name, changed: true, problem: ''};
      // A file can replace its own suggestion, but a player’s edit takes precedence.
      if (this.state.fromConfig || !this.state.name) this.set({...patch, name, fromConfig: !!name});
      else this.set(patch);
    } catch (error) { this.set({problem: error instanceof Error ? error.message : String(error)}); }
    finally { this.set({busy: false}); }
  }
  setName(name: string) { this.set({name, fromConfig: false}); }
  setDisplay(display: SetupState['display']) { this.set({display}); }
  resetYours() {
    this.set(this.savedYours());
  }
  saveYours() {
    const {name, display, changed, config, configName} = this.state;
    try {
      this.settings.save({...this.settings.preferences, name: name.trim(), display}, changed ? config : undefined,
        changed ? {...this.settings.page, configName: config ? configName : ''} : this.settings.page);
      this.set({changed: false, config: this.settings.pending()});
      this.forward();
    } catch (error) { this.set({problem: error instanceof Error ? error.message : String(error)}); }
  }
  async summary() {
    this.show(this.state.steps.indexOf('ready'));
    let kept: NonNullable<SetupState['summary']>['kept'] = 'unknown';
    try { kept = await this.env.navigator.storage.persisted() ? 'kept' : 'not-kept'; } catch { /* Not reported. */ }
    this.set({summary: {
      files: (this.state.ready || 'Choose a game folder when you launch.').replace(/\.$/, ''),
      filesDone: !!this.state.ready,
      key: !!this.state.keyStored,
      name: this.settings.preferences.name || 'Game profile',
      config: this.state.config ? 'Your name, with your own ' + (this.state.configName || 'config') : 'Your name, with the game’s defaults',
      kept,
      reports: this.state.steps.includes('crash') ? this.settings.page.crashReports === 'yes' : null,
    }});
  }
}

const describe = (files: FolderFiles['files']) => bytes(files.reduce((sum, file) => sum + file.size, 0));

/* The name a config would give the player: its last seta name line, without colour codes counted. */
export function configuredName(text: string) {
  let found = '';
  for (const line of String(text).split(/[\r\n]+/)) {
    const match = /^\s*seta?\s+name\s+(?:"([^"]*)"|(\S+))\s*$/i.exec(line);
    if (match) found = (match[1] ?? match[2]).trim();
  }
  return /^[a-zA-Z0-9 ._()^|[\]{}!@#=-]{1,31}$/.test(found) ? found : '';
}
