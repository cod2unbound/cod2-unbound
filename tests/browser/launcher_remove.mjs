import assert from 'node:assert/strict';
import {test} from 'node:test';
import {browser} from './configs_files.mjs';

// Settings › Advanced › Remove Everything: only what is on the list goes, and what stays is said.
const {itemsSize, removeEverything, storedItems} = await import(new URL('../../src/web/launcher/src/lib/remove-all.ts', import.meta.url));

function storage(names) {
  const data = new Map(names.map(name => [name, 'x']));
  return {data, get length() { return data.size; }, key: index => [...data.keys()][index] ?? null, removeItem: name => data.delete(name)};
}

// Databases with one store of keys each. A name in `open` belongs to another tab.
function databases(content, open = new Set()) {
  const later = (request, event) => { queueMicrotask(() => request[event]?.()); return request; };
  return {
    content,
    databases: async () => Object.keys(content).map(name => ({name})),
    open: name => later({result: {
      objectStoreNames: {contains: () => true}, close() {},
      transaction: () => ({objectStore: () => ({getAllKeys: () => later({result: content[name]}, 'onsuccess')})}),
    }}, 'onsuccess'),
    deleteDatabase(name) {
      if (open.has(name)) return later({}, 'onblocked');
      delete content[name];
      return later({}, 'onsuccess');
    },
  };
}

async function full(open) {
  const page = browser();
  const put = async (path, size) => {
    const names = path.split('/');
    let folder = page.root;
    for (const name of names.slice(0, -1)) folder = await folder.getDirectoryHandle(name, {create: true});
    (await folder.getFileHandle(names.at(-1), {create: true})).data = new Uint8Array(size);
  };
  await put('cod2/main/iw_00.iwd', 1000);
  await put('hosted-iwd-v1/pack', 200);
  await put('home/main/players/Main/config_mp.cfg', 30);
  await put('home/main/demos/one.dm_118', 400);
  await put('home/main/screenshots/shot.jpg', 50);
  await put('home/main/stats/matches.jsonl', 7);
  await put('home/mods/league/z_league.iwd', 600);
  await put('hosting/5d0c', 300);
  await put('launcher/shared-setups.json', 5);
  await put('somebody-else/file', 9);
  const cached = new Map([['/a.iwd', new Response('', {headers: {'Content-Length': '80'}})]]);
  const kept = new Set(['cod2-hosted-iwd-v1', 'other-cache']);
  const env = {
    navigator: {locks: page.locks, storage: {getDirectory: async () => page.root}},
    indexedDB: databases({'cod2-player-key': ['player'], 'cod2-server-passwords': ['192.0.2.1:28960', 'start:1'],
      'cod2-hosted-passwords': ['match'], 'cod2-web-fs-v1': ['x'], 'other-database': ['x']}, open),
    caches: {has: async name => kept.has(name), delete: async name => kept.delete(name),
      open: async () => ({keys: async () => [...cached.keys()], match: async name => cached.get(name)})},
    localStorage: storage(['cod2:/site/:preferences', 'cod2:/site/:hosting', 'cod2:/site/:serverList', 'cod2:/site/cod2x/:recent', 'cod2:/other/:preferences', 'someone']),
    sessionStorage: storage(['cod2:/site/:stopped']),
    GameLaunch: {scope: 'cod2:/site/:'},
  };
  return {page, env, kept};
}

test('the list says what is stored, and only that goes', async () => {
  const {page, env, kept} = await full();
  const items = await storedItems(env);
  assert.deepEqual(items, {game: 1280, loadouts: 35, media: 450, hosting: 300, rest: 607, passwords: 2});
  const shares = [];
  assert.deepEqual(await removeEverything(false, share => shares.push(share), env), {freed: itemsSize(items), failed: []});
  assert.deepEqual([...page.root.children.keys()], ['somebody-else']);
  assert.deepEqual(Object.keys(env.indexedDB.content), ['cod2-player-key', 'other-database'], 'the CD key stays');
  assert.deepEqual([...kept], ['other-cache']);
  assert.deepEqual([...env.localStorage.data.keys()], ['cod2:/other/:preferences', 'someone']);
  assert.equal(env.sessionStorage.data.size, 0);
  assert.equal(shares.at(-1), 1);
  assert.deepEqual(shares, shares.toSorted((left, right) => left - right));
  // Once more, with nothing there.
  assert.deepEqual(await storedItems(env), {game: 0, loadouts: 0, media: 0, hosting: 0, rest: 0, passwords: 0});
  assert.deepEqual(await removeEverything(true, undefined, env), {freed: 0, failed: []});
  assert.deepEqual(Object.keys(env.indexedDB.content), ['other-database'], 'the key goes when it is asked for');
});

test('a running game keeps everything', async () => {
  const {page, env} = await full();
  const quit = await page.play();
  assert.equal(await removeEverything(true, undefined, env), null);
  assert.equal(page.root.children.size, 6);
  assert.equal(env.localStorage.data.size, 6);
  await quit();
  assert.equal((await removeEverything(true, undefined, env)).failed.length, 0);
});

test('a hosted server that runs, or whose files are being changed, keeps everything', async () => {
  const {page, env} = await full();
  for (const name of ['cod2-hosting:a', 'cod2-hosting-files']) {
    await page.locks.request(name, async () => assert.equal(await removeEverything(true, undefined, env), null, name));
    assert.equal(page.root.children.size, 6);
    assert.equal(env.localStorage.data.size, 6);
  }
  assert.equal((await removeEverything(true, undefined, env)).failed.length, 0);
});

test('what could not go is named, and the rest goes', async () => {
  const {page, env} = await full(new Set(['cod2-player-key']));
  const remove = page.root.removeEntry.bind(page.root);
  page.root.removeEntry = async (name, options) => {
    if (name === 'home') throw new DOMException('In use.', 'NoModificationAllowedError');
    return remove(name, options);
  };
  const {freed, failed} = await removeEverything(true, undefined, env);
  assert.equal(freed, 1585, 'only what is gone is counted');
  assert.deepEqual(failed, ['loadouts, recordings, screenshots and server downloads', 'your CD key']);
  assert.equal(env.localStorage.data.size, 2);
});
