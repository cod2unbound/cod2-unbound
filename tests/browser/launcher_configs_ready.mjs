import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';
import {browser} from './configs_files.mjs';
import {core, resource, text} from './core_cases.mjs';

const web = name => readFileSync(new URL('../../src/web/' + name, import.meta.url), 'utf8');
const lib = name => import(new URL('../../src/web/launcher/src/lib/' + name + '.ts', import.meta.url));
const {ReadyCheck} = await lib('configs-ready');
const {JoinChoices, settleJoin} = await lib('join-choice');
const {ProfileFiles} = await lib('configs-files');
const {Configs} = await lib('configs');
const {loadoutChoices} = await lib('loadouts');
const {ConfigCatalog} = await core('config-catalog');
const {ConfigDocument} = await core('config-document');
const {ConfigRules} = await core('config-rules');
const {ConfigProfileStore} = await core('profile-store');
const {chainFileName} = await core('chains');

const catalog = new ConfigCatalog(resource('ConfigCatalog'));
const data = {catalog, rules: new ConfigRules(resource('ConfigRulesets'))};
const {Cod2Fs} = (() => {
  const window = {};
  runInNewContext(web('cod2_fs.js'), {window, crypto, TextEncoder, TextDecoder, Uint8Array, atob, DOMException, navigator: {}, document: {currentScript: {src: 'cod2_fs.js'}}});
  return window;
})();

const config = fps => `bind w "+forward"\nseta com_maxfps "${fps}"\nseta rate "25000"\nseta snaps "30"\nseta cl_maxpackets "100"\nseta m_filter "0"\nseta cl_mouseAccel "0"\nseta r_picmip "0"\nseta r_picmip_manual "1"\n`;
const competitive = {g_competitive: '1', fs_game: '', mod: '0', protocol: '120', shortversion: '1.4.6.8', sv_hostname: 'Sunday Rifles'};
const address = '203.0.113.41:28960';

async function player(loadouts) {
  const page = browser();
  page.env.Cod2Fs.settleConnection = Cod2Fs.settleConnection;
  page.env.Cod2Fs.settleWatched = Cod2Fs.settleWatched;
  const files = new ProfileFiles(page.env);
  const configs = new Configs(files, 'cod2x');
  await configs.open(null, catalog);
  for (const [name, content] of Object.entries(loadouts)) {
    await configs.create(name);
    await configs.edit('Filled', () => ({document: new ConfigDocument(text(content), 'cod2x')}));
    assert.equal(configs.state.failure, null);
  }
  const store = new ConfigProfileStore(files, 'cod2x', {gameIsRunning: () => false});
  await store.select(Object.keys(loadouts)[0], (await store.selection()).bytes);
  let choice = null;
  let now = 1_000_000;
  const check = new ReadyCheck(files, data, next => { choice = next; }, () => now);
  const target = (fields = competitive, more = {}) => ({address, name: 'Sunday Rifles', dialect: 'cod2x', claims: {fields, conflicts: [], observedAt: now}, ...more});
  const home = await page.env.Cod2Fs.opfsHomeDir(true);
  const main = await home.getDirectoryHandle('main');
  const players = await main.getDirectoryHandle('players');
  const read = async (folder, name) => (await (await folder.getFileHandle(name)).getFile()).text();
  return {
    page, files, store, check, target, home, main, players, read,
    choice: () => choice, later: ms => { now += ms; },
    active: () => read(players, 'active.txt'),
    names: () => [...players.children.keys()].filter(name => name !== 'active.txt').sort(),
  };
}

test('a loadout that breaks a rule is told so, and one that fits is offered', async () => {
  const {check, target, choice} = await player({Main: config(333), Scrim: config(250)});
  await check.look(target());
  const {finding, fitting, own} = check.state;
  assert.equal(own.name, 'Main');
  assert.equal(finding.title, 'Your Main loadout needs one change here');
  assert.deepEqual(finding.lines, ['Its frame rate cap is 333. This server allows 125 to 250.']);
  assert.equal(finding.fixes, 'Frame rate cap 250');
  assert.equal(fitting.name, 'Scrim');
  assert.equal(choice().label, 'Join Anyway');
  assert.equal(choice().begin, null);
});

