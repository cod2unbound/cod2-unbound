import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import vm from 'node:vm';
import {ConfigsMemory} from './configs_files.mjs';
import {core, resource, text} from './core_cases.mjs';
import {answering} from './setups_catalogue.mjs';

const lib = name => import(new URL('../../src/web/launcher/src/lib/' + name + '.ts', import.meta.url));
const {Configs} = await lib('configs');
const {Importer} = await lib('configs-import');
const {textFetcher} = await lib('configs-fetch');
const {findProfiles, handleFolder, listedFolder} = await lib('configs-folder');
const {applyWords, confirmWords, consequencesOf, reviewSummary} = await lib('configs-review');
const {ConfigCatalog} = await core('config-catalog');
const {ConfigImportError} = await core('import-review');
const {PrivateFolder} = await import('./configs_files.mjs');

const catalog = new ConfigCatalog(resource('ConfigCatalog'));
const words = bytes => new TextDecoder().decode(bytes);
const none = answering(null);
async function start({fetch = none.fetch, files = new ConfigsMemory()} = {}) {
  const configs = new Configs(files, 'cod2x');
  await configs.open(null);
  await configs.create('Main');
  return {files, configs, importer: new Importer(configs, catalog, textFetcher({fetch}), true)};
}
const configOf = (files, id) => words(files.entries.get(`main/players/${id}/config_mp.cfg`));
const row = (importer, title) => importer.state.review.items.find(item => item.title.startsWith(title));
const risky = `seta sensitivity "1.4"
connect 203.0.113.90:28960
exec practice.cfg
seta rcon_password "secret"
seta r_mode "1024x768"
bind MOUSE4 "+smoke"
`;

test('nothing is written before the review is applied', async () => {
  const {files, configs, importer} = await start();
  const before = new Map(files.entries);
  await importer.text(risky);
  const {review} = importer.state;
  assert.equal(review.phase, 'ready');
  assert.equal(review.name, 'Pasted config');
  assert.deepEqual(files.entries, before);
  importer.close();
  assert.deepEqual(files.entries, before);
  assert.equal(configs.state.loadouts.length, 1);

  await importer.text(risky);
  assert.equal(await importer.apply(), 'Pasted_config');
  assert.equal(importer.state.step, null);
  const saved = configOf(files, 'Pasted_config');
  assert.match(saved, /seta sensitivity "1\.4"/);
  assert.match(saved, /bind MOUSE4 "\+smoke"/);
  assert.doesNotMatch(saved, /connect|exec|rcon|r_mode/);
  assert.equal(configs.state.current.profile.displayName, 'Pasted config');
  assert.equal(configs.state.loadouts.find(({isActive}) => isActive).displayName, 'Main', 'the next game keeps its loadout');
  assert.equal(configs.state.history[0].source, 'import');
});

test('the review says what each line does and hides a password', async () => {
  const {importer} = await start();
  await importer.text(risky);
  const {items} = importer.state.review;
  assert.deepEqual(items.map(({section}) => section.kind), ['change', 'needsOk', 'never', 'never', 'device', 'change']);
  assert.equal(row(importer, 'Joins a server').selected, false);
  assert.equal(row(importer, 'Mouse 4').title, 'Mouse 4: ' + catalog.command('+smoke').title);
  assert(!JSON.stringify(items).includes('secret'));
  assert.equal(reviewSummary(items), '3 changes, grouped by what they do. 2 lines are never imported.');
  assert.equal(applyWords(items, false), 'Apply 2 Changes');
  assert.equal(confirmWords(items, false, {name: 'New', isNew: true}), null, 'safe lines need no question');

  importer.setMode('everything');
  const all = importer.state.review;
  assert.equal(applyWords(all.items, true), 'Import All 3, Including 1 Risky');
  assert.deepEqual(consequencesOf(all.items), ['Joins a server you didn’t choose']);
  assert.match(confirmWords(all.items, true, {name: 'New', isNew: true}).title, /including 1 that needs your OK/);
  importer.toggle(row(importer, 'Joins a server').id);
  assert.equal(importer.state.review.mode, 'review');
  assert.equal(applyWords(importer.state.review.items, false), 'Apply 2 Changes', 'the other lines stay ticked');
});

