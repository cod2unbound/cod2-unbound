import assert from 'node:assert/strict';
import {readdirSync, readFileSync} from 'node:fs';
import {test} from 'node:test';
import {ConfigsMemory, browser, refuseFiles, refusals} from './configs_files.mjs';
import {text} from './core_cases.mjs';
import {BrowserStorage, mapPack} from './launcher_hosting_storage.mjs';

// What the launcher says when the browser refuses to keep something: a sentence, never the browser's own words.
const sources = new URL('../../src/web/launcher/src/', import.meta.url);
const lib = name => import(new URL(`lib/${name}.ts`, sources));
const {StorageError, savingWords, storageError, wordsOf} = await lib('storage-words');
const {ProfileFiles, RecordFiles} = await lib('configs-files');
const {Configs} = await lib('configs');
const {Hosting} = await lib('hosting');
const {mapSources} = await lib('hosting-files');
const {Library} = await lib('library');
const {LauncherSettings} = await lib('settings');
const {PlayerKey} = await lib('player-key');
const {Setup} = await lib('setup');
const {keyChecksum} = await lib('key');

const noRoom = 'This browser has no room left for CoD2 Unbound. Free some space on this computer, then try again.';
const refused = 'This browser didn’t let CoD2 Unbound save files. Close other tabs with it, or restart the browser, then try again.';
const raw = 'Permission denied';
const denied = (name = 'NotAllowedError', words = raw) => new DOMException(words, name);
const env = left => ({Cod2Fs: refusals(() => left)});
/* The browser's words with what each answer about room makes of them. */
const cases = [['NotAllowedError', 'room', noRoom], ['UnknownError', 'refused', refused], ['NoModificationAllowedError', 'fine', refused]];

const setupPage = {document: {body: {dataset: {}}}};
/* Everything that the console was given during a test. */
function listen(t) {
  const lines = [];
  for (const kind of ['error', 'warn', 'info', 'log', 'debug']) t.mock.method(console, kind, (...words) => lines.push(words.map(String).join(' ')));
  return lines;
}
async function refusing(name, task) {
  refuseFiles(name);
  try { return await task(); } finally { refuseFiles(null); }
}

test('a refused file becomes one of two sentences, and the console keeps the browser’s words', async t => {
  const lines = listen(t);
  for (const [name, left, sentence] of cases) assert.equal(await savingWords(denied(name), 'other', env(left)), sentence);
  assert.equal(await savingWords(denied('QuotaExceededError'), 'other', env('fine')), noRoom, 'a file too large for what is left');
  assert.equal(await savingWords(denied('SecurityError'), 'other', env('refused')), refused);
  assert.deepEqual(lines, ['NotAllowedError', 'UnknownError', 'NoModificationAllowedError', 'QuotaExceededError', 'SecurityError'].map(name => `[storage] ${name}: ${raw}`));
  // Any other error of the browser is no answer either, and the launcher's own sentences stay.
  assert.equal(await savingWords(denied('InvalidStateError'), 'other', env('room')), 'other');
  assert.equal(wordsOf(TypeError('x is not a function'), 'other'), 'other');
  assert.equal(wordsOf(Error(''), 'other'), 'other');
  assert.equal(wordsOf('text', 'other'), 'other');
  assert.equal(wordsOf(Error('Choose another name.'), 'other'), 'Choose another name.');
  const told = new StorageError(noRoom);
  assert.equal(await storageError(told, env('fine')), told, 'a sentence is not looked at twice');
});

test('a private storage diagnostic gets the name alone, without a second copy on the console', async t => {
  const logged = listen(t), sent = [];
  await storageError(denied(), {...env('fine'), diagnostics: {error: (...words) => sent.push(words)}}, true);
  assert.deepEqual(sent, [['[storage]', 'NotAllowedError']]);
  assert.deepEqual(logged, []);
});

test('a browser that never answers about room does not keep the player waiting', async t => {
  listen(t);
  t.mock.timers.enable({apis: ['setTimeout']});
  const words = savingWords(denied(), 'other', {Cod2Fs: {...refusals(), tryStorage: () => new Promise(() => {})}});
  await Promise.resolve();
  t.mock.timers.tick(3000);
  assert.equal(await words, refused);
});

