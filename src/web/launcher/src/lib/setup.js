/* First visit and Settings › Game Data › Set Up Again: welcome, game files, CD key, name and config, ready.
 * The file checks and copying are moved from the hand-written setup.js with their rules unchanged; the key step
 * stores the key with the game page's own encrypted key store (player_key.js). The engine loads only on Launch. */
import {pageEnv} from './env.js';
import {bytes} from './game-data.ts';
import {normalizeKey, validKey} from './key.js';

export const steps = ['welcome', 'data', 'key', 'yours', 'ready'];
export const stepNames = ['Welcome', 'Game files', 'CD key', 'Make it yours', 'Ready'];

/* Whether the first visit opens setup: on the plain address, #home or a join link (the link then waits for setup and
 * its last step offers to join), never once dismissed, never after a game was started from this tab. */
export function firstVisit(env = pageEnv) {
  const hash = env.location.hash;
  let first = !hash || hash === '#home' || hash.startsWith('#join=');
  try {
    first = first && !env.localStorage.getItem(env.GameLaunch.scope + 'setup') &&
      !env.localStorage.getItem(env.GameLaunch.scope + 'preferences');
  } catch { /* Allow setup even without persistent storage. */ }
  try { first = first && !env.sessionStorage.getItem(env.GameLaunch.scope + 'launched'); }
  catch { /* Tab storage can also be unavailable. */ }
  return first;
}

/* What the game needs from a browser. Returns the rows of "This browser can't run the game", or null when it can. */
export function browserCheck(env = pageEnv) {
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
    {t: 'Room for the game', d: 'About 3.7 GB of this browser’s storage on this computer.',
      ok: storage, state: storage ? 'Enough' : 'Missing'},
  ];
}

/* A phone or tablet: touch only, no fine pointer and no hover. */
export function phone(env = pageEnv) {
  const query = q => env.matchMedia?.(q).matches;
  return !!query('(pointer: coarse)') && !query('(any-pointer: fine)') && !query('(hover: hover)');
}

export class Setup {
  /**
   * @param {object} options
   * @param {boolean} options.paired Both editions on one site.
   * @param {import('./settings.ts').LauncherSettings} options.settings
   */
  constructor({paired, settings}, env = pageEnv) {
    this.env = env;
    this.paired = paired;
    this.settings = settings;
    this.direct = env.document.body.dataset.storage === 'direct';
    this.listeners = new Set();
    this.check = null;
    this.keys = env.PlayerKeyStore ? new env.PlayerKeyStore() : null;
    this.state = this.initial();
  }
  initial() {
    return {
      open: false, step: 0, busy: false, view: 'welcome', ready: '', hosted: false, inspected: false,
      problem: '', status: '', progress: null, missing: null, short: null,
      key: '', keyStored: '', keyProblem: '', replacing: false,
      config: null, configName: '', changed: false, name: '', fromConfig: false,
      summary: null, result: '',
    };
  }
  subscribe(listener) {
    this.listeners.add(listener);
    return () => this.listeners.delete(listener);
  }
  set(patch) {
    this.state = {...this.state, ...patch};
    for (const listener of this.listeners) listener();
  }

  open() {
    const s = this.initial();
    s.open = true;
    s.name = this.settings.preferences.name;
    try {
      const pending = this.settings.pending();
      s.config = pending;
      s.configName = pending ? this.settings.page.configName || 'config_mp.cfg' : '';
    } catch { s.changed = true; }
    this.state = s;
    this.set({});
    this.loadKey();
  }
  async loadKey() {
    if (!this.keys) return;
    try {
      const saved = await this.keys.load();
      if (saved && validKey(saved)) this.set({keyStored: saved.slice(-4)});
    } catch { /* A missing or unreadable key leaves the field empty. */ }
  }
  show(step) {
    this.set({step, view: steps[step], problem: '', keyProblem: ''});
  }

