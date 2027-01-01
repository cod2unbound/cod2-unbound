import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {dirname, join} from 'node:path';
import {beforeEach, test} from 'node:test';
import {PrivateFolder} from './configs_files.mjs';

// The log of the last game: what the game page writes while the game runs, and what the launcher reads afterwards.
const source = new URL('../../src/web/launcher/src/', import.meta.url);
const {SessionLog, logLimit} = await import(new URL('lib/session-log.ts', source));
const {lastLog, crashReports, lastMinutes, logEnd} = await import(new URL('lib/game-logs.ts', source));
const acknowledgements = readFileSync(new URL('lib/acknowledgements.ts', source), 'utf8');
const read = bytes => new TextDecoder().decode(bytes);

let storage, workers, posted;
const values = new Map();
class Access {
  constructor(file) { this.file = file; }
  truncate(size) { this.file.data = this.file.data.slice(0, size); }
  write(bytes) { this.file.data = Uint8Array.of(...this.file.data, ...bytes); return bytes.length; }
  flush() {}
  close() { this.file.closed = true; }
}
const memory = map => ({getItem: key => map.get(key) ?? null, setItem: (key, value) => map.set(key, value), removeItem: key => map.delete(key)});
/** The worker's own script, run beside the test with the storage of one browser. */
function startWorker(own) {
  const listeners = [];
  globalThis.postMessage = data => own.listeners.message?.({data});
  globalThis.addEventListener = (kind, listener) => kind === 'message' && listeners.push(listener);
  return import(new URL(`worker/game-record-worker.ts?${workers++}`, source)).then(() => data => listeners.forEach(listener => listener({data})));
}
class TestWorker {
  listeners = {};
  constructor() { this.ready = startWorker(this); }
  addEventListener(kind, listener) { this.listeners[kind] = listener; }
  postMessage(data) { posted.push(data); this.ready.then(send => send(data)); }
}
Object.defineProperty(globalThis, 'navigator', {value: {storage: {getDirectory: async () => storage}}, configurable: true});
Object.assign(globalThis, {Worker: TestWorker, window: globalThis, sessionStorage: memory(values), localStorage: memory(values)});
const {GameRecord} = await import(new URL('game-record.ts', source));

workers = 0;
beforeEach(() => {
  values.clear();
  posted = [];
  storage = new PrivateFolder('');
  const open = PrivateFolder.prototype.getFileHandle;
  storage.getDirectoryHandle = async function folder(name, options) {
    const found = await PrivateFolder.prototype.getDirectoryHandle.call(this, name, options);
    found.getDirectoryHandle = folder;
    found.keys = async function* () { yield* this.children.keys(); };
    found.getFileHandle = async (file, how) => {
      const handle = await open.call(found, file, how);
      handle.createSyncAccessHandle = async () => new Access(handle);
      return handle;
    };
    return found;
  };
});
const env = {Cod2Fs: {opfsHomeDir: async () => storage.getDirectoryHandle('home')}};
const until = async ready => { for (let tries = 0; tries < 200; tries++) { if (await ready()) return; await new Promise(done => setTimeout(done, 5)); } assert.fail('it never came'); };

test('a refused truncate releases the writer, even before the first log message', async t => {
  const close = t.mock.method(Access.prototype, 'close');
  t.mock.method(Access.prototype, 'truncate', () => { throw new DOMException('full', 'QuotaExceededError'); });
  const replies = [];
  const send = await startWorker({listeners: {message: ({data}) => replies.push(data)}});
  send({close: true});
  await until(() => replies.length === 1);
  assert.deepEqual(replies, [false]);
  assert.equal(close.mock.callCount(), 1);
});

test('a partial report write fails and leaves the log free to close', async t => {
  const close = t.mock.method(Access.prototype, 'close');
  t.mock.method(Access.prototype, 'write', () => 1);
  const replies = [];
  const send = await startWorker({listeners: {message: ({data}) => replies.push(data)}});
  send({crash: {name: 'test.txt', text: 'not complete'}});
  send({close: true});
  await until(() => replies.length === 2);
  assert.deepEqual(replies, [false, true]);
  assert.equal(close.mock.callCount(), 2);
});

test('a session log refused before the first line still answers each request', async () => {
  storage.getDirectoryHandle = async () => { throw new DOMException('refused', 'NotAllowedError'); };
  const replies = [];
  const send = await startWorker({listeners: {message: ({data}) => replies.push(data)}});
  await new Promise(done => setImmediate(done));
  send({lines: ['one']});
  send({close: true});
  await until(() => replies.length === 2);
  assert.deepEqual(replies, [false, false]);
});