test('into a loadout: locks hold, and Undo brings the old version back', async () => {
  const {files, configs, importer} = await start();
  await configs.edit('Changed', ({document, metadata}) => ({document: document.setSetting('sensitivity', '2.6').setSetting('r_gamma', '1.4'), metadata: {...metadata, locks: ['r_gamma']}}));
  const before = configOf(files, 'Main');
  await importer.text('seta sensitivity "1.4"\nseta r_gamma "1.5"\nseta snaps "30"\n');
  await importer.into('Main');
  assert.deepEqual(importer.state.review.into, {id: 'Main', name: 'Main'});
  assert.match(row(importer, 'Mouse speed').detail, /2\.6.* → .*1\.4/);
  const kept = importer.state.review.items.find(({section}) => section.kind === 'protected');
  assert.match(kept.title, /stays/);
  assert.equal(kept.selectable, false);
  assert.equal(await importer.apply(), 'Main');
  assert.match(configOf(files, 'Main'), /sensitivity "1\.4"/);
  assert.doesNotMatch(configOf(files, 'Main'), /r_gamma "1\.5"/);
  assert.equal(configs.state.notice.undo, true);
  await configs.undo();
  assert.equal(configOf(files, 'Main'), before);
});

test('a failed import keeps the review open and says why', async () => {
  const {files, configs, importer} = await start();
  await importer.text('seta snaps "30"\n');
  files.gameIsRunning = true;
  assert.equal(await importer.apply(), null);
  assert.equal(importer.state.review.phase, 'ready');
  assert.match(importer.state.review.problem, /Close the game, then import/);
  assert.equal(configs.state.failure, null, 'the page behind it has nothing to say');
  files.gameIsRunning = false;
  // Another tab took the folder name meanwhile.
  await new Configs(files, 'cod2x').create('Pasted config');
  assert.equal(await importer.apply(), 'Pasted_config_2');
});

test('files: a CD key is never opened, and other kinds say what is wrong', async () => {
  const {importer} = await start();
  const key = {name: 'cdkey.cfg', size: 20, arrayBuffer() { throw Error('it was read'); }};
  await importer.file(key);
  assert.equal(importer.state.review.phase, 'failed');
  assert.match(importer.state.review.problem, /CD key/);
  await importer.file(new File(['<!DOCTYPE html><p>'], 'page.cfg'));
  assert.match(importer.state.review.problem, /isn’t config text/);
  await importer.file(new File([new Uint8Array(70_000)], 'big.cfg'));
  assert.match(importer.state.review.problem, /65,535/);
  await importer.file(new File(['seta snaps "30"'], 'Scrim.cfg'));
  assert.equal(importer.state.review.name, 'Scrim');
  assert.equal(importer.state.review.from.detail, 'Scrim.cfg');
  await importer.text('   ');
  assert.equal(importer.state.review.phase, 'failed');
});

test('a link is asked for without cookies or redirects, and only after the player says so', async () => {
  const files = new Map([['https://configs.example/a/scrim.cfg', text('seta snaps "30"\nexec more.cfg\nexec ../out.cfg\n')], ['https://configs.example/a/more.cfg', text('seta rate "25000"\n')]]);
  const {asked, fetch} = answering(files);
  const {importer} = await start({fetch});
  importer.askLink();
  for (const bad of ['http://configs.example/a.cfg', 'https://user:word@configs.example/a.cfg', 'http://127.0.0.1/a.cfg', 'javascript:alert(1)', 'scrim']) {
    importer.typeLink(bad);
    await importer.openLink();
    assert.equal(importer.state.link.problem.kind, 'refused', bad);
  }
  assert.equal(asked.length, 0);
  importer.typeLink('https://configs.example/a/scrim.cfg');
  await importer.openLink();
  assert.equal(importer.state.step, 'review');
  assert.equal(importer.state.review.name, 'scrim');
  assert.deepEqual(asked.map(({url}) => url), [...files.keys()]);
  for (const {credentials, redirect, referrerPolicy} of asked) assert.deepEqual([credentials, redirect, referrerPolicy], ['omit', 'error', 'no-referrer']);
});

test('a server that keeps other pages out leaves a way by hand', async () => {
  const {importer} = await start();
  importer.askLink();
  importer.typeLink('https://configs.example/scrim.cfg');
  await importer.openLink();
  assert.deepEqual(importer.state.link.problem, {kind: 'shut', text: 'configs.example doesn’t let other web pages read its files.'});
  assert.equal(importer.state.step, 'link');
  const other = await start({fetch: answering(new Map()).fetch});
  other.importer.askLink();
  other.importer.typeLink('https://configs.example/scrim.cfg');
  await other.importer.openLink();
  assert.equal(other.importer.state.link.problem.kind, 'failed');
  assert.match(other.importer.state.link.problem.text, /error 404/);
});

test('an answer that comes after the sheet is closed is dropped', async () => {
  let answer;
  const {importer} = await start({fetch: () => new Promise(resolve => { answer = resolve; })});
  importer.askLink();
  importer.typeLink('https://configs.example/scrim.cfg');
  const opening = importer.openLink();
  importer.close();
  answer(new Response('seta snaps "30"'));
  await opening;
  assert.equal(importer.state.step, null);
});

