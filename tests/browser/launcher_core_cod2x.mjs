import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';
import {fillDisk, Locks, PrivateFolder, refuseFiles} from './configs_files.mjs';
import {base64, bytes, cases, core, fixture, leaveOut, repository} from './core_cases.mjs';

// CoD2x's own menus and icons: found in a release or a Windows game folder, kept once, and put where the game looks.
const {archiveFromDll, cod2xArchiveSha256, cod2xRelease, dllFromRelease} = await core('cod2x-files');
const {zipFile} = await core('zip');
const lib = await import(new URL('src/web/launcher/src/lib/cod2x-files.ts', repository));
const source = readFileSync(new URL('src/web/cod2_fs.js', repository), 'utf8');

const {cod2x} = fixture('extras');
leaveOut('extras', Object.keys(JSON.parse(readFileSync(new URL('tests/launcher/fixtures/core-parity/extras.json', repository), 'utf8')))
  .filter(name => name !== 'cod2x' && name !== 'swiftRevision'), 'run by the other files');
cases('extras', 'cod2x', row => assert.equal(base64(archiveFromDll(bytes(row.dll))) ?? null, row.archive), row => row.dll.length + ' letters');
const {dll, archive} = cod2x.find(row => row.archive);
const sha256 = data => createHash('sha256').update(data).digest('hex');
const pack = entries => zipFile(Object.entries(entries).map(([name, data]) => ({name, data, modified: new Date()})));

test('the pinned release is the desktop’s', () => {
  const swift = readFileSync(new URL('launcher/Core.swift', repository), 'utf8');
  const pinned = name => new RegExp(`static let ${name} = "?([^"\\s]+)`).exec(swift)[1];
  assert.deepEqual(cod2xRelease, {version: pinned('version'), bytes: Number(pinned('releaseSize').replaceAll('_', '')), sha256: pinned('releaseSHA256')});
  assert.equal(cod2xArchiveSha256, pinned('archiveSHA256'));
});

test('damaged programs and lists hold no archive', () => {
  const good = bytes(dll);
  for (let end = 0; end < good.length; end++) assert.equal(archiveFromDll(good.subarray(0, end)), null);
  // Whatever one byte becomes, the answer is an archive or none, never an exception.
  for (let at = 0; at < good.length; at++) for (const value of [0, 255]) {
    const changed = good.slice();
    changed[at] = value;
    assert.doesNotThrow(() => archiveFromDll(changed));
  }
  const shifted = new Uint8Array(good.length + 5);
  shifted.set(good, 5);
  assert.equal(base64(archiveFromDll(shifted.subarray(5))), archive);
});

test('names count up to a NUL, in any letters and with either slash', async () => {
  const program = bytes(cod2x[0].dll), one = new Uint8Array(1);
  const found = async (...names) => archiveFromDll(new Uint8Array([...program, ...await pack(Object.fromEntries(names.map(name => [name, one])))])) !== null;
  assert.equal(await found('UI_MP\\Main.menu\0x', 'materials/radar_player_arrow\0'), true);
  assert.equal(await found('ui_mp/main.menu', 'materials/radar_player_arrow2'), false);
  assert.equal(await found('ui_mp/main.menu'), false);
});

test('the release gives its mss32.dll and not the game’s own', async () => {
  const release = await pack({'read me.txt': new Uint8Array(3), 'CoD2x/MSS32.dll': bytes(dll), 'mss32_original.dll': new Uint8Array(9)});
  assert.equal(base64(await dllFromRelease(new Blob([release]))), dll);
  assert.equal(await dllFromRelease(new Blob([await pack({'mss32_original.dll': new Uint8Array(9)})])), null);
  assert.equal(await dllFromRelease(new Blob([await pack({'mss32.dll': bytes(dll), 'b/mss32.dll': bytes(dll)})])), null);
  assert.equal(await dllFromRelease(new Blob(['x'])), null);
});