  rememberDismissal() {
    try { this.env.localStorage.setItem(this.env.GameLaunch.scope + 'setup', '1'); }
    catch { /* Continue without a saved preference. */ }
  }
  /* Close setup. `servers` goes to the Servers page (Find a Server on the last step). */
  finish(result = 'finish', servers = false) {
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

  dataReady(message, hosted = false) {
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

  progress(info) {
    if (info.phase === 'scan') this.set({status: 'Checking the selected folder…'});
    if (!info.bytesTotal) return;
    this.set({view: 'copying', progress: {done: info.bytesDone, total: info.bytesTotal, file: info.fileName || '',
      index: info.fileIndex, count: info.fileCount}});
  }

  /* Add your game files: a folder picked with the File System Access API, from a folder input, or dropped. */
  async selectFolder(getSelection) {
    const env = this.env;
    if (this.state.busy || this.state.step !== 1 || this.state.hosted) return;
    this.set({busy: true, problem: '', missing: null, short: null});
    try {
      const {handle, files} = await getSelection();
      if (handle && handle.kind !== 'directory') throw Error('Choose a folder containing the game.');
      if (this.direct) {
        if (!handle) throw Error('Choose your folder when the game starts on this browser.');
        const install = await env.Cod2Fs.enumerateInstall(handle);
        this.dataReady(describe(install.files) + ' in the selected folder.');
      } else {
        if (!env.Cod2Fs.hasOpfs()) throw Error('Browser storage is unavailable. Choose the folder at launch.');
        let meta;
        if (handle) meta = await env.Cod2Fs.ingestHandle(handle, info => this.progress(info));
        else {
          const wanted = env.Cod2Fs.folderFiles(files);
          if (!wanted.length) throw Object.assign(Error('No game archives found. Choose the folder containing main.'),
            {notGame: (files[0]?.webkitRelativePath || '').split('/')[0]});
          meta = await env.Cod2Fs.cacheFolderFiles(wanted, info => this.progress(info));
        }
        this.dataReady(describe(meta.files) + ' in this browser’s storage.');
      }
    } catch (error) {
      if (error.name === 'AbortError') this.set({status: this.state.ready || ''});
      else if (error.name === 'QuotaExceededError') {
        let estimate = null;
        try { estimate = await env.navigator.storage.estimate(); } catch { /* Shown without numbers. */ }
        this.set({status: this.state.ready || '', short: {need: this.state.progress?.total || 0,
          room: estimate ? Math.max(0, estimate.quota - estimate.usage) : 0}});
      } else if (error.notGame !== undefined || /does not look like|No game archives|No nonempty/.test(error.message)) {
        this.set({status: this.state.ready || '', missing: {folder: error.notGame || handleName(error) || 'That folder'}});
      } else this.set({status: this.state.ready || '', problem: error.message});
    } finally {
      this.set({busy: false, view: 'data', progress: null});
    }
  }

  setKey(value) { this.set({key: value, keyProblem: ''}); }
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
    this.set({config: null, configName: '', changed: true, problem: '', fromConfig: false});
  }
  async readConfig(file) {
    if (!file || this.state.busy) return;
    this.set({busy: true});
    try {
      const config = await this.env.GameConfig.read(file);
      const name = configuredName(await file.text());
      const patch = {config, configName: file.name, changed: true, problem: ''};
      if (name && !this.state.name) Object.assign(patch, {name, fromConfig: true});
      this.set(patch);
    } catch (error) { this.set({problem: error.message}); }
    finally { this.set({busy: false}); }
  }
  setName(name) { this.set({name, fromConfig: false}); }
  resetYours() {
    let config = null;
    try { config = this.settings.pending(); } catch { /* Choose again. */ }
    this.set({changed: false, name: this.settings.preferences.name, config, fromConfig: false});
  }
  saveYours() {
    const {name, changed, config, configName} = this.state;
    try {
      this.settings.save({...this.settings.preferences, name: name.trim()}, changed ? config : undefined,
        changed ? {...this.settings.page, configName: config ? configName : ''} : this.settings.page);
      this.set({changed: false, config: this.settings.pending()});
      this.summary();
    } catch (error) { this.set({problem: error.message}); }
  }
  async summary() {
    this.show(4);
    let kept = 'unknown';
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

const describe = files => bytes(files.reduce((sum, file) => sum + file.size, 0));
const handleName = error => error.folder;

/* The name a config would give the player: its last seta name line, without colour codes counted. */
export function configuredName(text) {
  let found = '';
  for (const line of String(text).split(/[\r\n]+/)) {
    const match = /^\s*seta?\s+name\s+(?:"([^"]*)"|(\S+))\s*$/i.exec(line);
    if (match) found = (match[1] ?? match[2]).trim();
  }
  return /^[a-zA-Z0-9 ._()^|[\]{}!@#=-]{1,31}$/.test(found) ? found : '';
}