test('the log blanks keys and passwords, a password typed earlier too, and leaves long lines out', () => {
  const lines = [];
  const log = new SessionLog(bytes => lines.push(read(bytes)));
  log.add('cdkey is D4KT-9MLE-2XQP-7HRW-8B18\n]/password hunter22\nVargr: my password is hunter22');
  log.add('x'.repeat(20_000));
  log.add('last');
  const all = lines.join('');
  assert.doesNotMatch(all, /D4KT|7HRW|hunter22/);
  assert.match(all, /\[Long output line omitted\]\nlast\n$/);
});

test('the log ends at its limit and says so once', () => {
  let written = 0, end = '';
  const log = new SessionLog(bytes => { written += bytes.length; end = read(bytes); });
  const line = 'a line of the game '.repeat(400);
  for (let count = 0; count < 1000; count++) log.add(line);
  assert(written <= logLimit);
  assert.match(end, /^\[Session log reached its 4 MiB limit/);
});

test('a game that was quit leaves its log and how it ended; the next one begins anew', async () => {
  const first = new GameRecord('cod2:/:');
  first.line('before the files were there');
  first.open();
  first.line('running');
  await first.closed();
  assert.equal(await (await lastLog(env)).text(), 'before the files were there\nrunning\n');
  assert.equal(JSON.parse(values.get('cod2:/:ended')).how, 'closed normally');
  assert(!values.has('cod2:/:crash'));
  const second = new GameRecord('cod2:/:');
  second.open();
  second.line('again');
  await second.closed();
  second.line('too late');
  assert.equal(await (await lastLog(env)).text(), 'again\n');
  assert.deepEqual(await crashReports(env), []);
});

test('a crash leaves a report, five at most, and a note to send it only after a yes', async () => {
  for (let count = 0; count < 7; count++) {
    if (count === 6) values.set('cod2:/:preferences', JSON.stringify({page: {crashReports: 'yes'}}));
    const record = new GameRecord('cod2:/:');
    record.open();
    record.stopped(new Error(count === 6 ? 'memory access out of bounds' : 'the password hunter22 was wrong'), true);
    record.stopped(new Error('again'), true);
    await until(() => posted.at(-1).close);
    await until(async () => (await crashReports(env)).length === Math.min(count + 1, 5));
    assert.equal(JSON.parse(values.get('cod2:/:ended')).how, 'crashed');
    assert.equal(values.has('cod2:/:crash'), count === 6);
  }
  const [newest, ...older] = await crashReports(env);
  await until(async () => (await crashReports(env)).length === 5);
  assert.equal(older.length, 4);
  assert.equal(JSON.parse(values.get('cod2:/:crash')).name, newest.name);
  assert.match(await newest.text(), /^Reason: memory access out of bounds/);
  for (const report of older) assert.doesNotMatch(await report.text(), /hunter22/);
});

test('the last minute is kept at an error and after a crash, five at most, and is no crash report', async () => {
  values.set('cod2:/:preferences', JSON.stringify({page: {crashReports: 'yes'}}));
  const record = new GameRecord('cod2:/:');
  record.open();
  record.minute('');
  for (let count = 0; count < 6; count++) { record.minute(`error ${count}\n`); await new Promise(done => setTimeout(done, 5)); }
  record.stopped(new Error('unreachable'), true, 'the end\ncrash\n');
  record.minute('too late');
  await until(() => posted.at(-1).close);
  await until(async () => (await crashReports(env)).length === 1);
  const kept = await Promise.all((await lastMinutes(env)).map(file => file.text()));
  assert.deepEqual(kept, ['the end\ncrash\n', 'error 5\n', 'error 4\n', 'error 3\n', 'error 2\n']);
  assert.doesNotMatch(await (await crashReports(env))[0].text(), /the end/);
  assert.doesNotMatch([...values.values()].join(), /the end|error 5/);
});

test('a browser without a log answers null, and a long log is shown from a whole line on', async () => {
  assert.equal(await lastLog({Cod2Fs: {opfsHomeDir: async () => { throw new DOMException('missing', 'NotFoundError'); }}}), null);
  assert.equal(await lastLog(env), null);
  const lines = Array.from({length: 40_000}, (_, line) => `line ${line} of the log`);
  const end = await logEnd(new Blob([lines.join('\n')]));
  assert(end.length <= 256 * 1024 && end.endsWith('line 39999 of the log'));
  assert.match(end, /^line \d+ of the log\n/);
  assert.equal(await logEnd(new Blob(['short'])), 'short');
});

test('every licence that the list names is a file, and the built page carries the texts', () => {
  const files = [...acknowledgements.matchAll(/from "([^"]+)\?raw"/g)].map(([, file]) => file);
  assert(files.length >= 15);
  const built = readFileSync(new URL('../dist/home-acknowledgements.js', source), 'utf8');
  for (const words of ['Permission is hereby granted, free of charge', 'Base UI', 'SDL', 'Speex', 'minimp3', 'lucide', 'SIL OPEN FONT LICENSE'])
    assert(built.toLowerCase().includes(words.toLowerCase()), words);
});

test('a problem report holds the logs, configs and hosted servers of this browser, without names and passwords', async () => {
  const {reportInput} = await import(new URL('lib/report-files.ts', source));
  const {problemReport} = await import(new URL('core/problem-report.ts', source));
  const home = await storage.getDirectoryHandle('home', {create: true});
  const put = async (path, text) => {
    const parts = path.split('/');
    let folder = home;
    for (const part of parts.slice(0, -1)) folder = await folder.getDirectoryHandle(part, {create: true});
    (await folder.getFileHandle(parts.at(-1), {create: true})).data = new TextEncoder().encode(text);
  };
  await put('main/players/active.txt', 'Main');
  await put('main/players/Main/config_mp.cfg', 'seta name "Vargr"\nseta sensitivity "2"\n');
  await put('logs/game.log', 'Morrow joined\nVargr2 joined\nplain line\n');
  await put('logs/last-minute-2026-12-23T18-30-40.250Z.log', 'state active\nVargr2 adminword\n');
  await put('logs/crash-2026-12-23T18-30-40.250Z.txt', 'Reason: unreachable\n');
  const values = new Map([['cod2:/:hosting', JSON.stringify([{id: 'a1', name: 'Sunday Rifles', slots: 12}])]]);
  const settings = {
    page: {appearance: 'dark', crashReports: 'no', configName: 'old.cfg'},
    preferences: {name: '^3Morrow', extraOptions: 'com_maxfps 125\nname = Vargr2', renderer: 'dx9', display: 'window', preferExtended: true, matchSummaries: true},
  };
  const input = await reportInput({
    facts: {version: '0.6.0', editions: ['CoD2x 1.4.6.8'], browser: 'Chrome 156', system: 'macOS', graphics: 'Direct3D 9', window: '1440 × 900', display: '2880 × 1800'},
    graphics: 'a card', settings, keyStored: true,
  }, {
    GameLaunch: {scope: 'cod2:/:'}, localStorage: memory(values), navigator: {storage: {}}, document: {baseURI: 'https://site.test/', body: {dataset: {storage: 'cache'}}},
    HostedAssets: {manifest: async () => null}, HostedPasswords: class { async load() { return {join: 'let me in', admin: 'adminword'}; } },
    Cod2Fs: {
      opfsHomeDir: async () => home, hasOpfs: () => true, getCacheMeta: async () => ({files: [{path: 'main/iw_00.iwd'}]}), readCached: async () => new Blob(['12345']),
      cod2xFiles: {read: async () => new Blob(['menus'])}, hosted: {log: async () => 'said adminword aloud\nserver line\n'},
    },
  });
  assert.deepEqual(input.archives.slice(0, 2), [{name: 'main/iw_00.iwd', bytes: 5}, {name: 'main/iw_01.iwd', bytes: null}]);
  assert.equal(input.archives.length, 16);
  const {data} = await problemReport(input);
  const file = join(mkdtempSync(join(tmpdir(), 'cod2-report-')), 'report.zip');
  writeFileSync(file, data);
  try {
    const all = execFileSync('unzip', ['-p', file]).toString();
    assert.match(all, /plain line/);
    assert.match(all, /server line/);
    assert.match(all, /state active/);
    assert.match(all, /sensitivity "2"/);
    assert.match(all, /Reason: unreachable/);
    assert.match(all, /com_maxfps 125/);
    assert.match(all, /CD key stored: yes/);
    assert.match(all, /CoD2x menus and icons installed: yes/);
    assert.doesNotMatch(all, /Vargr|Morrow|adminword|let me in|old\.cfg/);
  } finally { rmSync(dirname(file), {recursive: true}); }
});