function page() {
  const root = new PrivateFolder(''), locks = new Locks();
  const navigator = {locks, storage: {getDirectory: async () => root}};
  const Cod2Fs = runInNewContext(source + '\nCod2Fs', {navigator, crypto, DOMException, Uint8Array});
  const env = {Cod2Fs, location: {href: 'https://game.example/index.html'}, fetch: async () => { throw TypeError('offline'); }};
  const at = async path => {
    let folder = root;
    const names = path.split('/');
    try {
      for (const name of names.slice(0, -1)) folder = await folder.getDirectoryHandle(name);
      return base64((await folder.getFileHandle(names.at(-1))).data);
    } catch { return null; }
  };
  const kept = () => at('home/cod2x/iw_CoD2x_01.iwd'), placed = () => at('home/main/iw_CoD2x_01.iwd');
  const put = async data => { (await (await (await root.getDirectoryHandle('home', {create: true})).getDirectoryHandle('main', {create: true}))
    .getFileHandle('iw_CoD2x_01.iwd', {create: true})).data = data; };
  const start = async wanted => Cod2Fs.cod2xFiles.place(await root.getDirectoryHandle('home', {create: true}), wanted);
  return {root, locks, env, kept, placed, put, start};
}
const chosen = (path, data) => Object.assign(new Blob([data]), {name: path.split('/').at(-1), webkitRelativePath: path});

test('a Windows game folder’s CoD2x is taken, a folder without it is named', async () => {
  const {env, kept} = page();
  assert.deepEqual(await lib.cod2xStatus(env), {installed: false, version: null});
  for (const files of [[], [chosen('Game/mss32.dll', new Uint8Array(100))], [chosen('Game/backup/mss32.dll', bytes(dll))]])
    await assert.rejects(lib.takeCod2xFiles(files, env), {message: 'This folder doesn’t have CoD2x installed.'});
  await assert.rejects(lib.takeCod2xFiles([{...chosen('mss32.dll', ''), name: 'mss32.dll', webkitRelativePath: '', size: 9, arrayBuffer: async () => { throw Error('gone'); }}], env),
    {message: 'Couldn’t read that folder.'});
  assert.equal(await kept(), null);
  await lib.takeCod2xFiles([chosen('Game/main/x.iwd', 'x'), chosen('Game/MSS32.DLL', bytes(dll))], env);
  assert.equal(await kept(), archive);
  assert.deepEqual(await lib.cod2xStatus(env), {installed: true, version: null}, 'only the pinned archive is called by its version');
  fillDisk(true);
  try { await assert.rejects(lib.takeCod2xFiles([chosen('mss32.dll', bytes(dll))], env), {message: 'This browser has no room left for CoD2 Unbound. Free some space on this computer, then try again.'}); }
  finally { fillDisk(false); }
  // A browser with nothing left can also make no file at all, and call it something else.
  for (const [name, message] of [['NotAllowedError', 'This browser has no room left for CoD2 Unbound. Free some space on this computer, then try again.'],
    ['UnknownError', 'This browser didn’t let CoD2 Unbound save files. Close other tabs with it, or restart the browser, then try again.']]) {
    refuseFiles(name);
    try { await assert.rejects(lib.takeCod2xFiles([chosen('mss32.dll', bytes(dll))], env), {message}); }
    finally { refuseFiles(null); }
  }
  assert.equal(await kept(), archive);
});

test('the release comes through this site, and only the pinned one is kept', async () => {
  const {env, kept} = page(), asked = [];
  const get = (reply, signal = new AbortController().signal) =>
    lib.getCod2xFiles({signal, onBytes() {}}, {...env, fetch: async url => { asked.push(url); return reply(); }});
  await assert.rejects(get(() => new Response(null, {status: 404})), {message: 'This site can’t pass on CoD2x’s download.'});
  await assert.rejects(get(() => new Response(new Uint8Array(cod2xRelease.bytes))), {message: `The download didn’t match CoD2x ${cod2xRelease.version}, so it wasn’t kept.`});
  await assert.rejects(get(() => { throw TypeError('Failed to fetch'); }), /broke off/);
  assert.deepEqual([...new Set(asked)], ['https://game.example/release/cod2x-files']);
  assert.equal(await kept(), null);
});

