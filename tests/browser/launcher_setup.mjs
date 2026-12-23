import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

// The launcher's setup steps, without a page: the controller the screens draw from (src/web/launcher/src/lib).
const root = new URL('../../src/web/', import.meta.url);
const load = name => readFileSync(new URL(name, root), 'utf8');
const {Setup, firstVisit, configuredName} = await import(new URL('launcher/src/lib/setup.ts', root));
const {browserCheck, measureRoom} = await import(new URL('launcher/src/lib/setup.ts', root));
const {LauncherSettings} = await import(new URL('launcher/src/lib/settings.ts', root));
const {keyChecksum, normalizeKey, validKey, maskKey} = await import(new URL('launcher/src/lib/key.ts', root));

function tabStorage() {
  const values = new Map();
  return {getItem: k => values.get(k) ?? null, setItem: (k, v) => values.set(k, String(v)), removeItem: k => values.delete(k)};
}

function page({paired = false, storage = 'cache', hash = '', old = {}, sessionStorage = tabStorage(), fs = {},
  manifest = async () => null, keys = null, persisted = true} = {}) {
  const state = new Map(Object.entries(old));
  const localStorage = {getItem: k => state.get(k) ?? null, setItem: (k, v) => state.set(k, String(v)),
    removeItem: k => state.delete(k)};
  const location = new URL('https://site.test/play/' + hash);
  const shared = runInNewContext(load('game_launch.js') + '\n' + load('game_config.js') + '\n;({GameLaunch,GameConfig})',
    {URL, URLSearchParams, location, sessionStorage, localStorage, crypto, history: {replaceState() {}}});
  const stored = {key: keys};
  const env = {
    ...shared, location, localStorage, sessionStorage,
    document: {body: {dataset: {storage}}, baseURI: 'https://site.test/play/'},
    navigator: {storage: {persisted: async () => persisted, estimate: async () => ({quota: 3e9, usage: 1e9})}},
    HostedAssets: {manifest},
    Cod2Fs: {hasFsAccess: () => false, hasOpfs: () => true, getCacheMeta: async () => null, ...fs},
    PlayerKeyStore: class {
      async load() { return stored.key; }
      async save(key) { stored.key = key; }
    },
  };
  const settings = new LauncherSettings(env);
  const setup = new Setup({paired, settings}, env);
  return {setup, settings, env, state, location, stored, key: shared.GameLaunch.scope + 'preferences',
    first: () => firstVisit(env), s: () => setup.state};
}

test('the CD key check is the game’s own: a CRC-16 of the first sixteen characters, as four hex digits', () => {
  const body = 'D4KT9MLE2XQP7HRW';
  const key = body + keyChecksum(body).toUpperCase();
  assert.equal(key, 'D4KT9MLE2XQP7HRW8B18');
  assert(validKey(key));
  assert(validKey(normalizeKey('d4kt-9mle 2xqp-7hrw 8b18')));
  assert(!validKey('D4KT9MLE2XQP7HRW8B19'));
  assert(!validKey('D4KT9MLE2XQP7HRW8B1'));
  assert(!validKey('D4KT9MLE2XQP7HR?8B18'));
  assert.equal(maskKey('8B18'), '•••• •••• •••• •••• 8B18');
});

test('first visit waits for Setup for every accepted ordering of a join link', () => {
  for (const hash of ['#join=127.0.0.1:28993&name=Scout', '#name=Scout&join=127.0.0.1:28993',
    '#name=Scout&%6Aoin=127.0.0.1:28993']) {
    const fresh = page({paired: true, hash});
    assert.equal(fresh.env.GameLaunch.invitation(hash)?.address, '127.0.0.1:28993');
    assert(fresh.first(), hash);
    fresh.setup.open();
    fresh.setup.cancel();
    assert(!page({paired: true, hash, old: Object.fromEntries(fresh.state)}).first());
  }
  assert(!page({paired: true, hash: '#name=Scout'}).first());
});