test('a loadout that fits is ready, and the button keeps its word', async () => {
  const {check, target, choice} = await player({Scrim: config(250)});
  await check.look(target());
  assert.equal(check.state.finding.kind, 'ready');
  // The game saves what a server sets, so nothing here may promise that the loadout stays as it is.
  assert.equal(check.state.finding.note, 'This server sets some of your settings when you join. Some of them can stay that way after you leave.');
  assert.equal(choice().label, null);
});

test('silence, an old answer and replies that disagree are never called ready', async () => {
  const {check, target, later} = await player({Scrim: config(250)});
  await check.look(target({sv_hostname: 'Old Guard', protocol: '120', shortversion: '1.4.6.8'}));
  assert.equal(check.state.finding.title, 'Rules unknown');
  assert.equal(check.state.finding.again, true);
  const claims = {fields: competitive, conflicts: ['g_competitive'], observedAt: 1_000_000};
  await check.look(target(competitive, {claims}));
  assert.equal(check.state.finding.kind, 'unknown');
  const old = target();
  later(60_001);
  await check.look(old);
  assert.equal(check.state.finding.title, 'Not checked');
});

test('a fix plays with a copy, and the loadout and the choice come back', async () => {
  const {check, target, choice, active, names, read, players, home, files, page} = await player({Main: config(333)});
  const before = await read(await players.getDirectoryHandle('Main'), 'config_mp.cfg');
  await check.look(target());
  await check.fix();
  assert.equal(check.state.fixed, 'Frame rate cap 250');
  assert.equal(choice().label, null);
  const {id, settings} = await choice().begin();
  assert.deepEqual(settings, ['com_maxfps']);
  const copy = await active();
  assert.match(copy, /^csconn[0-9a-f]{32}$/);
  assert.match(await read(await players.getDirectoryHandle(copy), 'config_mp.cfg'), /seta com_maxfps "250"/);
  assert.equal(await read(await players.getDirectoryHandle('Main'), 'config_mp.cfg'), before);

  // Every list shows the player's own loadout as the one in use.
  const list = await new ConfigProfileStore(files, 'cod2x', {gameIsRunning: () => false}).list();
  assert.deepEqual(list.map(({id: name, isActive}) => [name, isActive]), [['Main', true]]);
  assert.deepEqual((await loadoutChoices(page.env)).map(({id: name, inUse}) => [name, inUse]), [['Main', true]]);

  assert.equal(await Cod2Fs.settleConnection(home, id), true);
  assert.equal(await active(), copy);
  assert.equal(await Cod2Fs.settleConnection(home, 'another'), false);
  assert.equal(await active(), 'Main');
  assert.deepEqual(names(), ['Main']);
  assert.equal(await Cod2Fs.settleConnection(home, id), false);
});

test('another loadout for one server is used as it is', async () => {
  const {check, target, choice, active, home, names} = await player({Main: config(333), Scrim: config(250)});
  await check.look(target());
  await check.use('Scrim');
  assert.equal(choice().label, 'Join with Scrim');
  await choice().begin();
  assert.equal(await active(), 'Scrim');
  assert.deepEqual(names(), ['.studio-connection.json', 'Main', 'Scrim']);
  await Cod2Fs.settleConnection(home);
  assert.equal(await active(), 'Main');
  assert.deepEqual(names(), ['Main', 'Scrim']);
});

test('undo and another server both end the choice', async () => {
  const {check, target, choice} = await player({Main: config(333), Scrim: config(250)});
  await check.look(target());
  await check.fix();
  assert.equal(typeof choice().begin, 'function');
  await check.undo();
  assert.equal(check.state.fixed, null);
  assert.equal(choice().begin, null);
  await check.fix();
  assert.equal(typeof choice().begin, 'function');
  await check.look(target(competitive, {address: '203.0.113.42:28960'}));
  assert.equal(check.state.fixed, null);
  assert.equal(choice().begin, null);
  await check.look(null);
  assert.equal(choice(), null);
});

