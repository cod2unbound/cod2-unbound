// export-begin: codx
// CoD2x registers its raw mouse as off. The page turns it on at a start, unless the loadout says otherwise.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const load = name => readFileSync(new URL('../../src/web/' + name, import.meta.url), 'utf8');
const shell = load('shell.html');
const missing = () => Object.assign(Error('Not there.'), {name:'NotFoundError'});

function folder(name = '') {
  const children = new Map();
  const found = (child, kind, create, make) => {
    if (!children.has(child) && create) children.set(child, make(child));
    if (children.get(child)?.kind !== kind) throw missing();
    return children.get(child);
  };
  return {kind:'directory', name, children,
    getDirectoryHandle:async (child, {create} = {}) => found(child, 'directory', create, folder),
    getFileHandle:async (child, {create} = {}) => found(child, 'file', create, file),
    async *entries() { yield* children; }, async *values() { yield* children.values(); }};
}
function file(name) {
  const handle = {kind:'file', name, data:new Uint8Array(), writes:0, full:false,
    getFile:async () => new Blob([handle.data]),
    async createWritable() {
      let next = new Uint8Array();
      return {abort:async () => {}, close:async () => { handle.data = next; ++handle.writes; },
        async write(data) {
          if (handle.full) throw Object.assign(Error('Full.'), {name:'QuotaExceededError'});
          next = new Uint8Array(await new Blob([data]).arrayBuffer());
        }};
    }};
  return handle;
}

const latin = text => Uint8Array.from(text, letter => letter.charCodeAt(0));
const textOf = handle => String.fromCharCode(...handle.data);
async function home(profiles = {}, {active = Object.keys(profiles)[0], seen = true} = {}) {
  const root = folder(), configs = {};
  for (const [name, config] of Object.entries(profiles)) {
    const players = await (await root.getDirectoryHandle('main', {create:true})).getDirectoryHandle('players', {create:true});
    configs[name] = await (await players.getDirectoryHandle(name, {create:true})).getFileHandle('config_mp.cfg', {create:true});
    configs[name].data = latin(config);
    if (name === active) (await players.getFileHandle('active.txt', {create:true})).data = latin('"' + name + '"\n');
  }
  // Repaired before, so what a loadout says is the player's word.
  if (seen) await root.getFileHandle('.raw-mouse', {create:true});
  return {root, configs};
}

const block = shell.slice(shell.indexOf('async function startWithRawMouse()'), shell.indexOf('function setupHome()')) +
  shell.slice(shell.indexOf('async function startGame()'), shell.indexOf('async function afterRuntime()'));
async function start(opfsHome, {cod2x = true, imported = '', args = []} = {}) {
  const calls = [], warned = [];
  const Cod2Fs = runInNewContext(load('cod2_fs.js') + '\nCod2Fs', {navigator:{}, crypto, atob, TextEncoder, TextDecoder, Uint8Array, Blob});
  await runInNewContext(block + '\nstartGame()', {
    started:false, transport:{}, Cod2Fs, opfsHome, gameLaunch:{args, commit() {}},
    GameConfig:{pending:() => imported ? {script:imported} : null, firstRun:{}}, document:{getElementById:() => ({})},
    canvas:{style:{}}, showLoading() {}, showBar() {}, setMsg() {}, requestAnimationFrame:run => run(), console:{warn:text => warned.push(text)},
    hasActiveProfile:async () => true, placeCod2xFiles:async () => {}, watchDisplayRate() {}, watchCanvasSize() {},
    playerKeys:{load:async () => null}, startupError:error => { throw error; }, GAME_ARGS:[], FS:{chdir() {}}, FS_BASEPATH:'/cod2',
    Module:{callMain:words => calls.push([...words]), ...cod2x && {_cod2_set_local_identity() {}}},
  });
  assert.equal(calls.length, 1, 'the game starts');
  const words = calls[0], values = words.flatMap((word, index) => word === 'm_rinput' ? [words[index + 1]] : []);
  return {values, warned, words};
}

test('CoD2x starts with the raw mouse on unless the loadout says otherwise', async () => {
  for (const [config, value] of [
    ['', '1'], ['seta sensitivity "5"\n', '1'],
    ['seta in_rawmouse "1"\n', '1'], ['seta in_rawmouse "0"\n', '0'], ['SETA IN_RAWMOUSE 0\r\n', '0'],
    ['seta in_rawmouse "0"\nseta in_rawmouse "1"\n', '1'], ['// seta in_rawmouse "0"\n', '1'],
    ['seta m_rinput "0"\n', null], ['seta m_rinput "1"\n', null], ['seta m_rinput "2"\n', null],
    ['set M_RInput 0\n', null], ['seta in_rawmouse "1"\nseta m_rinput "0"\n', null], ['seta name "x"; seta m_rinput 0\n', null],
    ['// seta m_rinput "0"\n', '1'], ['seta m_rinput_hz "0"\n', '1'], ['bind M "seta m_rinput 0"\n', '1'],
    ['bind M "say x; seta in_rawmouse 0; seta m_rinput 0"\n', '1'],
  ]) {
    const {root, configs} = await home({Main:config});
    assert.deepEqual((await start(root)).values, value === null ? [] : [value], config);
    assert.equal(textOf(configs.Main), config, 'the page leaves the loadout to the game');
  }
});

