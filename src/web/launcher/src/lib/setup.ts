/* First visit and Settings › Game Data › Set Up Again: welcome, game files, CD key, name and config, ready.
 * The file checks and copying are moved from the hand-written setup.js with their rules unchanged; the key step
 * stores the key with the game page's own encrypted key store (player_key.js). The engine loads only on Launch. */
import type {PlayerConfig} from './profile-config.ts';
import type {LauncherSettings} from './settings.ts';
import {pageEnv} from './env.ts';
import {bytes} from './game-data.ts';
import {normalizeKey, validKey} from './key.ts';

export const steps = ['welcome', 'data', 'key', 'yours', 'ready'] as const;
export const stepNames = ['Welcome', 'Game files', 'CD key', 'Make it yours', 'Ready'];

type Step = typeof steps[number];
type FolderFiles = {files: {size: number}[]};
export type ImportFile = {file: File; path: string};
type Selection = {handle: FileSystemDirectoryHandle | FileSystemFileHandle | null} |
  {files: FileList};
type CopyEvent = {phase: 'scan' | 'done'; bytesTotal?: never} | {
  phase: 'copy' | 'skip' | 'progress';
  bytesDone: number; bytesTotal: number; fileName: string; fileIndex: number; fileCount: number;
};
export type OnCopy = (info: CopyEvent) => void;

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
  open: boolean; step: number; busy: boolean; view: Step | 'copying';
  ready: string; hosted: boolean; inspected: boolean; problem: string; status: string;
  progress: {done: number; total: number; file: string; index: number; count: number} | null;
  missing: {folder: string} | null;
  short: {need: number; room: number} | null;
  key: string; keyStored: string; keyProblem: string; replacing: boolean;
  config: PlayerConfig | null; configName: string; changed: boolean; name: string; fromConfig: boolean;
  summary: {
    files: string; filesDone: boolean; key: boolean; name: string; config: string;
    kept: 'unknown' | 'kept' | 'not-kept';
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
  const room = Math.max(0, quota - usage), ok = room >= gameSize;
  const size = room >= 1e10 ? Math.floor(room / 1e9) + ' GB' : bytes(room);
  return [...rows.slice(0, -1), {...last, ok, state: ok ? 'Enough' : 'Too little',
    d: `The game needs about 3.7 GB. This browser can give this site about ${size}.`}];
}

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
  check: object | null;
  state: SetupState;

  constructor({paired, settings}: {paired: boolean; settings: LauncherSettings}, env: SetupEnvironment = pageEnv) {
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
    return {
      open: false, step: 0, busy: false, view: 'welcome', ready: '', hosted: false, inspected: false,
      problem: '', status: '', progress: null, missing: null, short: null,
      key: '', keyStored: '', keyProblem: '', replacing: false,
      config: null, configName: '', changed: false, name: '', fromConfig: false,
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
    try {
      const config = this.settings.pending();
      const configName = config ? this.settings.page.configName || 'config_mp.cfg' : '';
      return {name, config, configName, changed: false, fromConfig: false};
    } catch {
      return {name, config: null, configName: '', changed: true, fromConfig: false};
    }
  }

  open() {
    this.set({...this.initial(), ...this.savedYours(), open: true});
    this.loadKey();
  }
  async loadKey() {
    if (!this.keys) return;
    try {
      const saved = await this.keys.load();
      if (saved && validKey(saved)) this.set({keyStored: saved.slice(-4)});
    } catch { /* A missing or unreadable key leaves the field empty. */ }
  }
  show(step: number) {
    this.set({step, view: steps[step], problem: '', keyProblem: '', missing: null, short: null});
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

  async next() {
    const {step, busy} = this.state;
    if (busy) return;
    if (step === 0) return this.filesStep();
    if (step === 1) return this.state.ready && this.show(2);
    if (step === 2) return this.saveKey();
    if (step === 3) return this.saveYours();
    if (step === 4) return this.finish('finish');
  }
  back() {
    if (this.state.busy || this.state.step === 0) return;
    this.show(this.state.step - 1);
  }
  /* The second button of each step: Skip for Now on the key and name steps, Find a Server on the last. */
  skip() {
    const {step} = this.state;
    if (step === 2) return this.show(3);
    if (step === 3) {
      this.resetYours();
      return this.summary();
    }
    if (step === 4) return this.finish('finish', true);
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
    this.set({view: 'copying', progress: {done: info.bytesDone, total: info.bytesTotal, file: info.fileName || '',
      index: info.fileIndex, count: info.fileCount}});
  }

  /* Add your game files: a folder picked with the File System Access API, from a folder input, or dropped. */
  async selectFolder(getSelection: () => Promise<Selection>) {
    const env = this.env;
    if (this.state.busy || this.state.step !== 1 || this.state.hosted) return;
    this.set({busy: true, problem: '', missing: null, short: null});
    try {
      const selection = await getSelection();
      const fs = env.Cod2Fs;
      const progress: OnCopy = info => this.progress(info);
      let meta: FolderFiles;
      if ('handle' in selection) {
        const {handle} = selection;
        if (handle?.kind !== 'directory') throw Error('Choose a folder containing the game.');
        if (this.direct) {
          const install = await fs.enumerateInstall(handle);
          this.dataReady(describe(install.files) + ' in the selected folder.');
          return;
        }
        if (!fs.hasOpfs()) throw Error('Browser storage is unavailable. Choose the folder at launch.');
        meta = await fs.ingestHandle(handle, progress);
      } else {
        if (this.direct) throw Error('Choose your folder when the game starts on this browser.');
        if (!fs.hasOpfs()) throw Error('Browser storage is unavailable. Choose the folder at launch.');
        const wanted = fs.folderFiles(selection.files);
        if (!wanted.length) {
          const folder = selection.files[0]?.webkitRelativePath?.split('/')[0] || 'That folder';
          this.set({status: this.state.ready, missing: {folder}});
          return;
        }
        meta = await fs.cacheFolderFiles(wanted, progress);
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
      } else if (/does not look like|No game archives|No nonempty/.test(error.message)) {
        this.set({status: this.state.ready || '', missing: {folder: handleName(error) || 'That folder'}});
      } else this.set({status: this.state.ready || '', problem: error.message});
    } finally {
      this.set({busy: false, view: 'data', progress: null});
    }
  }

  setKey(value: string) { this.set({key: value, keyProblem: ''}); }
  /* Continue on the CD key step: a typed key must pass the game's own checksum; it is then stored encrypted. */
  async saveKey() {
    const key = normalizeKey(this.state.key);
    if (!key) {
      if (this.state.keyStored && !this.state.replacing) return this.show(3);
      return this.set({keyProblem: 'Enter your key, or choose Skip for Now.'});
    }
    if (!validKey(key)) return this.set({keyProblem: 'That key doesn’t match its checksum. Check each character and try again.'});
    if (!this.keys) return this.set({keyProblem: 'This browser cannot store the key. Enter it in the game instead.'});
    this.set({busy: true});
    try {
      await this.keys.save(key);
      this.set({key: '', keyStored: key.slice(-4), replacing: false});
      this.show(3);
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
  resetYours() {
    this.set(this.savedYours());
  }
  saveYours() {
    const {name, changed, config, configName} = this.state;
    try {
      this.settings.save({...this.settings.preferences, name: name.trim()}, changed ? config : undefined,
        changed ? {...this.settings.page, configName: config ? configName : ''} : this.settings.page);
      this.set({changed: false, config: this.settings.pending()});
      this.summary();
    } catch (error) { this.set({problem: error instanceof Error ? error.message : String(error)}); }
  }
  async summary() {
    this.show(4);
    let kept: NonNullable<SetupState['summary']>['kept'] = 'unknown';
    try { kept = await this.env.navigator.storage.persisted() ? 'kept' : 'not-kept'; } catch { /* Not reported. */ }
    this.set({summary: {
      files: (this.state.ready || 'Choose a game folder when you launch.').replace(/\.$/, ''),
      filesDone: !!this.state.ready,
      key: !!this.state.keyStored,
      name: this.settings.preferences.name || 'Game profile',
      config: this.state.config ? 'Your name, with your own ' + (this.state.configName || 'config') : 'Your name, with the game’s defaults',
      kept,
    }});
  }
}

const describe = (files: FolderFiles['files']) => bytes(files.reduce((sum, file) => sum + file.size, 0));
const handleName = (error: Error) => 'folder' in error && typeof error.folder === 'string' && error.folder;

/* The name a config would give the player: its last seta name line, without colour codes counted. */
export function configuredName(text: string) {
  let found = '';
  for (const line of String(text).split(/[\r\n]+/)) {
    const match = /^\s*seta?\s+name\s+(?:"([^"]*)"|(\S+))\s*$/i.exec(line);
    if (match) found = (match[1] ?? match[2]).trim();
  }
  return /^[a-zA-Z0-9 ._()^|[\]{}!@#=-]{1,31}$/.test(found) ? found : '';
}