test('a reply that is too long is stopped on the way', async () => {
  let sent = 0;
  const endless = new ReadableStream({pull(control) { sent++; control.enqueue(new Uint8Array(40_000)); }});
  const fetcher = textFetcher({fetch: async () => new Response(endless)});
  await assert.rejects(fetcher({url: 'https://configs.example/a', maximumBytes: 65_535, allows: () => true}), error => error instanceof ConfigImportError && error.failure === 'tooLarge');
  assert(sent < 5);
  await assert.rejects(fetcher({url: 'https://configs.example/a', maximumBytes: 1, allows: () => false}), {failure: 'outsideRoot'});
});

async function install(files) {
  const root = new PrivateFolder('Call of Duty 2');
  for (const [path, content] of Object.entries(files)) {
    const parts = path.split('/');
    let folder = root;
    for (const part of parts.slice(0, -1)) folder = await folder.getDirectoryHandle(part, {create: true});
    (await folder.getFileHandle(parts.at(-1), {create: true})).data = text(content);
  }
  return root;
}
const profiles = {
  'main/players/active.txt': 'morrow\n', 'main/players/morrow/config_mp.cfg': 'seta snaps "30"\nseta snaps "20"\nbind W "+forward"\nexec more.cfg\n',
  'main/players/morrow/more.cfg': 'seta rate "25000"\n', 'main/players/morrow/cdkey.txt': 'never', 'main/players/morrow/backup/config_mp.cfg': 'seta snaps "20"\n',
  'main/players/league/config_mp.cfg': 'seta snaps "30"\nseta rate "5000"\n', 'main/iw_00.iwd': 'x', 'main/players/morrow/config.cfg': 'single-player',
};

test('a folder shows its profiles: the one in use first, copies last', async () => {
  const look = await findProfiles(handleFolder(await install(profiles)));
  assert.equal(look.folder, 'Call of Duty 2');
  assert.deepEqual(look.profiles.map(({name, inUse, backup, settings, binds}) => [name, inUse, backup, settings, binds]), [
    ['morrow', true, false, 1, 1], ['league', false, false, 2, 0], ['morrow', true, true, 1, 0],
  ]);
  const {importer} = await start();
  const [morrow] = look.profiles;
  await importer.profile(morrow.name, morrow.file, morrow.read);
  assert.equal(importer.state.review.name, 'morrow');
  assert(importer.state.review.items.some(({exact}) => exact.includes('rate')), 'a file it runs from its own folder is reviewed too');
});

test('the players folder and a single profile work as well, by either way to choose', async () => {
  const root = await install(profiles);
  const players = await (await root.getDirectoryHandle('main')).getDirectoryHandle('players');
  assert.equal((await findProfiles(handleFolder(players))).profiles[0].name, 'morrow');
  assert.deepEqual((await findProfiles(handleFolder(await players.getDirectoryHandle('league')))).profiles.map(({name}) => name), ['league']);
  assert.deepEqual((await findProfiles(handleFolder(await install({'song.mp3': 'x'})))).profiles, []);
  const listed = Object.entries(profiles).map(([path, content]) => Object.defineProperty(new File([content], path.split('/').at(-1)), 'webkitRelativePath', {value: `Call of Duty 2/${path}`}));
  assert.deepEqual((await findProfiles(listedFolder(listed))).profiles.map(({name, backup}) => [name, backup]), [['morrow', false], ['league', false], ['morrow', true]]);
  assert.equal(listedFolder([]), null);
});

test('a new loadout starts with the picture of the first run, from one list', async () => {
  const page = vm.createContext({localStorage: {}});
  const source = readFileSync(new URL('../../src/web/game_config.js', import.meta.url), 'utf8');
  const {firstRun} = vm.runInContext(source + ';GameConfig', page);
  assert.deepEqual(Object.keys(firstRun), ['r_fullscreen', 'r_mode', 'r_picmip_manual', 'r_picmip', 'r_picmip_bump', 'r_picmip_spec']);
  const shell = readFileSync(new URL('../../src/web/game_start.js', import.meta.url), 'utf8');
  assert.match(shell, /Object\.entries\(GameConfig\.firstRun\)/);
  const files = new ConfigsMemory();
  const configs = new Configs(files, 'cod2x', firstRun);
  await configs.open(null);
  await configs.create('Main');
  for (const [name, value] of Object.entries(firstRun)) assert.equal(configs.state.current.document.effectiveSetting(name), value);
  await configs.edit('Changed', ({document}) => ({document: document.setSetting('r_picmip', '2')}));
  await configs.create('Second', 'Main');
  assert.equal(configs.state.current.document.effectiveSetting('r_picmip'), '2', 'a copy keeps its own');
});
