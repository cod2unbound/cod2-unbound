import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';

// Servers > Hosting in the browser launcher: what is kept of a server, and where.
const root = new URL('../../', import.meta.url);
const {Hosting, hostEngines, nameLength} = await import(new URL('src/web/launcher/src/lib/hosting.ts', root));
const {newPassword, passwordFits} = await import(new URL('src/web/launcher/src/lib/hosting-rules.ts', root));
const key = 'cod2:/:hosting', secret = 'mapletree7';
const settle = async () => { for (let turn = 0; turn < 5; turn++) await new Promise(done => setImmediate(done)); };

/* One browser: its plain storage and its encrypted store, for as many tabs as a test opens. */
function browser({plain = new Map(), kept = new Map()} = {}) {
  const calls = {load: 0, save: 0}, broken = {plain: false, save: false, load: false, forget: false};
  const localStorage = {
    getItem: name => plain.get(name) ?? null,
    setItem(name, value) { if (broken.plain) throw Error('full'); plain.set(name, value); },
  };
  class HostedPasswords {
    async load(id) { calls.load++; if (broken.load) throw Error('blocked'); return structuredClone(kept.get(id) ?? null); }
    async save(id, value) { calls.save++; if (broken.save) throw Error('blocked'); kept.set(id, structuredClone(value)); }
    async forget(id) { if (broken.forget) throw Error('blocked'); kept.delete(id); }
  }
  const tab = (options = {}) => {
    const notices = [], location = {hash: '#hosting'};
    const hosting = new Hosting({
      env: {GameLaunch: {scope: 'cod2:/:'}, HostedPasswords, localStorage, location},
      notify: message => notices.push(message), ...options,
    });
    return {hosting, notices, location};
  };
  return {plain, kept, calls, broken, tab, list: () => JSON.parse(plain.get(key) ?? '[]')};
}
/* A saved server, with its passwords kept. */
async function saved(where, patch = {}, options) {
  const page = where.tab(options);
  page.hosting.navigate();
  page.hosting.create();
  page.hosting.update(page.hosting.state.draft.id, patch);
  const id = page.hosting.saveDraft();
  await settle();
  return {...page, id};
}

test('a new server starts off the public list, open, with a password for its files, and is not saved yet', () => {
  const where = browser(), {hosting} = where.tab();
  hosting.create();
  const {draft, selection} = hosting.state;
  assert.equal(selection, null);
  assert.equal(draft.reach, 'network');
  assert.equal(draft.engine, 'original');
  assert.equal(draft.joinPassword, '');
  assert.match(draft.adminPassword, /^[a-hj-km-np-z2-9]{16}$/);
  assert.equal(draft.players, 12);
  assert.equal(where.plain.size, 0);
  hosting.update(draft.id, {name: 'Half typed'});
  hosting.create();
  assert.equal(hosting.state.draft.name, 'Half typed');
  hosting.cancelDraft();
  assert.equal(hosting.state.draft, null);
  assert.equal(where.plain.size, 0);
  assert.notEqual(newPassword(), newPassword());
});

test('plain storage never holds a password, and a later visit reads both', async () => {
  const where = browser();
  const {hosting, id} = await saved(where, {name: 'LAN night', joinPassword: secret, adminPassword: 'adminkey99'});
  hosting.update(id, {joinPassword: secret + 'x'});
  hosting.update(id, {players: 16});
  await settle();
  for (const value of where.plain.values()) assert(!value.includes(secret) && !value.includes('adminkey99') && !/assword/.test(value));
  assert.equal(where.list()[0].locked, true);
  const later = where.tab();
  assert.equal(later.hosting.state.servers[0].joinPassword, '');
  later.hosting.navigate();
  assert.equal(later.hosting.state.reading, true);
  await settle();
  const [server] = later.hosting.state.servers;
  assert.deepEqual([later.hosting.state.reading, server.name, server.joinPassword, server.adminPassword, server.players],
    [false, 'LAN night', secret + 'x', 'adminkey99', 16]);
});

test('the passwords are read only when Hosting opens, and once', async () => {
  const where = browser();
  await saved(where, {joinPassword: secret});
  const {hosting, location} = where.tab();
  location.hash = '#servers';
  hosting.navigate();
  assert.equal(where.calls.load, 0);
  location.hash = '#hosting';
  hosting.navigate();
  await settle();
  hosting.navigate();
  await settle();
  assert.equal(where.calls.load, 1);
});

test('fast typing keeps the last password', async () => {
  const where = browser(), {hosting, id} = await saved(where);
  const before = where.calls.save;
  for (const letter of ['m', 'ma', 'map', 'maple']) hosting.update(id, {joinPassword: letter});
  await settle();
  assert.equal(where.kept.get(id).join, 'maple');
  assert.equal(where.calls.save - before, 1);
  assert.equal(hosting.state.servers[0].joinPassword, 'maple');
});