test('Configs says why a loadout is not saved, and the page’s own records do too', async t => {
  listen(t);
  for (const [name, left, sentence] of cases) {
    const page = browser();
    page.left = left;
    const configs = new Configs(new ProfileFiles(page.env), 'cod2x');
    await configs.open(null);
    await refusing(name, () => configs.create('Main'));
    assert.equal(configs.state.failure.message, sentence);
    await assert.rejects(refusing(name, () => new RecordFiles(page.env).write('shared-setups.json', text('{}'))), {message: sentence});
  }
  const configs = new Configs(new ConfigsMemory(), 'cod2x');
  configs.fail('Title', denied('NotReadableError'));
  assert.equal(configs.state.failure.message, 'Something went wrong. Try again.');
});

test('a loadout that can’t be read is listed without the browser’s words', async () => {
  const page = browser(), files = new ProfileFiles(page.env);
  await files.exclusive(async () => { await files.write('main/players/Main/config_mp.cfg', text('')); await files.write('main/players/active.txt', text('Main')); });
  const read = files.read.bind(files);
  files.read = async path => { if (path.endsWith('studio.json')) throw denied('NotReadableError'); return read(path); };
  const configs = new Configs(files, 'cod2x');
  await configs.open(null);
  assert.deepEqual(configs.state.loadouts.map(({problem}) => problem), ['This loadout can’t be read.']);
});

test('a recording that is refused says why, when it is added and when it is renamed', async t => {
  listen(t);
  for (const [name, left, sentence] of cases) {
    const page = browser(), files = new ProfileFiles(page.env);
    page.left = left;
    await files.exclusive(() => files.write('main/demos/old.dm_1', text('x')));
    const library = new Library({files, weapons: new Map(), newReader: () => ({read: async () => ({output: new Uint8Array(), status: 0}), close() {}})});
    await library.load();
    await refusing(name, () => library.add([new File(['four'], 'cup.dm_1')]));
    assert.deepEqual(library.state.notes.map(({text}) => text), ['cup.dm_1 wasn’t added. ' + sentence]);
    const {problem} = await refusing(name, () => library.rename(library.state.demos[0], 'new'));
    assert.equal(problem, 'This recording couldn’t be renamed. ' + sentence);
  }
});

const secret = 'mapletree7';
/* Servers > Hosting with one saved server in one browser. */
async function hosting(left, hand = async () => 'start') {
  const where = new BrowserStorage(), plain = new Map(), notices = [], tab = where.tab();
  tab.Cod2Fs.tryStorage = async () => left;
  const page = new Hosting({
    env: {
      GameLaunch: {scope: 's:'}, location: {hash: '#hosting', href: 'https://game.example/index.html#hosting'}, ...tab,
      localStorage: {getItem: key => plain.get(key) ?? null, setItem: (key, value) => plain.set(key, value)},
      sessionStorage: {getItem: () => null, removeItem() {}},
      HostedPasswords: class { load = async () => null; save = async () => {}; forget = async () => {}; },
      ServerPasswords: class { hand = hand; },
      fetch: async () => new Response(null, {status: 204, headers: {'X-CoD2-Matches': '1'}}),
    },
    notify: message => notices.push(message), play() {},
  });
  page.navigate();
  page.create();
  page.update(page.state.draft.id, {joinPassword: secret});
  page.saveDraft();
  for (let turn = 0; turn < 500 && page.state.reading; turn++) await new Promise(next => setImmediate(next));
  return {where, page, notices};
}

test('Hosting says why a map is not kept or removed, and why a server does not start', async t => {
  const lines = listen(t);
  for (const [name, left, sentence] of cases) {
    // The words of an error about the start could hold the server's password.
    const {where, page, notices} = await hosting(left, async start => { throw denied(name, 'no place for ' + start); });
    const pack = async file => mapSources([Object.assign(await mapPack('mp_one'), {name: file})]);
    where.copying = async () => { throw denied(name); };
    await page.addFiles(await pack('one.iwd'), assert.fail);
    assert.deepEqual(page.state.filesProblem, {title: '“one.iwd” couldn’t be copied.', detail: sentence});
    where.copying = async () => {};
    await page.addFiles(await pack('one.iwd'), assert.fail);
    assert.equal(page.state.filesProblem, null);
    const [file] = page.content(page.current().id), {change} = page.env.Cod2Fs.hosted;
    page.env.Cod2Fs.hosted.change = async () => { throw denied(name); };
    await page.removeFile(file);
    assert.deepEqual(page.state.filesProblem, {title: '“one.iwd” couldn’t be removed.', detail: 'Nothing was changed. ' + sentence});
    page.env.Cod2Fs.hosted.change = change;
    await page.start();
    assert.deepEqual(notices, [sentence]);
  }
  assert(lines.length > 0 && !lines.some(line => line.includes(secret)), 'a password reached the console');
});