test('a loadout chosen in the game stays, and one that is gone is not put back', async () => {
  const one = await player({Main: config(333), Scrim: config(250)});
  await one.check.look(one.target());
  await one.check.fix();
  await one.choice().begin();
  await one.files.write('main/players/active.txt', text('Scrim'));
  await Cod2Fs.settleConnection(one.home);
  assert.equal(await one.active(), 'Scrim');
  assert.deepEqual(one.names(), ['Main', 'Scrim']);

  const two = await player({Main: config(333)});
  await two.check.look(two.target());
  await two.check.fix();
  await two.choice().begin();
  await two.players.removeEntry('Main', {recursive: true});
  await Cod2Fs.settleConnection(two.home);
  await assert.rejects(two.active(), {name: 'NotFoundError'});
  assert.deepEqual(two.names(), []);
});

test('a damaged record is cleared and touches no loadout', async () => {
  const {files, home, active, names} = await player({Main: config(333)});
  for (const record of ['{', '{"id":"a","before":"!","applied":"Main","copy":"Main"}', '{"id":"a","before":"TWFpbg==","applied":"x","copy":"../Main"}']) {
    await files.write('main/players/.studio-connection.json', text(record));
    await Cod2Fs.settleConnection(home);
    assert.equal(await active(), 'Main', record);
    assert.deepEqual(names(), ['Main'], record);
  }
});

test('the game runs the file with the advanced binds of the loadout in use', async () => {
  const {files, home} = await player({Main: config(250)});
  assert.equal(await Cod2Fs.advancedBinds(home), null);
  await files.write('main/' + chainFileName('Main'), text('set x "say hi"\n'));
  assert.equal(await Cod2Fs.advancedBinds(home), chainFileName('Main'));
  const calls = [];
  await runInNewContext(web('game_start.js') + '\nGameStart.startGame(globalThis)', {
    Cod2Fs, profile:{home}, installFiles:[], hasActiveProfile:async()=>true, playerKeys:{load:async()=>null},
    document:{getElementById:()=>({})}, canvas:{style:{}}, showBar(){}, showLoading(){}, setMsg(){}, requestAnimationFrame:cb=>cb(),
    transport:{}, watchDisplayRate(){}, watchCanvasSize(){}, FS:{chdir(){}}, GAME_ARGS:[],
    Module:{callMain:args=>calls.push([...args])}, startupError:error=>{throw error;},
  });
  assert.deepEqual(calls, [['+set','com_introPlayed','1','+exec',chainFileName('Main')]]);
});

test('a start waits for its choice, drops extra options it decides and says why it failed', async () => {
  const launched = [];
  const {page} = await player({Main: config(333)});
  const env = {...page.env, GameLaunch: {launch: (...all) => launched.push(all), launchOptions: extra => extra.split('\n').filter(Boolean).map(line => line.split(' '))}};
  const choices = new JoinChoices(env);
  const options = {extraOptions: 'com_maxfps 333\ncg_fov 80'};
  const start = to => new Promise(done => {
    choices.launch(to, options, 'cod2x', null, undefined, undefined, {started: () => done('started'), failed: done});
  });
  assert.equal(await start(address), 'started');
  assert.equal(launched.pop()[1].extraOptions, options.extraOptions);
  choices.set({address, label: null, begin: async () => ({id: 'ticket', settings: ['com_maxFPS']})});
  await start(address);
  const [to, given, , , , , , id] = launched.pop();
  assert.deepEqual([to, given.extraOptions, id], [address, 'cg_fov 80', 'ticket']);
  await start('203.0.113.42:28960');
  assert.equal(launched.pop()[7], undefined);
  choices.set({address, label: null, begin: async () => { throw Error('Gone.'); }});
  assert.equal(await start(address), 'Gone.');
  assert.equal(launched.length, 0);
  assert.equal(choices.starting, false);
});

test('while a game runs its choice is left alone', async () => {
  const {check, target, choice, active, page} = await player({Main: config(333)});
  await check.look(target());
  await check.fix();
  await choice().begin();
  const stop = await page.play();
  await settleJoin(page.env);
  assert.match(await active(), /^csconn/);
  await stop();
  await settleJoin(page.env);
  assert.equal(await active(), 'Main');
});