test('Open Game presents setup on #home, never after dismissing it or once a game started from this tab', () => {
  const fresh = page({paired: true, hash: '#home'});
  assert(fresh.first());
  fresh.setup.open();
  fresh.setup.cancel();
  assert(!fresh.s().open);
  const old = Object.fromEntries(fresh.state);
  assert(!page({paired: true, old}).first());
  assert(!page({paired: true, old, hash: '#home'}).first());
  // A join link opened before setup runs setup first; its last step offers to join (board WebSetupLink).
  assert(page({paired: true, hash: '#join=127.0.0.1:28993'}).first());
  assert(!page({paired: true, hash: '#servers'}).first());
  const launched = tabStorage();
  const tab = page({paired: true, sessionStorage: launched});
  launched.setItem(tab.env.GameLaunch.scope + 'launched', '1');
  assert(!tab.first());
  assert(page({paired: true}).first());
});

test('the files step checks both manifests only on request, and hosted files skip the folder', async () => {
  const paths = [];
  const {setup, s} = page({paired: true, manifest: async url => { paths.push(url.pathname); return {}; }});
  setup.open();
  assert.deepEqual(paths, []);
  await setup.next();
  assert.deepEqual(paths, ['/play/stock/game-data/', '/play/cod2x/game-data/']);
  assert.equal(s().step, 1);
  assert(s().hosted && s().ready);
  await setup.next();
  assert.equal(s().step, 2);
});

test('a typed key must pass the checksum, is stored by the key store, and is shown only by its last four', async () => {
  const {setup, s, stored} = page({fs: {getCacheMeta: async () => ({files: [{size: 999}]})}});
  setup.open();
  await setup.next();
  await setup.next();
  assert.equal(s().step, 2);
  await setup.next();
  assert.match(s().keyProblem, /Enter your key, or choose Skip for Now/);
  setup.setKey('D4KT 9MLE 2XQP 7HRW 8B19');
  await setup.next();
  assert.match(s().keyProblem, /checksum/);
  assert.equal(stored.key, null);
  setup.setKey('d4kt-9mle-2xqp-7hrw-8b18');
  await setup.next();
  assert.equal(stored.key, 'D4KT9MLE2XQP7HRW8B18');
  assert.equal(s().keyStored, '8B18');
  assert.equal(s().key, '');
  assert.equal(s().step, 3);
});

test('a stored key is kept on Continue, and Skip for Now leaves the key step alone', async () => {
  const {setup, s, stored} = page({keys: 'D4KT9MLE2XQP7HRW8B18', fs: {getCacheMeta: async () => ({files: [{size: 1}]})}});
  setup.open();
  await new Promise(done => setTimeout(done));
  assert.equal(s().keyStored, '8B18');
  setup.show(2);
  await setup.next();
  assert.equal(s().step, 3);
  assert.equal(stored.key, 'D4KT9MLE2XQP7HRW8B18');
  setup.show(2);
  setup.replaceKey();
  await setup.next();
  assert.match(s().keyProblem, /Enter your key/);
  setup.skip();
  assert.equal(s().step, 3);
});

test('make it yours: a config fills an empty name, a bad name is refused, and the saved choice reaches settings', async () => {
  const {setup, s, state, key, settings} = page();
  setup.open();
  setup.show(3);
  const file = (text, name = 'config_mp.cfg') => ({name, size: text.length, text: async () => text});
  await setup.readConfig(file('exec other.cfg'));
  assert.match(s().problem, /No supported/);
  await setup.readConfig(file('seta ui_joinGametype 1\nbind w "+forward"\nseta name "^3Sample"'));
  assert.equal(s().name, '^3Sample');
  assert(s().fromConfig && s().config.settings === 1 && s().config.bindings === 1);
  assert(!state.has(key));
  setup.setName('bad;name');
  setup.saveYours();
  assert.match(s().problem, /31 characters/);
  assert(!state.has(key));
  setup.setName('^2Pilot');
  setup.saveYours();
  const saved = JSON.parse(state.get(key));
  assert.equal(saved.name, '^2Pilot');
  assert.equal(saved.pending, 'seta ui_joinGametype "1"\nbind w "+forward"\n');
  assert.equal(saved.page.configName, 'config_mp.cfg');
  assert.equal(settings.page.configName, 'config_mp.cfg');
  await new Promise(done => setTimeout(done));
  assert.equal(s().step, 4);
  assert.equal(s().summary.config, 'Your name, with your own config_mp.cfg');
  assert.equal(s().summary.name, '^2Pilot');
  assert.equal(configuredName('seta name "a;b"'), '');
});

