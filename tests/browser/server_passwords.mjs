import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {mkdtempSync, readFileSync, rmSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {test} from 'node:test';
import {fileURLToPath} from 'node:url';
import {runInNewContext} from 'node:vm';

// Server passwords: kept encrypted per server, handed to one start of the game, and never part of a link, the
// launch request, the address bar or the game's command line.
const root = new URL('../../', import.meta.url);
const load = name => readFileSync(new URL('src/web/' + name, root), 'utf8');
const {ServerBrowser} = await import(new URL('src/web/launcher/src/lib/servers.ts', root));
const address = '192.0.2.10:28960', secret = 'maple tree 7';

/* As much of IndexedDB as the store uses. */
function database(databases = new Map()) {
  const later = (request, result) => queueMicrotask(() => { request.result = result; request.onsuccess?.(); });
  const open = name => {
    const request = {};
    if (!databases.has(name)) databases.set(name, new Map());
    const rows = databases.get(name);
    const store = {
      get(key) { const r = {}; later(r, rows.get(key)); return r; },
      put(value, key) { rows.set(key, value); const r = {}; later(r, key); return r; },
      delete(key) { rows.delete(key); const r = {}; later(r); return r; },
      openCursor(range) {
        const r = {}, keys = [...rows.keys()].filter(key => key >= range.lower && key < range.upper).sort();
        let at = 0;
        const step = () => {
          const key = keys[at++];
          later(r, key === undefined ? null : {key, value: rows.get(key), delete: () => rows.delete(key), continue: step});
        };
        step();
        return r;
      },
    };
    const db = {
      objectStoreNames: {contains: () => true}, createObjectStore: () => store, close() {},
      transaction: () => {
        const transaction = {objectStore: () => store};
        setImmediate(() => transaction.oncomplete?.());
        return transaction;
      },
    };
    later(request, db);
    return request;
  };
  return {databases, indexedDB: {open}, IDBKeyRange: {bound: (lower, upper) => ({lower, upper})}};
}

/* The page's encryption, counting what still runs: it happens on other threads and takes longer on a busy computer. */
let encrypting = 0;
const pageCrypto = {
  getRandomValues: array => crypto.getRandomValues(array), randomUUID: () => crypto.randomUUID(),
  subtle: new Proxy(crypto.subtle, {
    get: (subtle, name) => async (...args) => {
      encrypting++;
      try { return await subtle[name](...args); } finally { encrypting--; }
    },
  }),
};

function stores(db = database()) {
  return {db, ...runInNewContext(load('player_key.js') + '\n;({PlayerKeyStore, ServerPasswords, HostedPasswords})', {
    crypto: pageCrypto, TextEncoder, TextDecoder, setTimeout, clearTimeout, ...db,
  })};
}

function holds(db, text) {
  const seen = value => {
    if (typeof value === 'string') return value.includes(text);
    if (ArrayBuffer.isView(value) || Object.prototype.toString.call(value) === '[object ArrayBuffer]')
      return Buffer.from(value.buffer ?? value).toString('latin1').includes(text);
    return !!value && typeof value === 'object' && Object.entries(value).some(entry => entry.some(seen));
  };
  return [...db.databases.values()].some(rows => [...rows].some(row => row.some(seen)));
}

test('a server password is stored encrypted, for its own server, until it is forgotten', async () => {
  const {ServerPasswords, PlayerKeyStore, db} = stores();
  const passwords = new ServerPasswords();
  await passwords.save(address, secret);
  assert.equal(await new ServerPasswords().load(address), secret);
  assert.equal(await passwords.load('192.0.2.11:28960'), '');
  assert.equal(await new PlayerKeyStore().load(), '');
  assert(!holds(db, secret));
  const row = db.databases.get('cod2-server-passwords').get(address);
  assert.equal(row.key.extractable, false);
  assert.equal(row.key.algorithm.name, 'AES-GCM');
  await passwords.forget(address);
  assert.equal(await passwords.load(address), '');
  // The search above does find a password that is stored as it is.
  db.databases.get('cod2-server-passwords').set('plain', {ciphertext: new TextEncoder().encode(secret)});
  assert(holds(db, secret));
});

test('one start takes its password once, and an abandoned start leaves none behind', async () => {
  const {ServerPasswords, db} = stores();
  const passwords = new ServerPasswords();
  await passwords.save(address, 'kept');
  const old = await passwords.hand('abandoned');
  assert(!holds(db, 'abandoned'));
  const rows = db.databases.get('cod2-server-passwords');
  rows.get('start:' + old).saved -= 3600001;
  const id = await passwords.hand(secret);
  assert.deepEqual([...rows.keys()].sort(), [address, 'start:' + id].sort());
  assert.equal(await new ServerPasswords().take(id), secret);
  assert.equal(await new ServerPasswords().take(id), '');
  assert.equal(await passwords.load(address), 'kept');
});

test('the two passwords of a hosted server are stored encrypted, apart from those of servers joined', async () => {
  const {HostedPasswords, ServerPasswords, db} = stores();
  const hosted = new HostedPasswords();
  assert.equal(await hosted.load('one'), null);
  await hosted.save('one', {join: secret, admin: 'adminkey99'});
  assert.deepEqual({...await new HostedPasswords().load('one')}, {join: secret, admin: 'adminkey99'});
  assert.equal(await new ServerPasswords().load('one'), '');
  assert(!holds(db, secret) && !holds(db, 'adminkey99'));
  await hosted.forget('one');
  assert.equal(await hosted.load('one'), null);
});

function launcher() {
  const data = new Map(), moves = [], db = database();
  const storage = {getItem: k => data.get(k) ?? null, setItem: (k, v) => data.set(k, String(v)), removeItem: k => data.delete(k)};
  const location = new URL('https://example.invalid/site/#servers');
  location.assign = url => moves.push(String(url));
  location.replace = url => moves.push(String(url));
  const history = {replaceState(_state, _title, next) { location.hash = next; }};
  const {GameLaunch} = runInNewContext(load('game_launch.js') + '\n' + load('game_config.js') + '\n;({GameLaunch})',
    {URL, URLSearchParams, location, history, localStorage: storage, sessionStorage: storage, crypto, TextEncoder, TextDecoder});
  const {ServerPasswords} = stores(db);
  class LauncherServers {
    servers = new Map(); unresolved = new Map(); unanswered = new Set();
    stop() {} preferList() {} prioritize() {}
    async refresh(_relay, invite) { this.invite = invite; }
  }
  const env = {
    GameLaunch, ServerPasswords, LauncherServers, CoD2GameTransport: class {}, location, history, localStorage: storage,
    sessionStorage: storage, setTimeout, clearTimeout, AbortController, navigator: {}, document: {baseURI: location.href},
    HostedAssets: {manifest: async () => ({relay: '/route'})},
  };
  const starts = [];
  const browser = new ServerBrowser({
    paired: true, extended: false, preferences: () => ({name: 'Pat', preferExtended: false}), autoRefresh: () => false, setupOpen: () => false,
    launch: (...args) => { starts.push(args); GameLaunch.launch(...args); },
  }, env);
  browser.navigate();
  const server = {address, name: '^4Night ^7Sessions', map: 'mp_leningrad', mode: 'tdm', mod: '', ping: 94, pending: false,
    locked: true, extended: false, players: 6, capacity: 16};
  browser.list.servers.set(address, server);
  return {browser, starts, data, moves, db, server, GameLaunch, passwords: new ServerPasswords()};
}
/* Nothing encrypts and nothing followed from it for a while. */
const settle = async () => {
  for (let quiet = 0; quiet < 40; quiet = encrypting ? 0 : quiet + 1) await new Promise(resolve => setImmediate(resolve));
};

test('a locked server asks first, and only the encrypted store ever holds the password', async () => {
  const p = launcher();
  p.browser.start(address);
  await settle();
  const {name, saved, fromLink} = p.browser.state.password;
  assert.deepEqual([name, saved, fromLink], ['Night Sessions', '', false]);
  assert.equal(p.starts.length, 0);
  // Nothing the game would refuse is passed on.
  await p.browser.answerPassword('', true);
  await p.browser.answerPassword('a;quit', true);
  assert.equal(p.starts.length, 0);
  await p.browser.answerPassword(secret, true);
  await settle();
  assert.equal(p.browser.state.password, null);
  assert.equal(p.starts.length, 1);
  assert.match(p.starts[0][4], /^[0-9a-f-]{36}$/);
  for (const text of [...p.data.values(), ...p.moves, JSON.stringify(p.starts), JSON.stringify(p.browser.state)])
    assert(!text.includes(secret), text);
  assert(!holds(p.db, secret));
  // Nothing is kept before the server has answered.
  assert.equal(await p.passwords.load(address), '');
  const join = await p.passwords.takeJoin(p.starts[0][4]);
  assert.deepEqual({...join}, {password: secret, keep: true});
  await p.passwords.answered(address, join, true);
  assert.equal(await p.passwords.load(address), secret);

  // The next join offers the saved one. Unticking forgets it, and still joins.
  p.browser.start(address);
  await settle();
  assert.equal(p.browser.state.password.saved, secret);
  await p.browser.answerPassword(secret, false);
  await settle();
  assert.equal(p.starts.length, 2);
  assert.equal(await p.passwords.load(address), '');
  assert.equal((await p.passwords.takeJoin(p.starts[1][4])).keep, false);
});

test('a refused password is forgotten, and another one kept for that server is not', async () => {
  const {passwords} = launcher();
  await passwords.answered(address, {password: 'wrong', keep: true}, false);
  assert.equal(await passwords.load(address), '');
  await passwords.save(address, secret);
  await passwords.answered(address, {password: 'wrong', keep: true}, false);
  assert.equal(await passwords.load(address), secret);
  await passwords.answered(address, {password: secret, keep: true}, false);
  assert.equal(await passwords.load(address), '');
  await passwords.answered(address, {password: secret, keep: false}, true);
  assert.equal(await passwords.load(address), '');
});

test('the game page tells the store the first answer of the server it was opened for', () => {
  const shell = load('shell.html');
  const start = shell.indexOf('function passwordAnswer(join) {');
  const code = shell.slice(start, shell.indexOf('// A server the player saved in the launcher and started.', start));
  const run = (...states) => {
    const told = [];
    const gameLaunch = {address};
    const passwordAnswer = runInNewContext(`${code}; passwordAnswer`, {
      gameLaunch, console, ServerPasswords: class { async answered(...args) { told.push(args); } },
    });
    gameLaunch.answered = passwordAnswer({password: secret, keep: true});
    for (const [state, refused] of states) gameLaunch.answered?.(state, refused);
    return JSON.stringify(told.map(([server, join, right]) => [server, join.password, join.keep, right]));
  };
  const answer = right => JSON.stringify([[address, secret, true, right]]);
  assert.equal(run([0], [3], [4], [5], [8], [0]), answer(true));
  assert.equal(run([0], [3], [4], [0, true]), answer(false));
  // No answer, a full server, or the player gave up: nothing is known, and the next server is another one.
  assert.equal(run([0], [3], [0, false], [3], [5]), '[]');
});

test('an open server starts at once and hands nothing over', async () => {
  const p = launcher();
  p.server.locked = false;
  p.browser.start(address);
  await settle();
  assert.equal(p.browser.state.password, null);
  assert.equal(p.starts[0][4], undefined);
  assert.equal(p.db.databases.size, 0);
});

test('cancelling, or going elsewhere while a password is being read or stored, starts nothing', async () => {
  const p = launcher();
  p.browser.start(address);
  await settle();
  p.browser.cancelPassword();
  assert.equal(p.browser.state.password, null);
  p.browser.start(address);
  p.browser.navigate();
  await settle();
  assert.equal(p.browser.state.password, null);
  p.browser.start(address);
  await settle();
  const answered = p.browser.answerPassword(secret, false);
  p.browser.navigate();
  await answered;
  await settle();
  assert.equal(p.starts.length, 0);
});

test('a link to a locked server asks its guest, and says so', async () => {
  const p = launcher();
  await p.browser.refresh({address});
  p.browser.list.invite.join(address);
  await settle();
  assert.equal(p.browser.state.password.fromLink, true);
  assert.equal(p.browser.state.invite.address, address);
  p.browser.cancelPassword();
  assert.equal(p.browser.state.invite, null);
  assert.equal(p.starts.length, 0);
});

test('the version is asked for before the password, and keeps one that was already given', async () => {
  const p = launcher();
  p.server.extended = true;
  p.browser.start(address);
  assert.equal(p.browser.state.password, null);
  p.browser.answerSwitch(true);
  await settle();
  assert.equal(p.browser.state.password.address, address);
  p.browser.cancelPassword();
  p.browser.start(address, undefined, {password: secret, keep: true});
  assert.equal(p.browser.state.switchJoin.answers.keep, true);
  assert.equal(p.starts.length, 0);
  p.browser.answerSwitch(true);
  await settle();
  assert.equal(p.starts[0][2], 'cod2x');
  assert.deepEqual({...await p.passwords.takeJoin(p.starts[0][4])}, {password: secret, keep: true});
});

test('Connect to Address takes a password by hand or from a desktop link', async () => {
  const p = launcher();
  p.browser.openConnect();
  p.browser.setTarget('cod2x://%2Bconnect+192.0.2.10:28960+%2Bpassword+hill/');
  assert.equal(p.browser.state.connect.password, 'hill');
  p.browser.setPassword('a"b');
  p.browser.state.connect = {...p.browser.state.connect, check: 'ready', server: p.server};
  p.browser.list.keep = () => {};
  p.browser.joinTarget();
  await settle();
  assert.equal(p.starts.length, 0);
  p.browser.setPassword(secret);
  p.browser.joinTarget();
  assert.equal(p.browser.state.connect.password, '');
  await settle();
  assert.equal(await p.passwords.take(p.starts[0][4]), secret);
  assert.equal(await p.passwords.load(address), '');
});

test('a launch request with anything but the name of a stored password or server is refused', () => {
  const {GameLaunch, data} = launcher();
  assert.throws(() => GameLaunch.launch(address, {name: 'Pat'}, 'stock', undefined, secret), /Invalid launch request/);
  assert.throws(() => GameLaunch.launch(null, {name: 'Pat'}, 'stock', undefined, crypto.randomUUID()), /Invalid launch request/);
  for (const [server, hosted] of [[null, secret], [address, crypto.randomUUID()], [null, null]])
    assert.throws(() => GameLaunch.launch(server, {name: 'Pat'}, 'stock', undefined, undefined, undefined, hosted), /Invalid launch request/);
  assert(![...data.values()].some(text => text.includes(secret)));
});

test('the game page passes the password on before the game starts, and stops without it', async () => {
  const shell = load('shell.html');
  const start = shell.indexOf('if (gameLaunch?.password) {');
  const code = shell.slice(start, shell.indexOf('watchDisplayRate();', start));
  assert(start > 0 && shell.indexOf('Module.callMain(GAME_ARGS)', start) > start);
  const run = async (stored, accepted = 1) => {
    const calls = [];
    await runInNewContext(`(async () => { ${code} })()`, {
      gameLaunch: {password: 'name'}, ServerPasswords: class { async takeJoin(id) { assert.equal(id, 'name'); return {password: stored, keep: true}; } },
      Module: {ccall: (...args) => { calls.push(args); return accepted; }}, Error, passwordAnswer: () => null,
    });
    return calls;
  };
  assert.equal(JSON.stringify(await run(secret)), JSON.stringify([['cod2_set_server_password', 'number', ['string'], [secret]]]));
  await assert.rejects(run(''), /Join again/);
  await assert.rejects(run(secret, 0), error => /Join again/.test(error.message) && !error.message.includes(secret));
});

test('the game takes the password as a setting, once', () => {
  const folder = mkdtempSync(join(tmpdir(), 'server-password-'));
  try {
    const program = join(folder, 'test');
    execFileSync('cc', ['-std=gnu11', '-Wall', '-Werror', '-Isrc', 'tests/browser/server_password.c', '-o', program], {cwd: fileURLToPath(root)});
    assert.match(execFileSync(program, {encoding: 'utf8'}), /^PASS/);
  } finally { rmSync(folder, {recursive: true}); }
});