test('CoD2x finds the files, the original game does not, and a strange copy is left alone', async () => {
  const {env, kept, placed, put, start} = page();
  await start(true);
  assert.equal(await placed(), null);
  await lib.takeCod2xFiles([chosen('mss32.dll', bytes(dll))], env);
  await start(true);
  assert.equal(await placed(), archive);
  await start(true);
  assert.equal(await placed(), archive);
  await start(false);
  assert.deepEqual([await placed(), await kept()], [null, archive]);
  await start(false);
  await put(new Uint8Array([1, 2]));
  await start(false);
  assert.equal(await placed(), base64(new Uint8Array([1, 2])), 'only a copy of the kept one goes');
  await start(true);
  assert.equal(await placed(), archive);
});

test('the game page puts them there for CoD2x only, and a failure stops no game', async () => {
  const shell = readFileSync(new URL('src/web/shell.html', repository), 'utf8');
  const code = readFileSync(new URL('src/web/game_start.js', repository), 'utf8');
  assert(shell.indexOf('await globalThis.GameEdition?.place(') >= 0);
  assert(shell.indexOf('await globalThis.GameEdition?.place(') < shell.indexOf('Module.callMain(GAME_ARGS)'));
  const run = async (opfsHome, Module, own, fail) => {
    const placed = [], warned = [];
    await runInNewContext(code + '\nGameEdition.place(opfsHome,!!Module._cod2_set_local_identity,installFiles,console.warn)', {opfsHome, Module, installFiles: own ? [1] : [], console: {warn: text => warned.push(text)},
      Cod2Fs: {cod2xFiles: {isIn: files => files.length > 0, place: async (home, wanted) => { placed.push(wanted); if (fail) throw Error('full'); }}}});
    return [placed, warned.length];
  };
  const cod2x = {_cod2_set_local_identity() {}};
  assert.deepEqual(await run({}, cod2x, false), [[true], 0]);
  assert.deepEqual(await run({}, cod2x, true), [[false], 0]);
  assert.deepEqual(await run({}, {}, false), [[false], 0]);
  assert.deepEqual(await run(undefined, cod2x, false), [[], 0]);
  assert.deepEqual(await run({}, cod2x, false, true), [[true], 1]);
});

test('removing takes both copies, and waits for no running game', async () => {
  const {env, locks, kept, placed, start} = page();
  await lib.takeCod2xFiles([chosen('mss32.dll', bytes(dll))], env);
  await start(true);
  await locks.request('cod2-player-home', () => assert.rejects(lib.removeCod2xFiles(env), /running in another tab/));
  assert.deepEqual([await placed(), await kept()], [archive, archive]);
  await lib.removeCod2xFiles(env);
  assert.deepEqual([await placed(), await kept()], [null, null]);
  await lib.removeCod2xFiles(env);
});

test('the files are no server download, and an installation with its own is noticed', async () => {
  const {installedArchives} = await import(new URL('src/web/launcher/src/lib/game-data.ts', repository));
  const {root, env, put} = page();
  await lib.takeCod2xFiles([chosen('mss32.dll', bytes(dll))], env);
  await put(bytes(archive));
  const home = await root.getDirectoryHandle('home');
  await (await home.getDirectoryHandle('main')).getFileHandle('z_map.iwd', {create: true});
  await (await home.getDirectoryHandle('league', {create: true})).getFileHandle('iw_CoD2x_01.iwd', {create: true});
  home.values = async function* () { yield* this.children.values(); };
  for (const folder of home.children.values()) folder.values = home.values;
  assert.deepEqual((await installedArchives(home)).map(({path}) => path).toSorted(), ['league/iw_CoD2x_01.iwd', 'main/z_map.iwd']);
  const {isIn} = env.Cod2Fs.cod2xFiles;
  assert.deepEqual([isIn([{path: 'main/IW_cod2x_01.iwd'}]), isIn([{path: 'main/iw_00.iwd'}, {path: 'mod/iw_CoD2x_01.iwd'}])], [true, false]);
});