test('changing configs follows the imported name until the player types a name', async () => {
  const {setup, s} = page();
  setup.open();
  setup.show(3);
  const read = name => {
    const text = 'seta ui_joinGametype 1\n' + (name ? 'seta name "' + name + '"' : '');
    return setup.readConfig({name: 'config_mp.cfg', size: text.length, text: async () => text});
  };
  await read('Scout');
  await read('Medic');
  assert.equal(s().name, 'Medic');
  assert(s().fromConfig);
  await read('');
  assert.equal(s().name, '');
  assert(!s().fromConfig);
  await read('Scout');
  setup.useDefaults();
  assert.equal(s().name, '');
  assert(!s().fromConfig);
  setup.setName('Pilot');
  await read('Medic');
  assert.equal(s().name, 'Pilot');
  assert(!s().fromConfig);
  setup.useDefaults();
  assert.equal(s().name, 'Pilot');
});

test('skipping edits restores the saved config filename with its contents and player name', async () => {
  const {setup, s} = page();
  setup.open();
  setup.show(3);
  const text = 'seta ui_joinGametype 2';
  await setup.readConfig({name: 'Blue.cfg', size: text.length, text: async () => text});
  setup.setName('Pilot');
  await setup.next();
  await new Promise(done => setTimeout(done));
  setup.back();
  setup.useDefaults();
  setup.setName('');
  await setup.skip();
  assert.equal(s().summary.config, 'Your name, with your own Blue.cfg');
  assert.equal(s().summary.name, 'Pilot');
  setup.back();
  assert.equal(s().configName, 'Blue.cfg');
  assert.equal(s().config.script, 'seta ui_joinGametype "2"\n');
});

test('Find a Server on the last step closes setup on Servers; Skip for Now on the name step keeps the old name', async () => {
  const {setup, s, location, state} = page({old: {}});
  setup.open();
  setup.show(3);
  setup.setName('Discard');
  setup.skip();
  await new Promise(done => setTimeout(done));
  assert.equal(s().step, 4);
  assert.equal(s().summary.name, 'Game profile');
  assert.match(s().summary.files, /when you launch/);
  setup.skip();
  assert(!s().open);
  assert.equal(location.hash, '#servers');
  assert(Object.fromEntries(state)[setup.env.GameLaunch.scope + 'setup']);
});

test('picker cancellation, too little room, a folder that isn’t the game and a retry keep the right state', async () => {
  let picks = 0;
  const {setup, s} = page({fs: {
    hasFsAccess: () => true,
    async ingestHandle(handle, report) {
      report({phase: 'copy', bytesTotal: 3_700_000_000, bytesDone: 0, fileIndex: 1, fileCount: 16, fileName: 'main/iw_00.iwd'});
      assert.equal(s().view, 'copying');
      if (picks === 2) throw new DOMException('full', 'QuotaExceededError');
      if (picks === 3) throw Error('That folder does not look like a CoD2 install (no main/*.iwd found).');
      return {files: [{size: 1234567}]};
    },
  }});
  setup.open();
  await setup.next();
  const pick = () => setup.selectFolder(async () => {
    if (++picks === 1) throw new DOMException('cancelled', 'AbortError');
    return {handle: {kind: 'directory', name: 'cod2-backup'}};
  });
  await pick();
  assert(!s().ready && !s().problem && !s().short);
  await pick();
  assert.deepEqual(s().short, {need: 3_700_000_000, room: 2e9});
  assert.equal(s().view, 'data');
  await pick();
  assert.deepEqual(s().missing, {folder: 'cod2-backup', names: []});
  await pick();
  assert.match(s().ready, /in this browser’s storage/);
  assert(!s().missing && !s().short);
  await setup.next();
  assert.equal(s().step, 2);
  setup.back();
  assert(s().ready && s().step === 1);
});

test('folder preflight shows just the missing bytes and allows a retry', async () => {
  let attempts = 0;
  const {setup, s} = page({fs: {
    folderFiles: files => files,
    async cacheFolderFiles(files, report) {
      report({phase: 'scan'});
      if (++attempts === 1) throw Object.assign(Error('Not enough space'), {
        name: 'InstallSpaceError', need: 3_000_000, room: 1_000_000,
      });
      return {files};
    },
  }});
  setup.open();
  await setup.next();
  const pick = () => setup.selectFolder(async () => ({files: [{size: 3_000_000}, {size: 3_000_000}]}));
  await pick();
  assert.deepEqual(s().short, {need: 3_000_000, room: 1_000_000});
  assert(!s().problem && !s().ready && !s().busy);
  await pick();
  assert(s().ready && !s().short);
  await setup.next();
  assert.equal(s().step, 2);
});

