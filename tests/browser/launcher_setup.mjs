import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';
import {ConfigsMemory, PrivateFolder} from './configs_files.mjs';
import {core, resource, text as bytesOf} from './core_cases.mjs';

// The launcher's setup steps, without a page: the controller the screens draw from (src/web/launcher/src/lib).
const root = new URL('../../src/web/', import.meta.url);
const load = name => readFileSync(new URL(name, root), 'utf8');
const {Setup, firstVisit, configuredName} = await import(new URL('launcher/src/lib/setup.ts', root));
const {browserCheck, measureRoom, roomNeeded} = await import(new URL('launcher/src/lib/setup.ts', root));
const {filesStage, readyWords} = await import(new URL('launcher/src/lib/setup-files.ts', root));
const {canDropFolder, droppedFolder} = await import(new URL('launcher/src/lib/dropped-folder.ts', root));
const {SetupImport} = await import(new URL('launcher/src/lib/setup-import.ts', root));
const {FolderFaultsError, refusedRow, refusedTitle, requireArchives} = await import(new URL('launcher/src/lib/game-archives.ts', root));
const {zipFile} = await core('zip');
const {Configs} = await import(new URL('launcher/src/lib/configs.ts', root));
const catalog = new (await core('config-catalog')).ConfigCatalog(resource('ConfigCatalog'));
const {LauncherSettings} = await import(new URL('launcher/src/lib/settings.ts', root));
const {keyChecksum, normalizeKey, validKey, maskKey} = await import(new URL('launcher/src/lib/key.ts', root));

function tabStorage() {
  const values = new Map();
  return {getItem: k => values.get(k) ?? null, setItem: (k, v) => values.set(k, String(v)), removeItem: k => values.delete(k)};
}