test('the name and the settings say why they are not kept', async t => {
  listen(t);
  const settings = new LauncherSettings({
    GameLaunch: {scope: 's:', settings: value => ({...value})}, GameConfig: {pending: () => null},
    localStorage: {getItem: () => null, setItem() { throw denied('QuotaExceededError', 'The quota has been exceeded.'); }},
  });
  const error = (() => { try { settings.save({...settings.preferences, name: 'Morrow'}); } catch (thrown) { return thrown; } })();
  assert.equal(await savingWords(error, 'Couldn’t save your name.', env('room')), noRoom);
  assert.notEqual(settings.preferences.name, 'Morrow');
  // The same choices on setup's own page.
  const setup = new Setup({paired: false, settings, configs: async () => null, questions: {asked: () => [], answer: () => true}}, {...setupPage, ...env('room')});
  setup.setName('Morrow');
  await setup.saveYours();
  assert.equal(setup.state.problem, noRoom);
});

const body = 'TESTTESTTESTTEST', key = body + keyChecksum(body).toUpperCase(), grouped = key.replace(/(.{4})(?=.)/g, '$1 ');
/* Errors that quote the key, in each form in which the page has it. */
const quoting = [key, key.toLowerCase(), grouped, grouped.replaceAll(' ', '-')];
const holdsKey = words => words.replaceAll(/[^a-z0-9]/gi, '').toLowerCase().includes(body.toLowerCase());

test('the CD key never reaches the console or the page through an error, whatever the browser says', async t => {
  const lines = listen(t), shown = [];
  for (const words of quoting) for (const [make, left, sentence] of [
    ...cases.map(([name, left, sentence]) => [() => denied(name, 'Could not store ' + words), left, sentence]),
    [() => denied('QuotaExceededError', words), 'fine', noRoom],
    [() => denied('DataCloneError', words), 'fine', null], [() => Error(words), 'fine', null], [() => TypeError(words), 'fine', null], [() => words, 'fine', null],
  ]) {
    const answers = env(left);
    const player = new PlayerKey({...answers, PlayerKeyStore: class { load = async () => ''; forget = async () => {}; save = async () => { throw make(); }; }});
    await player.load();
    const error = await player.replace(grouped).then(() => assert.fail('stored'), thrown => thrown);
    assert.equal(error.message, sentence ?? 'This browser couldn’t store the key.');
    assert.equal(error.cause, undefined);
    assert.equal(player.state.lastFour, '');
    shown.push(error.message, String(error.stack));

    const setup = new Setup({paired: false, settings: {}, configs: async () => null, questions: {asked: () => [], answer: () => true}}, {
      ...setupPage, ...answers, PlayerKeyStore: class { load = async () => ''; save = async () => { throw make(); }; },
    });
    setup.setKey(grouped);
    await setup.saveKey();
    assert.equal(setup.state.keyProblem, sentence ?? 'This browser could not store the key. Enter it in the game instead.');
    shown.push(setup.state.keyProblem);
  }
  assert(quoting.every(holdsKey), 'the search finds a key');
  assert(lines.length > 0 && lines.every(line => /^\[storage\] \w+$/.test(line)), lines.join('\n'));
  assert(![...lines, ...shown].some(holdsKey), 'the key was told');
});

test('an old CD key is said to be there only when there is one', async t => {
  listen(t);
  const player = new PlayerKey({...env('room'), PlayerKeyStore: class { load = async () => key; save = async () => { throw denied(); }; }});
  await player.load();
  await assert.rejects(player.replace(key), {message: noRoom + ' Your old key is still there.'});
  assert.deepEqual(player.state, {lastFour: key.slice(-4)});
});

test('no screen shows an error’s own message without the helper', () => {
  const allowed = {
    // The form's own checks, the report's own sentences, and the game's answer about its options.
    'report-form.tsx': 1, 'problem-report.tsx': 1, 'settings-advanced.tsx': 1,
  };
  const folder = new URL('components/', sources);
  for (const name of readdirSync(folder).filter(name => name.endsWith('.tsx')))
    assert.equal(readFileSync(new URL(name, folder), 'utf8').match(/\berror\.message\b/g)?.length ?? 0, allowed[name] ?? 0, name);
  for (const [name, call] of [['settings.tsx', 'savingWords(error, "Couldn’t save this setting.")'], ['name-field.tsx', 'savingWords(error, "Couldn’t save your name.")'],
    ['settings-privacy.tsx', 'savingWords(error, failed)'], ['key-sheet.tsx', 'wordsOf(error, '], ['settings-cod2x.tsx', 'wordsOf(error, ']])
    assert(readFileSync(new URL(name, folder), 'utf8').includes(call), name);
});