test('folder errors stay on the file step and a rejected replacement keeps the current install', async () => {
  const {setup, s} = page({fs: {
    folderFiles: files => files,
    async cacheFolderFiles(files) {
      if (files[0].size > 100) throw new DOMException('full', 'QuotaExceededError');
      return {files};
    },
  }});
  setup.open();
  await setup.next();
  const pick = files => setup.selectFolder(async () => ({files}));
  await pick([]);
  assert(s().missing && !s().ready);
  setup.back();
  assert.equal(s().view, 'welcome');
  assert(!s().missing);
  await setup.next();
  await pick([{size: 50}]);
  const ready = s().ready;
  assert(ready);
  for (const files of [[], [{size: 200}]]) {
    await pick(files);
    assert(files.length ? s().short : s().missing);
    await setup.next();
    assert.equal(s().view, 'key');
    assert(!s().short && !s().missing);
    setup.back();
    assert.equal(s().view, 'data');
    assert.equal(s().ready, ready);
  }
});

test('an empty drop is rejected before import and a partial space estimate stays usable', async () => {
  let imports = 0;
  const {setup, env, s} = page({fs: {
    async ingestHandle() {
      imports++;
      throw new DOMException('full', 'QuotaExceededError');
    },
  }});
  setup.open();
  await setup.next();
  for (const handle of [null, {kind: 'file'}]) {
    await setup.selectFolder(async () => ({handle}));
    assert.equal(s().problem, 'Choose a folder containing the game.');
    assert(!s().busy && !s().ready);
  }
  assert.equal(imports, 0);
  for (const estimate of [{quota: 100}, {usage: 10}, {}]) {
    env.navigator.storage.estimate = async () => estimate;
    await setup.selectFolder(async () => ({handle: {kind: 'directory'}}));
    assert.deepEqual(s().short, {need: 0, room: 0});
    assert(!s().problem && !s().busy);
  }
});

test('direct access, a folder input and an existing cache follow their own paths', async () => {
  const direct = page({storage: 'direct', fs: {
    getSavedHandle: async () => null, enumerateInstall: async () => ({files: [{size: 100}]}),
  }});
  direct.setup.open();
  await direct.setup.next();
  await direct.setup.selectFolder(async () => ({handle: {kind: 'directory'}}));
  assert.match(direct.s().ready, /selected folder/);
  const fallback = page({fs: {folderFiles: files => files, cacheFolderFiles: async files => ({files})}});
  fallback.setup.open();
  await fallback.setup.next();
  await fallback.setup.selectFolder(async () => ({files: [{size: 9000}]}));
  assert.match(fallback.s().ready, /browser’s storage/);
  const none = page({fs: {folderFiles: () => []}});
  none.setup.open();
  await none.setup.next();
  await none.setup.selectFolder(async () => ({files: [{size: 1, webkitRelativePath: 'Downloads/readme.txt'}]}));
  assert.deepEqual(none.s().missing, {folder: 'Downloads', names: []});
  const cached = page({fs: {getCacheMeta: async () => ({files: [{size: 999}]})}});
  cached.setup.open();
  await cached.setup.next();
  assert(cached.s().ready);
});

test('a late manifest response cannot change a newly reopened setup', async () => {
  let resolve;
  const {setup, s} = page({manifest: () => new Promise(done => { resolve = done; })});
  setup.open();
  const waiting = setup.next();
  setup.cancel();
  setup.open();
  resolve({});
  await waiting;
  assert.equal(s().step, 0);
  assert(!s().ready && !s().busy);
});

test('launcher reuses cached files while a direct visit still checks the installation', async () => {
  const shell = load('shell.html');
  const block = shell.slice(shell.indexOf('async function afterRuntime()'), shell.indexOf('function frameMeter()'));
  const meta = {files: [{path: 'main/iw_00.iwd'}]};
  for (const [launch, direct, expected] of [[true, false, 'cache'], [false, false, 'handle'], [true, true, 'handle']]) {
    const calls = [];
    const start = runInNewContext(block + '\nafterRuntime', {
      transport: {configureRuntime() {}}, Module: {}, configureFsBackend() {},
      HostedAssets: {manifest: async () => null}, GameLaunch: {siteRelay: async () => null}, gameRelay: null, gameLaunch: launch,
      setup: {}, pickBtn: {}, changeBtn: {style: {}}, clearBtn: {style: {}}, setBusy() {},
      Cod2Fs: {hasFsAccess: () => true, hasOpfs: () => true,
        getCacheMeta: async () => { assert(!direct); return meta; },
        getSavedHandle: async () => { calls.push('handle'); return {}; }, queryHandlePermission: async () => 'granted'},
      isWorkerfsBuild: () => direct, ingestAndBoot: async () => {},
      bootFromCache: async data => { assert.equal(data, meta); calls.push('cache'); },
    });
    await start();
    assert.deepEqual(calls, [expected]);
  }
});