function page({paired = false, storage = 'cache', hash = '', old = {}, sessionStorage = tabStorage(), fs = {},
  manifest = async () => null, keys = null, persisted = true, asked = [], answers = () => true} = {}) {
  const state = new Map(Object.entries(old));
  const localStorage = {getItem: k => state.get(k) ?? null, setItem: (k, v) => state.set(k, String(v)),
    removeItem: k => state.delete(k)};
  const location = new URL('https://site.test/play/' + hash);
  const shared = runInNewContext(load('game_launch.js') + '\n' + load('game_config.js') + '\n;({GameLaunch,GameConfig})',
    {URL, URLSearchParams, Error, location, sessionStorage, localStorage, crypto, history: {replaceState() {}}});
  const stored = {key: keys};
  const env = {
    ...shared, location, localStorage, sessionStorage,
    document: {body: {dataset: {storage}}, baseURI: 'https://site.test/play/'},
    navigator: {storage: {persisted: async () => persisted, estimate: async () => ({quota: 3e9, usage: 1e9})}},
    HostedAssets: {manifest},
    Cod2Fs: {hasFsAccess: () => false, hasOpfs: () => true, getCacheMeta: async () => null, readCached: async file => ({size: file.size}),
      refusedStorage: error => error.name === 'NotAllowedError', tryStorage: async () => 'fine', ...fs},
    PlayerKeyStore: class {
      async load() { return stored.key; }
      async save(key) { stored.key = key; }
    },
  };
  const settings = new LauncherSettings(env);
  const files = new ConfigsMemory();
  const given = [];
  const setup = new Setup({paired, settings, configs: async () => new SetupImport(new Configs(files, 'cod2x'), catalog, true), questions: {
    asked: () => asked, answer: (question, yes) => { given.push([question, yes]); return answers(question, yes); },
  }}, env);
  return {setup, files, given, settings, env, state, location, stored, key: shared.GameLaunch.scope + 'preferences',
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

test('beside a CD key stands what was checked of it, never that it is verified', () => {
  const places = ['setup.tsx', 'key-sheet.tsx', 'player-card.tsx', 'settings-privacy.tsx'].map(name => load('launcher/src/components/' + name));
  for (const source of places) {
    assert.doesNotMatch(source, /verified/i);
    assert.match(source, /keyLooksRight|<KeyLooksRight/);
  }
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

const configFile = (text, name = 'config_mp.cfg') => new File([text], name);
const loadouts = files => [...files.entries.keys()].filter(path => /^main\/players\/[^/]+\/config_mp\.cfg$/.test(path));
const wordsOf = (files, path) => new TextDecoder('windows-1252').decode(files.entries.get(path));
const later = () => new Promise(done => setTimeout(done));

test('make it yours: a config fills an empty name, and becomes the loadout Main in use only when setup ends', async () => {
  const {setup, s, files, state, key} = page();
  setup.open();
  setup.show(3);
  await setup.readConfig(configFile('// only a remark', 'notes.cfg'));
  assert.equal(s().own.phase, 'failed');
  assert.match(s().own.problem, /notes\.cfg has no settings or key bindings|no config commands/i);
  await setup.readConfig(configFile('seta sensitivity "1.4"\nbind w "+forward"\nseta rcon_password "secret"\nseta name "^3Sample"\n'));
  assert.equal(s().name, '^3Sample');
  assert(setup.nameFromConfig);
  assert.deepEqual([s().own.phase, s().own.source, s().own.into, s().own.settings, s().own.binds], ['ready', 'config_mp.cfg', 'Main', 1, 1]);
  assert.equal(s().own.left, 2, 'the name and the password');
  setup.setName('bad;name');
  await setup.saveYours();
  assert.match(s().problem, /31 characters/);
  assert(!state.has(key));
  setup.setName('^2Pilot');
  setup.setDisplay('window');
  await setup.next();
  await later();
  const saved = JSON.parse(state.get(key));
  assert.equal(saved.name, '^2Pilot');
  assert.equal(saved.display, 'window');
  assert.equal(s().view, 'ready');
  assert.equal(s().summary.config, 'Your name, with your own config_mp.cfg');
  assert.equal(s().summary.name, '^2Pilot');
  assert.deepEqual(loadouts(files), [], 'nothing is written before the end');
  await setup.next();
  assert(!s().open && s().result === 'finish');
  assert.deepEqual(loadouts(files), ['main/players/Main/config_mp.cfg']);
  assert.equal(wordsOf(files, 'main/players/active.txt').trim(), 'Main');
  const written = wordsOf(files, 'main/players/Main/config_mp.cfg');
  assert.match(written, /sensitivity "1\.4"/);
  assert.doesNotMatch(written, /secret|Sample/);
  assert.equal(configuredName('seta name "a;b"'), '');
});

test('changing configs follows the imported name until the player types a name', async () => {
  const {setup, s} = page();
  setup.open();
  setup.show(3);
  const read = name => setup.readConfig(configFile('seta sensitivity 2\n' + (name ? 'seta name "' + name + '"' : '')));
  await read('Scout');
  await read('Medic');
  assert.equal(s().name, 'Medic');
  assert(setup.nameFromConfig);
  await read('');
  assert.equal(s().name, '');
  assert(!setup.nameFromConfig);
  await read('Scout');
  setup.useDefaults();
  assert.equal(s().name, '');
  assert(!s().own && !setup.nameFromConfig);
  setup.setName('Pilot');
  await read('Medic');
  assert.equal(s().name, 'Pilot');
  assert(!setup.nameFromConfig);
  setup.useDefaults();
  assert.equal(s().name, 'Pilot');
});

test('without a name the last step says what the next game calls the player', async () => {
  const home = new PrivateFolder();
  const put = async (id, name) => {
    let folder = home;
    for (const part of ['main', 'players', id]) folder = await folder.getDirectoryHandle(part, {create: true});
    const file = await (await folder.getFileHandle('config_mp.cfg', {create: true})).createWritable();
    await file.write(new Blob([`seta sensitivity "2"\nseta name "${name}"\n`]));
    await file.close();
  };
  const {setup, s} = page({fs: {opfsHomeDir: async () => home}});
  const last = async () => { await setup.summary(); return [s().summary.name, s().summary.config]; };
  setup.open();
  assert.deepEqual(await last(), ['', 'The game calls you Unknown Soldier. You start with the game’s defaults.']);
  await put('Scrim', '^3Morrow');
  assert.deepEqual(await last(), ['', 'The game calls you Unknown Soldier. You start with the game’s defaults.'], 'no loadout is in use');
  const players = await (await home.getDirectoryHandle('main')).getDirectoryHandle('players');
  const active = await (await players.getFileHandle('active.txt', {create: true})).createWritable();
  await active.write(new Blob(['Scrim']));
  await active.close();
  assert.deepEqual(await last(), ['^3Morrow', 'The name in your loadout “Scrim”']);
  await put('Scrim', 'Unknown Soldier');
  assert.deepEqual(await last(), ['', 'The game calls you Unknown Soldier. You start with your loadout “Scrim”.']);
  await setup.readConfig(configFile('seta sensitivity 2\nseta name "Sample"'));
  setup.setName('');
  assert.deepEqual(await last(), ['', 'The game calls you Unknown Soldier. You start with your own config_mp.cfg.'], 'the config’s name was left out');
  setup.setName('Pilot');
  setup.saveYours();
  assert.deepEqual(await last(), ['Pilot', 'Your name, with your own config_mp.cfg']);
});

test('leaving setup early writes no loadout, and a loadout that can’t be written is said before setup closes', async () => {
  const {setup, s, files} = page();
  setup.open();
  setup.show(3);
  await setup.readConfig(configFile('seta sensitivity 2'));
  setup.cancel();
  assert(!s().open);
  assert.deepEqual(loadouts(files), []);
  setup.open();
  assert.equal(s().own, null);
  setup.show(3);
  await setup.readConfig(configFile('seta sensitivity 2', 'Blue.cfg'));
  await setup.next();
  await later();
  files.gameIsRunning = true;
  await setup.next();
  assert(s().open);
  assert.match(s().problem, /wasn’t brought in\. Configs are read-only while/);
  assert.equal(s().summary.config, 'The game calls you Unknown Soldier. You start with the game’s defaults.');
  await setup.next();
  assert(!s().open);
  assert.deepEqual(loadouts(files), []);
});

test('the profiles in the chosen game folder are offered, by either way to choose it', async () => {
  const profiles = {'main/iw_00.iwd': 'x', 'main/players/active.txt': 'vargr', 'main/players/vargr/config_mp.cfg': 'seta snaps "30"\nseta name "Vargr"\n',
    'main/players/league/config_mp.cfg': 'bind W "+forward"\n', 'main/players/empty/config_mp.cfg': '', 'main/players/vargr/backup/config_mp.cfg': 'seta snaps "20"\n'};
  const folder = new PrivateFolder('Call of Duty 2');
  for (const [path, content] of Object.entries(profiles)) {
    const parts = path.split('/');
    let place = folder;
    for (const part of parts.slice(0, -1)) place = await place.getDirectoryHandle(part, {create: true});
    (await place.getFileHandle(parts.at(-1), {create: true})).data = bytesOf(content);
  }
  const listed = Object.entries(profiles).map(([path, content]) =>
    Object.defineProperty(new File([content], path.split('/').at(-1)), 'webkitRelativePath', {value: 'Call of Duty 2/' + path}));
  const meta = async () => ({files: [{size: 5}]});
  for (const choice of [{handle: folder}, {files: listed}]) {
    const {setup, s, files} = page({fs: {ingestHandle: meta, cacheFolderFiles: meta, folderFiles: all => all}});
    setup.open();
    await setup.next();
    await setup.selectFolder(async () => choice);
    await setup.next();
    setup.skip();
    for (let tries = 0; s().profiles.length === 0 && tries < 50; tries++) await later();
    assert.deepEqual(s().profiles.map(({name, inUse}) => [name, inUse]), [['vargr', true], ['league', false]]);
    await setup.useProfile(s().profiles[0].id);
    assert.deepEqual([s().own.source, s().own.phase, s().name], ['vargr', 'ready', 'Vargr']);
    await setup.next();
    await later();
    await setup.next();
    assert.deepEqual(loadouts(files), ['main/players/Main/config_mp.cfg']);
  }
});

test('the two questions are asked only where there is something to send to, and each answer is kept at once', async () => {
  const none = page();
  none.setup.open();
  assert.deepEqual(none.s().steps, ['welcome', 'data', 'key', 'yours', 'ready']);
  const {setup, s, given} = page({asked: ['crash', 'usage']});
  setup.open();
  assert.deepEqual(s().steps, ['welcome', 'data', 'key', 'yours', 'crash', 'usage', 'ready']);
  setup.show(4);
  setup.skip();
  assert.deepEqual([given, s().view], [[['crash', false]], 'usage']);
  await setup.next();
  await later();
  assert.deepEqual([given, s().view, s().summary.reports], [[['crash', false], ['usage', true]], 'ready', false]);

  const full = page({asked: ['usage'], answers: () => false});
  full.setup.open();
  full.setup.show(4);
  await full.setup.next();
  assert.match(full.s().problem, /couldn’t save your answer, so nothing is sent/);
  assert.equal(full.s().view, 'usage');
  full.setup.skip();
  await later();
  assert.equal(full.s().view, 'ready');
});

test('Cancel stops a copy, and a folder with archives missing names them', async () => {
  let signal;
  const {setup, s} = page({fs: {
    folderFiles: files => files,
    cacheFolderFiles: (files, report, options) => new Promise((done, fail) => {
      assert.equal(options.check, requireArchives);
      ({signal} = options);
      signal.addEventListener('abort', () => fail(signal.reason));
      report({phase: 'progress', bytesTotal: 100, bytesDone: 10, fileName: 'main/iw_00.iwd', fileIndex: 1, fileCount: 16});
    }),
  }});
  setup.open();
  await setup.next();
  const copy = setup.selectFolder(async () => ({files: [{size: 100}]}));
  await later();
  assert.equal(s().view, 'copying');
  setup.skip();
  await copy;
  assert(signal.aborted);
  assert.deepEqual([s().view, s().busy, s().ready, s().problem, s().missing], ['data', false, '', '', null]);
  setup.env.Cod2Fs.cacheFolderFiles = async () => { throw new FolderFaultsError({missing: ['main/iw_15.iwd'], damaged: []}); };
  await setup.selectFolder(async () => ({files: [{size: 100, webkitRelativePath: 'Old copy/main/iw_00.iwd'}]}));
  assert.deepEqual(s().missing, {folder: 'Old copy', missing: ['main/iw_15.iwd'], damaged: []});
});

test('Find a Server on the last step closes setup on Servers; Skip for Now on the name step keeps the old name', async () => {
  const {setup, s, location, state} = page({old: {}});
  setup.open();
  setup.show(3);
  setup.setName('Discard');
  setup.skip();
  await new Promise(done => setTimeout(done));
  assert.equal(s().step, 4);
  assert.deepEqual([s().summary.name, s().summary.config], ['', 'The game calls you Unknown Soldier. You start with the game’s defaults.']);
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
  assert.deepEqual(s().short, {need: 3_700_000_000, room: 0});
  assert.equal(s().view, 'data');
  await pick();
  assert.deepEqual(s().missing, {folder: 'cod2-backup', missing: [], damaged: []});
  await pick();
  assert.match(s().ready, /in this browser’s storage/);
  assert(!s().missing && !s().short);
  await setup.next();
  assert.equal(s().step, 2);
  setup.back();
  assert(s().ready && s().step === 1);
});

test('a folder dropped where the browser only lists it is read like one from the folder field', async () => {
  const entry = (name, content) => typeof content === 'string'
    ? {name, isDirectory: false, file: done => done(new File([content], name))}
    : {name, isDirectory: true, createReader() {
      // One entry a time, as a browser hands over a long folder in parts.
      const left = Object.entries(content);
      return {readEntries: done => done(left.splice(0, 1).map(([inner, value]) => entry(inner, value)))};
    }};
  const dropped = (name, content) => droppedFolder({webkitGetAsEntry: () => entry(name, content)});
  const {files} = await dropped('Call of Duty 2', {'readme.txt': 'r', Main: {'iw_00.iwd': 'a', players: {'active.txt': 'vargr'}}});
  assert.deepEqual(files.map(({webkitRelativePath}) => webkitRelativePath),
    ['Call of Duty 2/readme.txt', 'Call of Duty 2/Main/iw_00.iwd', 'Call of Duty 2/Main/players/active.txt']);
  assert.equal(await files[1].text(), 'a');
  assert.equal((await dropped('main', {'IW_00.IWD': 'a'})).files.length, 1);
  // Not the game: what lies below is left alone.
  assert.deepEqual((await dropped('Downloads', {'notes.txt': 'n', get other() { return {get deep() { throw Error('walked'); }}; }})).files, []);
  await assert.rejects(droppedFolder({webkitGetAsEntry: () => ({name: 'x', isDirectory: true, createReader: () => ({
    readEntries: (_, failed) => failed(new DOMException('gone', 'NotFoundError'))})})}), {name: 'NotFoundError'});
  // Never import a partial list from a browser that can't open one of its entries.
  const chunks = [[{name: 'iw_00.iwd', isDirectory: false}], []];
  await assert.rejects(droppedFolder({webkitGetAsEntry: () => ({name: 'main', isDirectory: true,
    createReader: () => ({readEntries: done => done(chunks.shift())})})}), {name: 'NotReadableError'});
  const folder = {kind: 'directory'};
  assert.deepEqual(await droppedFolder({getAsFileSystemHandle: async () => folder, webkitGetAsEntry() { throw Error('asked'); }}), {handle: folder});
  for (const item of [undefined, {webkitGetAsEntry: () => null}, {webkitGetAsEntry: () => entry('a.zip', 'z')}])
    assert.deepEqual(await droppedFolder(item), {handle: null});
  assert.deepEqual([undefined, class {}, class { webkitGetAsEntry() {} }, class { getAsFileSystemHandle() {} }].map(canDropFolder),
    [canDropFolder(), false, true, true]);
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

test('a browser that makes no file on a full disk shows how much room the game needs', async () => {
  for (const [left, short, problem] of [['room', {need: 0, room: 0}, undefined], 
    ['fine', undefined, 'This browser didn’t let CoD2 Unbound read that folder. Choose it again.']]) {
    const {setup, s} = page({fs: {
      ingestHandle: async () => { throw new DOMException('Permission denied', 'NotAllowedError'); }, tryStorage: async () => left,
    }});
    setup.open();
    await setup.next();
    await setup.selectFolder(async () => ({handle: {kind: 'directory'}}));
    assert.deepEqual(s().short || undefined, short);
    assert.equal(s().problem || undefined, problem);
    assert(!s().busy && !s().ready);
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
    assert.match(s().problem, /can’t be used here.*choose it with the button/);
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
  assert.deepEqual(none.s().missing, {folder: 'Downloads', missing: [], damaged: []});
  const cached = page({fs: {getCacheMeta: async () => ({files: [{size: 999}]})}});
  cached.setup.open();
  await cached.setup.next();
  assert(cached.s().ready);
});

const archives = Array.from({length: 16}, (_, i) => ({path: `main/iw_${String(i).padStart(2, '0')}.iwd`, size: 231e6}));
const copied = {title: 'Your game files are ready', detail: 'They are in this browser’s storage on this computer. Nothing was uploaded.',
  card: 'All 16 game files are here', note: '3.70 GB, copied from your own folder. That folder is unchanged.'};
const stage = s => filesStage(s());

test('the files step is done in its own words once the files are copied, and stays so after Back', async () => {
  let finish;
  const {setup, s} = page({fs: {
    ingestHandle: (handle, report) => new Promise(done => {
      report({phase: 'copy', bytesDone: 1, bytesTotal: 2, fileName: 'main/iw_00.iwd', fileIndex: 1, fileCount: 16});
      finish = () => done({files: archives});
    }),
  }});
  setup.open();
  await setup.next();
  assert.equal(stage(s), 'add');
  const copy = setup.selectFolder(async () => ({handle: {kind: 'directory', name: 'cod2'}}));
  await new Promise(done => setTimeout(done));
  assert.equal(stage(s), 'copying');
  finish();
  await copy;
  assert.equal(stage(s), 'done');
  assert.deepEqual(readyWords(s().files), copied);
  await setup.next();
  setup.back();
  assert.equal(stage(s), 'done');
  // Choosing another folder and closing the picker leaves the step done.
  await setup.selectFolder(async () => { throw new DOMException('cancelled', 'AbortError'); });
  assert.equal(stage(s), 'done');
});

test('files that were there before make the step done, and the step never asks for them meanwhile', async () => {
  let answer;
  const {setup, s} = page({manifest: () => new Promise(done => { answer = done; }), fs: {getCacheMeta: async () => ({files: archives})}});
  setup.open();
  const step = setup.next();
  assert.equal(stage(s), 'checking');
  answer(null);
  await step;
  assert.equal(stage(s), 'done');
  assert.deepEqual(readyWords(s().files), copied);
});

test('Welcome says when the game files are in this browser already', async () => {
  const settled = () => new Promise(done => setTimeout(done));
  for (const [fs, here] of [[{getCacheMeta: async () => ({files: archives})}, true], [{}, false],
    [{getCacheMeta: async () => ({files: archives}), readCached: async () => { throw new DOMException('gone', 'NotFoundError'); }}, false],
    [{getCacheMeta: async () => { throw Error('closed'); }}, false]]) {
    const {setup, s} = page({fs});
    setup.open();
    assert.equal(s().filesHere, false);
    await settled();
    assert.equal(s().filesHere, here);
  }
  // An answer for a setup that was closed and opened again is not its own.
  let answer;
  const {setup, s} = page({fs: {getCacheMeta: () => new Promise(done => { answer ??= done; })}});
  setup.open();
  setup.cancel();
  setup.open();
  answer({files: archives});
  await settled();
  assert.equal(s().filesHere, false);
});

test('copied files that the browser has cleared or cut short are asked for again', async () => {
  for (const [gone, words] of [[1, /^1 game file is missing from this browser\. Choose your folder again/], [3, /^3 game files are missing from this browser\. Choose/]]) {
    const {setup, s} = page({fs: {getCacheMeta: async () => ({files: archives}), readCached: async ({path, size}) => {
      const number = archives.findIndex(file => file.path === path);
      if (number < gone) throw new DOMException('gone', 'NotFoundError');
      return {size};
    }}});
    setup.open();
    await setup.next();
    assert.equal(stage(s), 'add');
    assert.match(s().problem, words);
    assert(!s().ready);
  }
});

test('a finished step says no more than is known, for each place the files can be', async () => {
  const part = page({fs: {getCacheMeta: async () => ({files: archives.slice(3)})}});
  part.setup.open();
  await part.setup.next();
  assert.equal(readyWords(part.s().files).card, 'Your game files are here');
  const direct = page({storage: 'direct', fs: {getSavedHandle: async () => ({}), enumerateInstall: async () => ({files: archives})}});
  direct.setup.open();
  await direct.setup.next();
  assert.equal(stage(direct.s), 'done');
  assert.match(readyWords(direct.s().files).note, /allow access/);
  await direct.setup.selectFolder(async () => ({handle: {kind: 'directory'}}));
  assert.equal(readyWords(direct.s().files).card, 'All 16 game files are in it');
  assert.match(readyWords(direct.s().files).detail, /Nothing is copied or uploaded\.$/);
  const site = page({paired: true, manifest: async () => ({})});
  site.setup.open();
  await site.setup.next();
  assert.equal(stage(site.s), 'done');
  assert.match(readyWords(site.s().files).detail, /nothing to choose/);
  // The words before the copy ask for something, and none of these does.
  for (const {s} of [part, direct, site]) assert.doesNotMatch(Object.values(readyWords(s().files)).join(' '), /\b(Add|Choose|Drag|Install|needed)\b/);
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

const folderTick = () => new Promise(resolve=>setImmediate(resolve));

async function gamePicker({fromHome=false,direct=false,permission='denied',cache=true,remember=true,grant=true}={}) {
  const calls=[], view={};
  const controls={pick:new EventTarget(),change:new EventTarget(),resume:new EventTarget(),clear:new EventTarget(),
    input:Object.assign(new EventTarget(),{click(){calls.push('pick');}})};
  const meta={files:[{path:'main/iw_00.iwd'}]}, handle={name:'Game'};
  const fs={
    hasFsAccess:()=>remember,hasOpfs:()=>true,
    async getCacheMeta(){assert(!direct);return cache?meta:null;},
    async getSavedHandle(){calls.push('handle');return handle;},
    async queryHandlePermission(h){assert.equal(h,handle);return permission;},
    async requestHandlePermission(h){assert.equal(h,handle);calls.push('permission');return grant?'granted':'denied';},
    async clearCache(){calls.push('clear');},async forgetHandle(){calls.push('forget');}
  };
  const {chooseFolder}=runInNewContext(load('game_start.js')+'\nGameStart',{Cod2Fs:fs,DOMException,Error});
  const files={
    async fromCache(data){assert.equal(data, meta);calls.push('cache');},
    async fromHandle(h){assert.equal(h,handle);calls.push('folder');},
    async fromInput(chosen){calls.push(chosen[0].name);throw new Error('incomplete');}
  };
  const card={fail(message,offer){assert.match(message,/Set up again/);assert.equal(offer,true);calls.push('fail');},close(){calls.push('close');}};
  await chooseFolder({controls,direct,fromHome,files,card,showLoading:patch=>Object.assign(view,patch),setMsg(text){view.message=text;}});
  return {calls,view,controls,files,fs};
}

test('launcher reuses cached files while a direct visit still checks the installation', async () => {
  for(const [fromHome,direct,expected] of [[true,false,['cache']],[false,false,['handle','folder']],[true,true,['handle','folder']]]) {
    const page=await gamePicker({fromHome,direct,permission:'granted'});
    assert.deepEqual(page.calls,expected);
  }
});

test('Play from Cache starts once without also asking for an old folder', async () => {
  const {controls,calls,view}=await gamePicker();
  assert.equal(view.resume,'Play from Cache');
  controls.resume.dispatchEvent(new Event('click'));
  controls.resume.dispatchEvent(new Event('click'));
  await folderTick();
  assert.deepEqual(calls,['handle','close','cache']);
});

test('Use This Folder asks during the click and falls back only to a saved copy', async () => {
  for (const [grant,cache,last] of [[true,true,'folder'],[false,true,'cache'],[false,false,null]]){
    const {view,calls,controls}=await gamePicker({permission:'prompt',grant,cache});
    assert.equal(view.resume,'Use This Folder');
    controls.resume.dispatchEvent(new Event('click'));
    assert.equal(calls.at(-1),'permission');
    await folderTick();
    assert.deepEqual(calls,['handle','close','permission',...(last?[last]:[])]);
    if(!last){assert.equal(view.disabled,false);assert.match(view.message,/Allow access/);}
  }
});

test('aborted file operations clear progress and tell the player what failed', async () => {
  for (const operation of ['import','permission','cache','clear']) {
    const {controls,files,fs,view}=await gamePicker({permission:operation==='permission'?'prompt':'denied'});
    async function abort() {
      Object.assign(view,{showProgress:true,file:'Copying 1/1'});
      throw new DOMException('Storage operation stopped','AbortError');
    }
    files.fromInput=fs.requestHandlePermission=files.fromCache=fs.clearCache=abort;
    if (operation==='import') {
      controls.input.files=[{name:'file.iwd'}];
      controls.input.dispatchEvent(new Event('change'));
    } else {
      controls[operation==='clear'?'clear':'resume'].dispatchEvent(new Event('click'));
    }
    await folderTick();
    assert.equal(view.disabled,false,operation);
    assert.equal(view.showProgress,false,operation);
    assert.equal(view.file,'',operation);
    assert.equal(view.message,'Storage operation stopped',operation);
  }
});

test('cancelling the directory picker keeps the active controls and allows another choice', async () => {
  for (const control of ['pick','change']) {
    const {controls,fs,view}=await gamePicker();
    const before={...view};
    let cancel, calls=0;
    fs.pickDirectory=()=>new Promise((resolve,reject)=>{++calls;cancel=reject;});
    for (let attempt=1; attempt<=2; ++attempt) {
      controls[control].dispatchEvent(new Event('click'));
      controls[control].dispatchEvent(new Event('click'));
      assert.equal(calls,attempt);
      assert.deepEqual(view,before);
      cancel(new DOMException('Closed','AbortError'));
      await folderTick();
      assert.deepEqual(view,before);
    }
    fs.pickDirectory=async()=>{throw new DOMException('Permission refused','NotAllowedError');};
    controls[control].dispatchEvent(new Event('click'));
    await folderTick();
    assert.equal(view.message,'Permission refused');
    assert.equal(view.disabled,false);
  }
});

test('the same repaired folder can be picked after an incomplete read', async () => {
  const {controls,calls,view}=await gamePicker({remember:false,cache:false});
  assert.equal(view.disabled,false);
  for(let i=0;i<2;++i){
    controls.pick.dispatchEvent(new Event('click'));
    controls.input.value='game';
    controls.input.files=[{name:'iw_00.iwd'}];
    controls.input.dispatchEvent(new Event('change'));
    assert.equal(controls.input.value,'');
    await folderTick();
    assert.equal(view.disabled,false);
    assert.equal(view.showProgress,false);
    assert.equal(view.message,'incomplete');
  }
  assert.deepEqual(calls,['fail','pick','iw_00.iwd','pick','iw_00.iwd']);
});

test('clearing a copy drops the old folder and restores the picker even on a storage refusal', async () => {
  const {controls,calls,view,fs}=await gamePicker();
  fs.clearCache=async()=>{throw new Error('refused');};
  controls.clear.dispatchEvent(new Event('click'));await folderTick();
  assert.equal(view.message,'refused');
  assert.equal(view.disabled,false);
  assert.equal(view.resume,'Play from Cache');
  fs.clearCache=async()=>calls.push('clear');
  controls.clear.dispatchEvent(new Event('click'));await folderTick();
  assert.deepEqual(calls,['handle','close','clear','forget']);
  assert.equal(view.resume,'');
  assert.equal(view.clear,false);
  assert.equal(view.disabled,false);
});

test('a later failure forgetting the folder cannot offer a copy that was already cleared', async () => {
  const {controls,calls,view,fs}=await gamePicker();
  fs.forgetHandle=async()=>{throw new Error('forget failed');};
  controls.clear.dispatchEvent(new Event('click'));await folderTick();
  assert.equal(view.message,'forget failed');
  assert.equal(view.disabled,false);
  assert.equal(view.resume,'');
  assert.equal(view.clear,true);
  controls.resume.dispatchEvent(new Event('click'));
  assert.deepEqual(calls,['handle','close','clear']);
});

test('selected, cached and hosted archives retain their separate mount paths and bytes', async () => {
  const path='main/iw_00.iwd',file=new Blob(['AB']),sha256='a'.repeat(64);
  const entry={path,size:2,storagePath:'packs/active.iwd',sha256};
  const {gameFiles}=runInNewContext(load('game_start.js')+'\nGameStart',{
    setTimeout, Cod2Fs:{OPFS_ROOT:'cod2',readCached:async item=>{assert.equal(item,entry);return file;},
      enumerateInstall:async()=>({files:[{path,file}]}),folderFiles:()=>[{path,file}]},
    HostedAssets:{diskDirectory:'packs',async load(files,write,progress,disk){
      assert.equal(files[0],entry);write(entry,disk?undefined:new Uint8Array([65,66]));progress(2,2,path);
    }}
  });
  for(const [source,disk,direct,target] of [
    ['fromCache',true,false,['/opfs/cod2/packs/active.iwd','/install/'+path]],
    ['fromSite',true,false,['/opfs/packs/'+sha256,'/hosted/'+path]],
    ['fromHandle',true,true,['/install',path]],
    ['fromInput',true,true,['/install',path]],
    ...['fromCache','fromInput','fromSite'].map(source=>[source,false,false,['/cod2/'+path,65,66]])
  ]){
    const calls=[];
    const page={base:'/cod2',home:'/home',direct,disk,
      fs:{mkdirTree(){},symlink(...args){calls.push(args);},writeFile(name,bytes,opts){assert.equal(opts.canOwn,true);calls.push([name,...bytes]);}},
      async setupHome(){calls.push('home');},select(files,base){if(base)page.base=base;},
      mountPicked(files){assert.equal(files[0].file,file);calls.push([page.base,files[0].path]);},
      setMsg(){},showBar(){},setProgress(done,total,name){assert.deepEqual([done,total,name],[2,2,path]);},
      async startGame(){calls.push('start');}
    };
    await gameFiles(page)[source]({files:[entry]});
    assert.deepEqual(calls,['home',target,'start'],source);
  }
});

test('the game page shows the starting card only for a launcher start, and fails on it in plain words', () => {
  const shell = load('shell.html');
  assert.match(shell, /GameStart\.initialize\(GamePage, console, launcher,/);
  assert.doesNotMatch(shell, /callMain|[.]clientState|[.]loadEngine/);
  const inline = shell.slice(shell.indexOf('<script>') + '<script>'.length, shell.indexOf('</script>',shell.indexOf('<script>')));
  const visits = [], nodes = new Map();
  function getElementById(id) {
    if (!nodes.has(id)) nodes.set(id, {focus() { visits.push('focus ' + id); }});
    return nodes.get(id);
  }
  const context = {location:{pathname:'/stock/cod2.html'}, document:{getElementById}, GamePage:{mount() {}},
    GameStart:{initialize(page) { assert.equal(page, context.GamePage); visits.push('ready'); }}};
  runInNewContext(inline,context);
  assert.deepEqual(visits,['ready']);
  for (const missing of ['GameStart','GamePage']) {
    visits.length = 0;
    runInNewContext(inline,{...context,[missing]:undefined});
    assert.deepEqual(visits,['focus reloadPage']);
    assert.match(getElementById('runtimeStatus').textContent,/reload/);
  }
  const overlay = {style:{display:'grid'}}, closed = [];
  const report = runInNewContext(load('game_start.js') + '\nGameStart.clientState(globalThis)', {
    overlay, Module:{}, transport:{}, voiceInput:{reset() {}}, enableBackgroundHost() {},
    canvas:{focus() {}}, input:{refreshHiddenCursor() {}},
    cod2StartCard:{close() { closed.push(overlay.style.display); }},
  });
  report(8);
  assert.deepEqual(closed, ['none']);
});

test('the starting card says that it waits for the game in another tab, and only while it does', async () => {
  const start = request => {
    const sent = [], timers = [], mounted = [];
    const {acquireHome} = runInNewContext(load('game_start.js') + '\nGameStart', {
      navigator:{locks:{request}},
      setTimeout(task, delay) {assert.equal(delay,500); return timers.push(task)-1;},
      clearTimeout(timer) {timers[timer] = null;}
    });
    const ready = acquireHome(async () => {mounted.push('mount');}, detail => sent.push(detail), () => mounted.push('ready'));
    return {sent, ready, mounted, wait: () => timers[0]?.()};
  };
  const free = start((name,task) => {assert.equal(name,'cod2-player-home'); return task();});
  await free.ready;
  free.wait();
  assert.deepEqual(free.sent, []);
  assert.deepEqual(free.mounted,['mount','ready']);
  let grant;
  const held = start((name,task)=>new Promise(resolve=>{grant=()=>resolve(task());}));
  held.wait();
  assert.match(held.sent[0], /running in another tab/);
  grant();
  await held.ready;
  assert.equal(held.sent.length,2);
  assert.equal(held.sent[1],undefined);
  for (const request of [() => {throw Error('Denied');}, async () => {throw Error('Denied');}]) {
    const denied = start(request);
    await assert.rejects(denied.ready,/Denied/);
    denied.wait();
    assert.deepEqual(denied.sent,[]);
    assert.deepEqual(denied.mounted,[]);
  }
});

test('both profile mounts can retry a failure and remove temporary callbacks', async () => {
  const calls = [], directory = {};
  const root = {async getDirectoryHandle(name, options) {assert.equal(options.create,true); calls.push(name); return directory;}};
  const storage = {getDirectory:async()=>root};
  const {mountHome} = runInNewContext(load('game_start.js') + '\nGameStart', {
    navigator:{storage}, DOMException,
    Cod2Fs:{async discardAbandonedProfileWrites(home) {assert.equal(home,directory); calls.push('discard');}}
  });
  const engine = {_cod2_mount_opfs() {throw Error('failed');}};
  await assert.rejects(mountHome(engine),/failed/);
  assert.equal('opfsMounted' in engine,false);
  engine._cod2_mount_opfs = () => -2;
  await assert.rejects(mountHome(engine),/storage \(-2\)/);
  assert.equal('opfsMounted' in engine,false);
  engine._cod2_mount_opfs = function () {queueMicrotask(()=>this.opfsMounted(0)); return 0;};
  assert.equal(await mountHome(engine),directory);
  assert.equal('opfsMounted' in engine,false);
  assert.deepEqual(calls,['home','discard']);
  const denied = new DOMException('Full','QuotaExceededError');
  storage.getDirectory = async () => { throw denied; };
  await assert.rejects(mountHome(engine),error=>error===denied);
  const fs = {filesystems:{IDBFS:42}, mkdirTree:path=>calls.push(path),
    mount(backend,options,path) {calls.push(backend,options.autoPersist,path);},
    syncfs(read,done) {assert.equal(read,true); done(Error('sync'));},
    unmount(path) {calls.push('unmount',path);}};
  await assert.rejects(mountHome({},fs,'/legacy'),/sync/);
  assert.deepEqual(calls.slice(2),['/legacy',42,true,'/legacy','unmount','/legacy']);
  fs.syncfs = (read,done)=>done(null);
  assert.equal(await mountHome({},fs,'/legacy'),undefined);
  assert.equal(calls.filter(c=>c==='unmount').length,1);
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

test('the room for the game is never called enough, only too little where the browser says so', async () => {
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
  // A fixed figure in one browser and half the disk's size in another: neither is the free space.
  const large = await measured(async () => ({quota: 251e9, usage: 3.7e9}));
  assert.deepEqual([large.ok, large.state], [true, 'Not measured']);
  assert.match(large.d, /can’t see how much is free/);
  assert.doesNotMatch(large.d + roomNeeded(247.3e9) + roomNeeded(null), /247|allows/);
  const small = await measured(async () => ({quota: 5e9, usage: 3e9}));
  assert.deepEqual([small.ok, small.state], [false, 'Too little']);
  assert.match(small.d, /allows this site only about 2\.00 GB\.$/);
  assert.match(roomNeeded(2e9), /but this browser allows this site only about 2\.00 GB\./);
  assert.equal((await measured(async () => ({}))).state, 'Not measured');
  // Brave tells every site 2 GiB and lets it keep far more.
  assert.equal((await measured(async () => ({quota: 2 ** 31, usage: 0}))).state, 'Not measured');
  assert.equal((await measured(async () => { throw Error('private'); })).state, 'Not measured');
  const none = page({});
  const rows = browserCheck(none);
  assert.equal(rows.at(-1).state, 'Missing');
  assert.equal(await measureRoom(rows, none), rows);
});

test('a browser that can’t write a site’s files is told so before setup, by what it can do and not by its name', () => {
  const env = (prototype, storage = {getDirectory() {}}, dataset = {}) => ({
    document: {createElement: () => ({getContext: () => ({})}), body: {dataset, requestPointerLock() {}}},
    navigator: {storage}, FileSystemFileHandle: prototype && {prototype},
  });
  assert.equal(browserCheck(env({createWritable() {}})), null);
  assert.equal(browserCheck(env(undefined, {}, {storage: 'direct'})), null);
  for (const old of [undefined, {}]) {
    const rows = browserCheck(env(old));
    assert.deepEqual(rows.filter(({ok}) => !ok).map(({t, state}) => [t, state]), [['Saving your settings', 'Missing']]);
    assert.match(rows.find(({ok}) => !ok).d, /too old .* Safari can from version 26/);
    assert.equal(rows.at(-1).t, 'Room for the game');
  }
});

test('a refused folder is named for what it is: not the game, an older copy, or one with files missing or damaged', async () => {
  const archive = new Blob([await zipFile([{name: 'maps/mp/a.txt', data: bytesOf('a'), modified: new Date()}])]);
  const all = Array.from({length: 16}, (_, i) => ({path: 'main/IW_' + String(i).padStart(2, '0') + '.iwd', file: archive}));
  const look = async files => {
    const error = await requireArchives(files).then(() => null, found => found);
    return error && [refusedTitle(error), refusedRow(error)];
  };
  assert.equal(await look(all), null);
  assert.deepEqual(await look([{path: 'main/other.iwd', file: archive}]), ['That folder isn’t the game', 'No game archives found']);
  assert.deepEqual([refusedTitle({missing: [], damaged: []}), refusedRow({missing: [], damaged: []})], ['That folder isn’t the game', 'No game archives found']);
  assert.deepEqual(await look(all.slice(0, 15)), ['This copy needs the 1.3 update', '15 of 16 game archives found']);
  assert.deepEqual(await look(all.slice(1)), ['Some game files are missing', '15 of 16 game archives found']);
  assert.deepEqual(await look(all.slice(0, 4)), ['Some game files are missing', '4 of 16 game archives found']);
  const cut = all.with(7, {...all[7], file: archive.slice(0, archive.size - 30)});
  assert.deepEqual(await look(cut), ['1 game file is damaged', 'All 16 game archives present, one of them incomplete']);
  assert.deepEqual(await look(cut.with(3, {...all[3], file: new Blob(['x'])})), ['2 game files are damaged', 'All 16 game archives present, two of them incomplete']);
  assert.deepEqual(await look(cut.slice(1)), ['Some game files are missing or damaged', '15 of 16 game archives found']);
  assert.deepEqual(await look(cut.slice(0, 15)), ['Some game files are missing or damaged', '15 of 16 game archives found'], 'an older copy with a fault of its own');
});

test('touch is a choice for this tab, never a way past graphics or storage checks', async () => {
  const {phone, touchEnabled} = await import(new URL('launcher/src/lib/setup.ts', root));
  const {env} = page();
  env.matchMedia = query => ({matches: query === '(pointer: coarse)'});
  env.document.createElement = () => ({getContext: () => ({})});
  env.FileSystemFileHandle = {prototype: {createWritable() {}}};
  env.navigator.storage.getDirectory = () => {};
  assert(phone(env));
  assert(!touchEnabled(env));
  assert.equal(browserCheck(env).find(row => !row.ok).t, 'Keyboard and mouse');
  env.sessionStorage.setItem(env.GameLaunch.scope + 'touch', '1');
  assert(touchEnabled(env));
  assert.equal(browserCheck(env), null);
  delete env.navigator.storage.getDirectory;
  assert.equal(browserCheck(env).find(row => !row.ok).t, 'Room for the game');
  env.document.createElement = () => ({getContext: () => null});
  assert.equal(browserCheck(env).find(row => !row.ok).t, '3D graphics');
  env.matchMedia = query => ({matches: query !== '(hover: hover)'});
  assert(!touchEnabled(env));
  env.matchMedia = query => ({matches: query === '(pointer: coarse)'});
  env.sessionStorage.getItem = () => { throw Error('unavailable'); };
  assert(!touchEnabled(env));
});

test('Next waits for the summary, even when the browser answers late', async () => {
  const {setup, env, s} = page();
  setup.open();
  setup.show(s().steps.indexOf('yours'));
  const storage = Promise.withResolvers();
  env.navigator.storage.persisted = () => storage.promise;
  let finished = false;
  const next = setup.next().then(() => { finished = true; });
  await later();
  assert.equal(s().view, 'ready');
  assert.equal(finished, false);
  storage.resolve(true);
  await next;
  assert.equal(s().summary.kept, 'kept');
});

test('a late answer from the previous summary cannot replace the current one', async () => {
  const {setup, env, s} = page();
  setup.open();
  const first = Promise.withResolvers();
  env.navigator.storage.persisted = () => first.promise;
  const old = setup.summary();
  setup.back();
  env.navigator.storage.persisted = async () => true;
  await setup.summary();
  assert.equal(s().summary.kept, 'kept');
  first.resolve(false);
  await old;
  assert.equal(s().summary.kept, 'kept');
});

test('Setup still opens when the browser refuses the first storage probe', async () => {
  const {setup, s} = page({fs: {hasOpfs() { throw Error('Storage access blocked'); }}});
  setup.open();
  assert.equal(s().view, 'welcome');
  await setup.next();
  assert.equal(s().view, 'data');
  assert.equal(s().busy, false);
});

test('Setup explains a refused paste and never replaces later typing with a delayed reply', async () => {
  const {setup, s} = page();
  setup.open();
  setup.show(s().steps.indexOf('key'));
  await setup.pasteKey(async () => { throw Error('Clipboard blocked'); });
  assert.match(s().keyProblem, /paste/i);
  const clip = Promise.withResolvers();
  const pasting = setup.pasteKey(() => clip.promise);
  setup.setKey('typed');
  clip.resolve('old text');
  await pasting;
  assert.equal(s().key, 'typed');
  assert.equal(s().keyProblem, '');
});