test('a server that lost its password can’t start until it has one or is opened on purpose', async () => {
  const where = browser(), started = [];
  await saved(where, {joinPassword: secret});
  where.kept.clear();
  const {hosting} = where.tab({play: server => started.push(server)});
  hosting.navigate();
  await settle();
  const [server] = hosting.state.servers;
  assert.equal(hosting.blocker(server), 'lost');
  hosting.start();
  assert.equal(started.length, 0);
  const copy = hosting.duplicate(server.id);
  assert.equal(hosting.blocker(hosting.state.servers.find(one => one.id === copy)), 'lost');
  hosting.select(server.id);
  hosting.update(server.id, {joinPassword: ''});
  await settle();
  hosting.start();
  assert.equal(started[0].joinPassword, '');
  assert.equal(where.list()[0].locked, false);
});

test('a password this browser can’t keep is said, used here, and missed on the next visit', async () => {
  const where = browser();
  where.broken.save = true;
  const started = [];
  const {hosting, notices} = await saved(where, {joinPassword: secret}, {play: server => started.push(server)});
  assert.match(notices.join(), /passwords couldn’t be saved/);
  hosting.start();
  assert.equal(started[0].joinPassword, secret);
  const later = where.tab().hosting;
  later.navigate();
  await settle();
  assert.equal(later.blocker(later.state.servers[0]), 'lost');
});

test('an old password that stayed behind never comes back after a failed save', async () => {
  const where = browser(), {hosting, id} = await saved(where, {joinPassword: secret});
  where.broken.save = true;
  hosting.update(id, {joinPassword: ''});
  await settle();
  where.broken.save = false;
  assert.equal(where.kept.get(id).join, secret);
  const later = where.tab().hosting;
  later.navigate();
  await settle();
  assert.equal(later.state.servers[0].joinPassword, '');
  assert.equal(later.blocker(later.state.servers[0]), null);
});

test('Start on a new server saves it and hands it over with its passwords', async () => {
  const where = browser(), started = [], {hosting} = where.tab({play: server => started.push(server)});
  hosting.create();
  hosting.update(hosting.state.draft.id, {name: '  ', joinPassword: secret, adminPassword: ''});
  hosting.start();
  assert.equal(started.length, 1);
  assert.equal(started[0].joinPassword, secret);
  assert.equal(started[0].name, 'My Server');
  assert.equal(started[0].adminPassword.length, 16);
  assert.equal(hosting.state.draft, null);
  assert.equal(hosting.state.selection, started[0].id);
  assert.equal(where.list().length, 1);
});

test('what keeps a server from starting', async () => {
  const where = browser(), {hosting, id} = await saved(where);
  const why = patch => {
    hosting.update(id, patch);
    return hosting.blocker(hosting.state.servers[0]);
  };
  assert.equal(why({}), null);
  assert.equal(why({joinPassword: 'two words'}), 'password');
  assert.equal(why({joinPassword: '', adminPassword: 'say "hi"'}), 'password');
  assert.equal(why({adminPassword: 'fine', mod: 'northwind'}), 'mod');
  hosting.state.contents[id] = {files: [{kind: 'mod', name: 'Northwind', maps: [], gameTypes: []}]};
  assert.equal(why({}), null);
  assert.equal(why({rules: 'zpam'}), 'zpam');
  hosting.state.zpam = {at: 'ready', version: '3.36'};
  assert.equal(why({}), null);
  assert.equal(why({engine: 'cod2x'}), 'edition');
  hosting.update(id, {engine: 'original'});
  hosting.duplicate(id);
  hosting.state.phases[id] = {at: 'running'};
  assert.equal(hosting.blocker(hosting.current()), 'second');
  hosting.state.phases[id] = {at: 'elsewhere'};
  assert.equal(hosting.blocker(hosting.state.servers[0]), 'elsewhere');
});

test('Duplicate copies everything but the name, and names never repeat', async () => {
  const where = browser(), {hosting, id} = await saved(where, {name: 'LAN night', joinPassword: secret, players: 20, reach: 'listed'});
  const copy = hosting.duplicate(id);
  hosting.duplicate(id);
  await settle();
  assert.deepEqual(hosting.state.servers.map(server => server.name), ['LAN night', 'Copy of LAN night', 'Copy of LAN night 2']);
  const [first, second] = hosting.state.servers;
  assert.deepEqual({...second, id: first.id, name: first.name}, first);
  assert.equal(where.kept.get(copy).join, secret);
  hosting.update(copy, {name: 'n'.repeat(nameLength)});
  hosting.duplicate(copy);
  assert(hosting.current().name.length <= nameLength);
  hosting.create();
  hosting.saveDraft();
  hosting.create();
  assert.equal(hosting.state.draft.name, 'My Server 2');
});

