import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {BrowserStorage} from './launcher_hosting_storage.mjs';

// Servers > Hosting in the browser launcher: what is kept of a server, and where.
const root = new URL('../../', import.meta.url);
const {Hosting, hostEngines, nameLength, passwordFits} = await import(new URL('src/web/launcher/src/lib/hosting.ts', root));
const key = 'cod2:/:hosting', secret = 'mapletree7';
const settle = async () => { for (let turn = 0; turn < 12; turn++) await new Promise(done => setImmediate(done)); };

/* One browser: its plain storage and its encrypted store, for as many tabs as a test opens. */
function browser({plain = new Map(), kept = new Map()} = {}) {
  const calls = {load: 0, save: 0}, broken = {plain: false, save: false, load: false, forget: false};
  // A test can hold the store up, and let one call after the other through.
  const held = {save: null, load: null}, wait = kind => held[kind] && new Promise(done => held[kind].push(done));
  const localStorage = {
    getItem: name => plain.get(name) ?? null,
    setItem(name, value) { if (broken.plain) throw Error('full'); plain.set(name, value); },
  };
  class HostedPasswords {
    async load(id) { calls.load++; await wait('load'); if (broken.load) throw Error('blocked'); return structuredClone(kept.get(id) ?? null); }
    async save(id, value) { calls.save++; await wait('save'); if (broken.save) throw Error('blocked'); kept.set(id, structuredClone(value)); }
    async forget(id) { if (broken.forget) throw Error('blocked'); kept.delete(id); }
  }
  const storage = new BrowserStorage(), handed = new Map(), session = new Map();
  class ServerPasswords { async hand(text) { handed.set('start', text); return 'start'; } }
  const site = {answer: () => new Response(null, {status: 204, headers: {'X-CoD2-Matches': '1'}}), asked: []};
  const fetch = async (url, options) => { site.asked.push([String(url), options.method ?? 'GET']); return site.answer(String(url), options); };
  const sessionStorage = {getItem: name => session.get(name) ?? null, removeItem: name => session.delete(name)};
  const later = [];
  const tab = (options = {}) => {
    const notices = [], location = {hash: '#hosting', href: 'https://game.example/index.html#hosting'};
    const hosting = new Hosting({
      env: {GameLaunch: {scope: 'cod2:/:'}, HostedPasswords, ServerPasswords, localStorage, sessionStorage, location, fetch, setTimeout: task => { later.push(task); }, ...storage.tab()},
      notify: message => notices.push(message), ...options,
    });
    return {hosting, notices, location};
  };
  return {plain, kept, calls, broken, held, later, storage, handed, session, site, tab, started: () => JSON.parse(handed.get('start')).config, list: () => JSON.parse(plain.get(key) ?? '[]')};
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

test('typing while a save is under way ends with the last password, and Delete waits for the save', async () => {
  const where = browser(), {hosting, id} = await saved(where);
  where.held.save = [];
  hosting.update(id, {joinPassword: 'first'});
  await settle();
  hosting.update(id, {joinPassword: ''});
  where.held.save.shift()();
  await settle();
  // The first save alone must not mark the server as locked, or its save as the latest.
  assert.equal(where.list()[0].locked, false);
  where.held.save.shift()();
  await settle();
  assert.equal(where.kept.get(id).join, '');
  hosting.update(id, {joinPassword: secret});
  await settle();
  const removed = hosting.remove(id);
  await settle();
  where.held.save.shift()();
  await removed;
  assert.equal(where.kept.has(id), false);
});

test('a password typed here is not undone by one read late', async () => {
  const where = browser(), {hosting, id} = await saved(where, {joinPassword: 'before'});
  const other = where.tab().hosting;
  other.navigate();
  await settle();
  where.held.load = [];
  // The other tab saves; this one hears of it, starts to read, and has something typed that isn't saved yet.
  where.held.save = [];
  hosting.update(id, {joinPassword: secret});
  await settle();
  where.kept.set(id, {join: 'theirs', admin: ''});
  where.plain.set(key, JSON.stringify([{...where.list()[0], saved: 5}]));
  hosting.reload(key);
  await settle();
  where.held.load.shift()();
  await settle();
  assert.equal(hosting.state.servers[0].joinPassword, secret);
  where.held.save.shift()();
  await settle();
  assert.equal(where.kept.get(id).join, secret);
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
  await hosting.start();
  assert.equal(started.length, 0);
  const copy = hosting.duplicate(server.id);
  assert.equal(hosting.blocker(hosting.state.servers.find(one => one.id === copy)), 'lost');
  const later = where.tab().hosting;
  later.navigate();
  await settle();
  assert.deepEqual(later.state.servers.map(one => later.blocker(one)), ['lost', 'lost']);
  hosting.select(server.id);
  hosting.update(server.id, {joinPassword: ''});
  await settle();
  await hosting.start();
  assert.equal(started.length, 1);
  assert(where.started().includes('set g_password ""\n'));
  assert.equal(where.list()[0].locked, false);
});

test('a password this browser can’t keep is said, used here, and missed on the next visit', async () => {
  const where = browser();
  where.broken.save = true;
  const started = [];
  const {hosting, notices} = await saved(where, {joinPassword: secret}, {play: server => started.push(server)});
  assert.match(notices.join(), /passwords couldn’t be saved/);
  await hosting.start();
  assert.equal(started.length, 1);
  assert(where.started().includes(`set g_password "${secret}"\n`));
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
  const where = browser(), started = [], {hosting} = where.tab({play: name => started.push(name)});
  hosting.create();
  hosting.update(hosting.state.draft.id, {name: '  ', joinPassword: secret, adminPassword: '', reach: 'listed'});
  const start = hosting.start();
  assert.equal(hosting.phase(hosting.state.selection).at, 'starting');
  await start;
  assert.deepEqual(started, ['start']);
  assert.deepEqual(where.site.asked, [['https://game.example/match', 'HEAD']]);
  const {id, name, config, mod, listed, files, secrets} = JSON.parse(where.handed.get('start'));
  assert.deepEqual([id, name, mod, listed, files, secrets], [hosting.state.selection, 'My Server', '', true, {}, [secret]]);
  assert(config.includes(`set g_password "${secret}"\n`));
  // Nobody needs it in this tab, so nobody can try it.
  assert(config.includes('set rcon_password ""\n'));
  assert.equal(hosting.state.servers[0].adminPassword.length, 16);
  assert.equal(hosting.state.draft, null);
  assert.equal(where.list().length, 1);
  // The page is left at once: everything is kept by then.
  assert.equal(where.kept.get(id).join, secret);
  // The browser's Back button shows the page as it was left.
  hosting.reload(null);
  assert.equal(hosting.phase(id).at, 'stopped');
});

test('a server starts as the game it is set to, and is counted as that game', async () => {
  const started = [];
  for (const engine of ['cod2x', 'original']) {
    const {hosting} = await saved(browser(), {engine}, {play: (name, game) => started.push(game)});
    await hosting.start();
  }
  assert.deepEqual(started, [
    {edition: 'cod2x', name: 'CoD2x', extended: true}, {edition: 'stock', name: 'Original 1.3', extended: false},
  ]);
  // The page passes all of it on: the game to open, the name for a hosted server, and the game that was started.
  const page = readFileSync(new URL('src/web/launcher/src/app-state.ts', root), 'utf8');
  const play = /play: \(handed, game\) => \{([\s\S]*?)\n {4}\},/.exec(page)[1];
  assert.match(play.replace(/\s+/g, ''), /GameLaunch\.launch\(null,settings\.preferences,paired\?game\.edition:"",null,undefined,undefined,handed,?\)/);
  assert.match(play, /record\("hosting started", \{ reach, game: game\.name \}\)/);
  assert.match(play, /recordStart\(usage, \{ extended: game\.extended,/);
  // A site with one game starts no server of the other, and makes new ones for its own.
  const alone = browser().tab({games: ['cod2x'], play: () => assert.fail('started')}).hosting;
  alone.create();
  assert.equal(alone.state.draft.engine, 'cod2x');
  assert.equal(alone.blocker(alone.state.draft), null);
  alone.update(alone.state.draft.id, {engine: 'original'});
  assert.equal(alone.blocker(alone.state.draft), 'edition');
});

test('a site that gives no addresses starts nothing and says so', async () => {
  const where = browser(), started = [], {hosting, id, notices} = await saved(where, {}, {play: name => started.push(name)});
  for (const answer of [() => { throw TypeError('offline'); }, () => new Response(null, {status: 404}), () => new Response(null, {status: 204})]) {
    where.site.answer = answer;
    await hosting.start();
    assert.deepEqual(hosting.phase(id), {at: 'failed', why: 'offline'});
  }
  assert.deepEqual([started.length, where.handed.size, notices.length], [0, 0, 0]);
  const bare = await saved(browser());
  await bare.hosting.start();
  assert.equal(bare.hosting.phase(bare.id).at, 'stopped');
  assert.match(bare.notices.join(), /can’t start a server/);
});

test('a server in another tab is seen, and its end too', async () => {
  const where = browser(), {hosting, id} = await saved(where);
  where.storage.held.add('cod2-hosting:' + id);
  hosting.reload(key + '-run');
  await settle();
  assert.equal(hosting.phase(id).at, 'elsewhere');
  assert.equal(hosting.blocker(hosting.current()), 'elsewhere');
  where.storage.held.clear();
  await hosting.followRuns();
  assert.equal(hosting.phase(id).at, 'stopped');
});

test('the game page that was just left does not read as another tab', async () => {
  const where = browser(), {id} = await saved(where), lock = 'cod2-hosting:' + id;
  where.storage.held.add(lock);
  const back = where.tab().hosting;
  back.navigate();
  await settle();
  assert.equal(back.phase(id).at, 'stopped');
  where.storage.held.delete(lock);
  where.later.shift()();
  await settle();
  assert.deepEqual([back.phase(id).at, where.later.length], ['stopped', 0]);
  // A server that really runs in another tab holds on to it.
  where.storage.held.add(lock);
  const other = where.tab().hosting;
  other.navigate();
  await settle();
  for (let left = 8; left; left--) {
    assert.equal(other.phase(id).at, 'stopped');
    where.later.shift()();
    await settle();
  }
  assert.deepEqual([other.phase(id).at, where.later.length], ['elsewhere', 0]);
});

test('how the last server ended is told once', async () => {
  const where = browser(), {id} = await saved(where, {name: 'One'});
  const {id: other} = await saved(where, {name: 'Two'});
  for (const [note, phase, front] of [
    [{id: other}, {at: 'reloaded'}, other], [{id: other, error: true}, {at: 'failed', why: 'error'}, other], [{id: 'gone'}, {at: 'stopped'}, id],
    [{id: other, error: true, start: true}, {at: 'failed', why: 'start', map: undefined, name: undefined, damaged: false}, other],
    [{id: other, error: true, start: true, map: 'mp_old_mill', name: 'Old Mill'}, {at: 'failed', why: 'start', map: 'mp_old_mill', name: 'Old Mill', damaged: false}, other],
    [{id: other, error: true, map: 'mp_old_mill', damaged: true}, {at: 'failed', why: 'map', map: 'mp_old_mill', name: undefined, damaged: true}, other],
    [{id: other, error: true, start: true, map: 7}, {at: 'failed', why: 'start', map: undefined, name: undefined, damaged: false}, other], [7, {at: 'stopped'}, id],
  ]) {
    where.session.set(key + '-ended', JSON.stringify(note));
    const {hosting} = where.tab();
    hosting.navigate();
    assert.deepEqual([hosting.phase(other), hosting.state.selection], [phase, front]);
    assert.equal(where.session.size, 0);
  }
  where.storage.values.set('hosted-log:' + id, 'Server: mp_toujane\n');
  const {hosting, notices} = where.tab();
  const log = await hosting.log(hosting.state.servers[0]);
  assert.deepEqual([log.name, await log.data.text()], ['one-log.txt', 'Server: mp_toujane\n']);
  assert.equal(await hosting.log(hosting.state.servers[1]), null);
  assert.equal(notices.length, 1);
});

test('a server that did not start says which map the game missed', async () => {
  const {serverStartWords} = await import(new URL('src/web/launcher/src/lib/server-start.ts', root));
  const map = name => `The game couldn’t find the map “${name}”. Check the server’s map list and its custom files, then start it again.`;
  assert.equal(serverStartWords({map: 'mp_old_mill', name: 'Old Mill'}), map('Old Mill'));
  assert.equal(serverStartWords({map: 'mp_toujane'}), map('Toujane'));
  assert.equal(serverStartWords({map: 'mp_toujane', damaged: true}), 'The game couldn’t load the map “Toujane”. The server’s log says why.');
  assert.equal(serverStartWords({}), 'The server stopped while starting. Its log says why.');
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
  hosting.state.contents[id] = [{kind: 'mod', name: 'Northwind', maps: [], archives: [], gameTypes: []}];
  assert.equal(why({}), null);
  assert.equal(why({rules: 'zpam'}), 'zpam');
  hosting.state.zpam = {3: {at: 'ready', version: '3.36'}};
  assert.equal(why({}), null);
  // CoD2x has a zPAM of its own.
  assert.equal(why({engine: 'cod2x'}), 'zpam');
  hosting.state.zpam = {3: {at: 'ready', version: '3.36'}, 4: {at: 'ready', version: '4.01'}};
  assert.equal(why({}), null);
  hosting.update(id, {engine: 'original'});
  hosting.duplicate(id);
  hosting.state.phases[id] = {at: 'running'};
  assert.equal(hosting.blocker(hosting.current()), 'second');
  hosting.state.phases[id] = {at: 'elsewhere'};
  assert.equal(hosting.blocker(hosting.state.servers[0]), 'elsewhere');
});

test('a server waits while the game runs in another tab, because the two would write to the same player files', async () => {
  const listeners = [], gameTab = {state: {running: false}, subscribe: listener => { listeners.push(listener); }}, played = [];
  const {hosting} = await saved(browser(), {}, {gameTab, play: handed => played.push(handed)}), shown = [];
  hosting.subscribe(() => shown.push(hosting.blocker(hosting.current())));
  const tell = running => { gameTab.state = {running}; for (const listener of listeners) listener(); };
  tell(true);
  assert.equal(shown.at(-1), 'game');
  await hosting.start();
  assert.deepEqual(played, []);
  tell(false);
  assert.equal(shown.at(-1), null);
  await hosting.start();
  assert.deepEqual(played, ['start']);
});

test('the original game has room for a few custom archives, and one too many is refused before the match opens', async () => {
  const {archiveRoom, browserRate} = await import(new URL('src/web/launcher/src/lib/hosting-list.ts', root));
  const {downloadAddressDetail, runningLine} = await import(new URL('src/web/launcher/src/core/hosted-content.ts', root));
  const where = browser(), {hosting, id} = await saved(where);
  const map = (name, archiveBytes = 5e6) => ({kind: 'map', name, archives: [name], maps: [], gameTypes: [], names: new Map(), bytes: archiveBytes, archiveBytes});
  const mod = (...archives) => ({kind: 'mod', name: 'proofmod', archives, maps: [], gameTypes: [], names: new Map(), title: '', bytes: 8e3, archiveBytes: 8e3});
  // Nine names of this length were joined in a real match, over a change of the map too. With ten nobody could join.
  const maps = Array.from({length: 10}, (_, index) => map(`proof_pack_${String(index + 1).padStart(3, '0')}.iwd`));
  const server = () => hosting.state.servers[0], why = content => { hosting.state.contents[id] = content; return hosting.blocker(server()); };
  assert.equal(why([]), null);
  assert.equal(why(maps.slice(1)), null);
  assert.equal(why(maps), 'room');
  assert.deepEqual(archiveRoom(server(), maps), {files: 10, fit: 9});
  await hosting.start();
  assert.equal(hosting.phase(id).at, 'stopped');
  // This map and this mod together were played in the first real match.
  hosting.update(id, {mod: 'proofmod'});
  const played = [map('mp_rigmap.iwd'), mod('z_proof.iwd')];
  assert.equal(why(played), null);
  // A mod the server doesn't start with takes no room, and a longer name takes more.
  hosting.update(id, {mod: ''});
  assert.equal(why([...maps.slice(1), mod('a.iwd', 'b.iwd', 'c.iwd')]), null);
  assert.deepEqual(archiveRoom(server(), [...[1, 2, 3].map(number => map('mp_' + 'x'.repeat(49) + number + '.iwd')), ...maps.slice(0, 3)]), {files: 6, fit: 5});
  // zPAM's own two archives come first, but a copy of the host's takes the place of one.
  hosting.update(id, {rules: 'zpam'});
  const zpam = ['zpam336.iwd', 'zpam_maps_v5.iwd'];
  assert.deepEqual(archiveRoom(server(), [], zpam), {files: 0, fit: 0});
  assert.deepEqual(archiveRoom(server(), maps.slice(0, 8), zpam), {files: 8, fit: 7});
  assert.deepEqual(archiveRoom(server(), [map('ZPAM_maps_v5.iwd')], zpam), {files: 1, fit: 1});
  hosting.update(id, {rules: 'public'});
  assert.match(downloadAddressDetail(server(), [map('a.iwd', 30e6)], browserRate), /they come from here while the server runs: about 1 minute for each player on an ordinary home connection\.$/);
  // The Mac and Windows launchers' own words, where the game sends the files itself.
  assert.match(downloadAddressDetail(server(), [map('a.iwd', 30e6)]), /each player waits at least 20 minutes: a game server sends no more than 25 KB a second\./);
  assert.match(runningLine(server(), [map('a.iwd', 30e6)], browserRate), /from this server, at least 1 minute each\.$/);
});

test('the rotation keeps its order, holds a map once and is never empty', async () => {
  const where = browser(), {hosting, id} = await saved(where), rotation = () => where.list()[0].maps.map(map => map.slice(3)).join(' ');
  hosting.select(id);
  hosting.addMap('mp_rhine');
  hosting.addMap('mp_rhine');
  hosting.addMap('mp_x;quit');
  assert.equal(rotation(), 'toujane carentan burgundy rhine');
  assert.equal(hosting.moveMap('mp_toujane', 2), 2);
  assert.equal(rotation(), 'carentan burgundy toujane rhine');
  assert.equal(hosting.moveMap('mp_rhine', 0), 0);
  assert.equal(rotation(), 'rhine carentan burgundy toujane');
  for (const [map, place] of [['mp_rhine', -1], ['mp_rhine', 0], ['mp_toujane', 4], ['mp_decoy', 1]]) assert.equal(hosting.moveMap(map, place), null);
  for (const map of ['mp_rhine', 'mp_carentan', 'mp_burgundy', 'mp_toujane']) hosting.removeMap(map);
  assert.equal(rotation(), 'toujane');
});

test('a mod brings its game types and takes them with it', async () => {
  const where = browser(), {hosting, id} = await saved(where);
  hosting.state.contents[id] = [{kind: 'mod', name: 'northwind', maps: [], gameTypes: ['hold'], names: new Map()}];
  hosting.chooseMod('northwind');
  hosting.update(id, {gameType: 'hold'});
  assert.deepEqual([where.list()[0].mod, where.list()[0].gameType], ['northwind', 'hold']);
  // The files are read after the list: a later visit keeps the choice until then.
  assert.equal(where.tab().hosting.state.servers[0].gameType, 'hold');
  hosting.chooseMod('');
  assert.deepEqual([where.list()[0].mod, where.list()[0].gameType], ['', 'tdm']);
  hosting.update(id, {gameType: 'ctf'});
  hosting.chooseMod('northwind');
  assert.equal(where.list()[0].gameType, 'ctf');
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
  // And the page takes every password the launcher does.
  const fits = /passwordFits\(password\) \{\s*return [^/]*(\/.*\/)\.test/.exec(read('src/web/game_host.js'))[1];
  let taken = 0;
  for (let code = 0; code < 300; code++) {
    const password = 'a' + String.fromCharCode(code) + 'b';
    if (passwordFits(password)) taken++;
    assert.equal(passwordFits(password), new RegExp(fits.slice(1, -1)).test(password), 'character ' + code);
  }
  assert.equal(taken, 94 - 3);
  assert.equal(passwordFits('a'.repeat(32)), true);
  assert.equal(passwordFits('a'.repeat(33)), false);
  assert.deepEqual(page, hostEngines.map(engine => engine === 'original' ? 'stock' : engine));
  assert.deepEqual(relay, page);
});