test('the first start of all, and one without storage, have the raw mouse on', async () => {
  assert.deepEqual((await start(folder())).values, ['1']);
  assert.deepEqual((await start(null)).values, ['1']);
});

test('only the loadout in use counts, and an imported config before it', async () => {
  const profiles = {Main:'seta in_rawmouse "1"\n', Other:'seta in_rawmouse "0"\n'};
  assert.deepEqual((await start((await home(profiles)).root)).values, ['1']);
  assert.deepEqual((await start((await home(profiles, {active:'Other'})).root)).values, ['0']);
  assert.deepEqual((await start((await home(profiles)).root, {imported:'seta in_rawmouse "0"\n'})).values, ['0']);
  assert.deepEqual((await start((await home(profiles)).root, {imported:'seta m_rinput "0"\n'})).values, []);
  assert.deepEqual((await start((await home({Main:'seta m_rinput "0"\n'})).root, {imported:'seta in_rawmouse "1"\n'})).values, []);
});

test('the original game gets nothing, and an extra launch option has the last word', async () => {
  assert.deepEqual((await start((await home({Main:''})).root, {cod2x:false})).values, []);
  assert.deepEqual((await start((await home({Main:''})).root, {args:['+set', 'm_rinput', '"0"']})).values, ['1', '"0"']);
});

test('a loadout that cannot be read stops no game', async () => {
  const {root, configs} = await home({Main:''});
  configs.Main.getFile = async () => { throw Error('gone'); };
  const {values, warned} = await start(root);
  assert.deepEqual([values, warned.length], [[], 1]);
});

test('what the game itself saved before the page turned the raw mouse on is put right, once', async () => {
  const played = 'unbindall\nseta name "J\xfcrgen"\nseta in_rawmouse "1"\nseta m_rinput "0"\nseta m_rinput_hz "0"\n';
  const kept = {
    Off:'seta in_rawmouse "0"\nseta m_rinput "0"\n', Two:'seta in_rawmouse "1"\nseta m_rinput "2"\n',
    Windows:'seta m_rinput "0"\n', Fresh:'seta sensitivity "4"\n',
  };
  const {root, configs} = await home({Main:played, Other:played, ...kept}, {seen:false});
  assert.deepEqual((await start(root)).values, [], 'the loadout says 1 now');
  const right = played.replace('m_rinput "0"', 'm_rinput "1"');
  assert.deepEqual([textOf(configs.Main), textOf(configs.Other)], [right, right]);
  for (const [name, config] of Object.entries(kept)) assert.deepEqual([textOf(configs[name]), configs[name].writes], [config, 0], name);
  // From here on a 0 is the player's.
  configs.Main.data = latin(played);
  assert.deepEqual((await start(root)).values, []);
  assert.equal(textOf(configs.Main), played);
});

test('a 0 that an import or the player wrote in Configs stays, as History tells', async () => {
  const off = 'seta in_rawmouse "1"\nseta m_rinput "0"\n', on = 'seta in_rawmouse "1"\nseta m_rinput "1"\n', bare = 'seta sensitivity "4"\n';
  for (const [stays, ...entries] of [
    [true, ['import', off, off]], [true, ['import', bare, off]], [true, ['you', on, off]], [true, ['gameSession', off, off], ['you', bare, off]],
    [false, ['gameSession', bare, off]], [false, ['you', off, off]], [false, ['import', bare, on], ['gameSession', on, off]],
    [false, ['import', off, off.replace('"1"', '"0"')]], [false, ['you', bare, bare]], [false, null], [true, null, ['import', bare, off]],
  ]) {
    const {root, configs} = await home({Main:off}, {seen:false});
    const profile = await (await (await root.getDirectoryHandle('main')).getDirectoryHandle('players')).getDirectoryHandle('Main');
    const history = await profile.getDirectoryHandle('history', {create:true});
    for (const [index, entry] of entries.entries()) (await history.getFileHandle(index + '.json', {create:true})).data =
      latin(entry ? JSON.stringify({source:entry[0], beforeData:btoa(entry[1]), data:btoa(entry[2])}) : '{"source":');
    const {warned} = await start(root);
    assert.equal(textOf(configs.Main), stays ? off : on, JSON.stringify(entries));
    assert.deepEqual(warned, []);
  }
});

test('a player who starts fresh is never put right later', async () => {
  const {root, configs} = await home({}, {seen:false});
  assert.deepEqual((await start(root)).values, ['1']);
  const players = await (await root.getDirectoryHandle('main', {create:true})).getDirectoryHandle('players', {create:true});
  configs.Main = await (await players.getDirectoryHandle('Main', {create:true})).getFileHandle('config_mp.cfg', {create:true});
  configs.Main.data = latin('seta in_rawmouse "1"\nseta m_rinput "0"\n');
  await start(root);
  assert.equal(configs.Main.writes, 0);
});

test('the original game puts nothing right, and a full disk leaves it for the next start', async () => {
  const played = 'seta in_rawmouse "1"\nseta m_rinput "0"\n';
  const {root, configs} = await home({Main:played}, {seen:false});
  await start(root, {cod2x:false});
  assert.equal(textOf(configs.Main), played);
  configs.Main.full = true;
  const {warned} = await start(root);
  assert.deepEqual([textOf(configs.Main), warned.length], [played, 1]);
  configs.Main.full = false;
  await start(root);
  assert.equal(textOf(configs.Main), played.replace('"0"', '"1"'));
});
// export-end