test('the game page shows the starting card only for a launcher start, and fails on it in plain words', () => {
  const shell = load('shell.html');
  assert.match(shell, /cod2StartCard\?\.open\(GameLaunch\.prepare\(\)\?\.home\)/);
  assert.match(shell, /this\.send\(\{failed: String\(message\), offerSetup\}\)/);
  assert.match(shell, /cod2StartCard\?\.fail\('Your game files aren’t in this browser\. Set up again to add them\.', true\)/);
  assert.match(shell, /overlay\.style\.display = 'none';\n\s*globalThis\.cod2StartCard\?\.close\(\);/);
});

test('Home and the starting card retry each failed script once without restarting the page', () => {
  const script = load('launcher/index.html').match(/<script>([\s\S]*?)<\/script>/)[1];
  const attempts = [];
  const head = {};
  class Script {
    parentNode = head;
    attributes = new Set();
    hasAttribute(name) { return this.attributes.has(name); }
    setAttribute(name) { this.attributes.add(name); }
    removeAttribute(name) { this.attributes.delete(name); }
    after(retry) { attempts.push(retry); }
  }
  const events = {};
  const launcher = {};
  runInNewContext(script, {
    URL, HTMLScriptElement:Script,
    addEventListener(type, cb) { events[type] = cb; },
    removeEventListener(type, cb) { if (events[type] === cb) delete events[type]; },
    document:{
      head, createElement(tag) { assert.equal(tag, 'script'); return new Script(); },
      querySelector() { return attempts.find(entry => entry.hasAttribute('data-launcher-retry')); },
      getElementById(id) { assert.equal(id, 'launcher'); return launcher; }
    }
  });
  events.error({target:{src:'mark.svg'}});
  for (const [file, type] of [['launcher_servers.js', ''], ['home.js', 'module']]) {
    const src = 'https://test.invalid/play/' + file;
    events.error({target:Object.assign(new Script(), {src, type})});
    const retry = attempts.at(-1);
    assert.equal(retry.type, type);
    assert.equal(retry.src, src + '?retry=1');
    events.error({target:retry});
  }
  assert.equal(attempts.length, 2);
  attempts[0].onload();
  assert.equal(attempts[0].hasAttribute('data-launcher-retry'), false);
  events.load();
  assert.equal(events.error, undefined);
  assert.match(launcher.textContent, /reload/);
});

test('the room for the game is called enough only after it was measured', async () => {
  const page = (storage) => ({
    document: {createElement: () => ({getContext: () => null}), body: {dataset: {}, requestPointerLock() {}}},
    navigator: {storage},
  });
  const measured = async estimate => {
    const env = page({getDirectory() {}, estimate});
    const rows = browserCheck(env);
    assert.equal(rows.at(-1).state, 'Not measured');
    const after = await measureRoom(rows, env);
    assert.deepEqual(after.slice(0, -1), rows.slice(0, -1));
    return after.at(-1);
  };
  const large = await measured(async () => ({quota: 42.5e9, usage: 1e9}));
  assert.deepEqual([large.ok, large.state], [true, 'Enough']);
  assert.match(large.d, /this site about 41 GB\.$/);
  const small = await measured(async () => ({quota: 5e9, usage: 3e9}));
  assert.deepEqual([small.ok, small.state], [false, 'Too little']);
  assert.match(small.d, /this site about 2\.00 GB\.$/);
  assert.equal((await measured(async () => ({}))).state, 'Not measured');
  assert.equal((await measured(async () => { throw Error('private'); })).state, 'Not measured');
  const none = page({});
  const rows = browserCheck(none);
  assert.equal(rows.at(-1).state, 'Missing');
  assert.equal(await measureRoom(rows, none), rows);
});