test('Delete removes the server and its passwords for good, also under a save', async () => {
  const where = browser(), {hosting, id} = await saved(where, {joinPassword: secret});
  hosting.duplicate(id);
  await settle();
  hosting.select(id);
  hosting.update(id, {joinPassword: 'another'});
  assert.equal(await hosting.remove(id), true);
  await settle();
  assert.equal(where.kept.has(id), false);
  assert.equal(where.list().length, 1);
  assert.equal(hosting.state.selection, where.list()[0].id);
  const [{id: other}] = where.list();
  for (const at of ['starting', 'running', 'elsewhere']) {
    hosting.state.phases[other] = {at};
    assert.equal(await hosting.remove(other), false);
  }
  assert.equal(where.list().length, 1);
  delete hosting.state.phases[other];
  where.broken.forget = true;
  await hosting.remove(other);
  assert.equal(where.list().length, 0);
  assert.equal(hosting.state.selection, null);
});

test('two tabs edit side by side, and neither brings a deleted server back', async () => {
  const where = browser(), first = await saved(where, {name: 'One'});
  const second = where.tab().hosting;
  second.navigate();
  await settle();
  second.create();
  const other = second.saveDraft();
  await settle();
  first.hosting.update(first.id, {name: 'One again'});
  assert.deepEqual(where.list().map(server => server.name), ['One again', 'My Server']);
  second.update(other, {joinPassword: secret});
  await settle();
  first.hosting.reload(key);
  await settle();
  assert.equal(first.hosting.state.servers[1].joinPassword, secret);
  await second.remove(first.id);
  first.hosting.update(first.id, {players: 8});
  assert.deepEqual(where.list().map(server => server.id), [other]);
  assert.equal(first.hosting.state.selection, other);
});

test('full storage keeps the newer list in this tab and says so', async () => {
  const where = browser(), {hosting, notices, id} = await saved(where, {name: 'Before'});
  where.broken.plain = true;
  hosting.update(id, {name: 'After'});
  assert.match(notices.join(), /couldn’t be saved/);
  hosting.update(id, {players: 8});
  assert.equal(hosting.state.servers[0].name, 'After');
  where.broken.plain = false;
  hosting.update(id, {players: 6});
  assert.deepEqual([where.list()[0].name, where.list()[0].players], ['After', 6]);
});

test('a damaged or foreign list gives usable servers or none', () => {
  for (const text of ['{', '7', '{"id":"a"}', '[null,3,{"id":"../x"},{"id":7}]']) {
    assert.deepEqual(browser({plain: new Map([[key, text]])}).tab().hosting.state.servers, []);
  }
  const {hosting} = browser({plain: new Map([[key, JSON.stringify([{
    id: 'a', name: 'n'.repeat(500), engine: 'quake', reach: 'moon', players: 9000, rules: 'none', gameType: 'zom', matchMode: 'x:y',
    maps: ['mp_toujane', 'mp_toujane', 'a;quit', 4], mod: 7, joinPassword: 'left', friendlyFire: 'yes',
  }, {id: 'a', name: 'Twice'}])]])}).tab();
  assert.equal(hosting.state.servers.length, 1);
  const {hosting: odd} = browser({plain: new Map([[key, JSON.stringify([{
    id: 'b', name: 'n'.repeat(500), engine: 'quake', reach: 'moon', players: 9000, rules: 'none', gameType: 'zom', matchMode: 'x:y',
    maps: ['mp_toujane', 'mp_toujane', 'a;quit', 4], mod: 7, joinPassword: 'left', friendlyFire: 'yes',
  }])]])}).tab();
  const [server] = odd.state.servers;
  assert.deepEqual(
    [server.name.length, server.engine, server.reach, server.players, server.rules, server.gameType, server.matchMode, server.maps, server.mod, server.joinPassword, server.friendlyFire],
    [nameLength, 'original', 'network', 12, 'public', 'tdm', 'sd:comp', ['mp_toujane'], '', '', false]);
});

test('a name left empty becomes one again', async () => {
  const where = browser(), {hosting, id} = await saved(where, {name: 'LAN night'});
  hosting.update(id, {name: ''});
  assert.equal(hosting.state.servers[0].name, '');
  hosting.finishName(id);
  assert.equal(hosting.state.servers[0].name, 'My Server');
});

test('the launcher, the game page and the relay agree on editions and passwords', () => {
  const read = name => readFileSync(new URL(name, root), 'utf8');
  const quoted = text => [...text.matchAll(/'(\w+)'/g)].map(match => match[1]);
  const page = quoted(/static editions = \[([^\]]*)\]/.exec(read('src/web/game_host.js'))[1]);
  const relay = quoted(/^MATCH_EDITIONS = \(([^)]*)\)/m.exec(read('tools/web/game_relay.py'))[1]);
  // And hold the same passwords.
  const fits = /passwordFits\(password\) \{\s*return [^/]*(\/.*\/)\.test/.exec(read('src/web/game_host.js'))[1];
  for (let code = 0; code < 300; code++) {
    const password = 'a' + String.fromCharCode(code);
    assert.equal(passwordFits(password), new RegExp(fits.slice(1, -1)).test(password), 'character ' + code);
  }
  assert.equal(passwordFits('a'.repeat(32)), true);
  assert.equal(passwordFits('a'.repeat(33)), false);
  assert.deepEqual(page, hostEngines.map(engine => engine === 'original' ? 'stock' : engine));
  assert.deepEqual(relay, page);
});
