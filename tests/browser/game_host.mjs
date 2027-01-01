import {test} from 'node:test';
import {readFileSync} from 'node:fs';
import {runInNewContext} from 'node:vm';
import assert from 'node:assert/strict';

const source = readFileSync(new URL('../../src/web/game_host.js', import.meta.url), 'utf8');
const status = (fields = '\\mapname\\mp_toujane\\g_gametype\\tdm\\sv_maxclients\\12\\sv_hostname\\^1Maple') =>
  'statusResponse\n' + fields + '\n0 0 "somebody"\n';
const latin1 = text => Uint8Array.from(text, c => c.charCodeAt(0));
const settle = async () => { for (let i=0; i<20; ++i) await Promise.resolve(); };

function host(t, {edition = 'stock', listing = 'stock,cod2x', available = true, origin = 'https://game.example/cod2.html',
                  rotation = true, opening, notice, start, archives} = {}) {
  t.mock.timers.enable({apis:['setTimeout']});
  const shared = [], lines = [], kicks = [], closed = [], states = [], rooms = [], places = [];
  let asked = 0;
  let fields, answering = true, roster = ['0 0 1 5 0 ^2Host', '1 71 0 10 48 Blue'];
  const transport = {
    hostRoom: async options => {
      rooms.push({...options});
      if (opening) return opening(transport);
      return {address:'198.51.100.1:28961', listed:options.listed, files:'https://game.example/match/files/abc'};
    },
    offerFiles: async files => [...files.keys()].filter(name => !name.includes('iw_')),
    close: code => closed.push(code), probeRoom() {},
    askServer: async () => { ++asked; return answering ? status(fields) : null; },
  };
  const requests = [];
  const Host = runInNewContext(source + '\nCoD2GameHost', {
    URL, AbortSignal, setTimeout, clearTimeout, location:new URL(origin),
    fetch: async (url, options) => {
      requests.push([String(url), options.method]);
      return {status:available ? 204 : 404, headers:new Headers(available ? {'X-CoD2-Matches':'1', 'X-CoD2-Listing':listing} : {})};
    },
  });
  const control = new Host({transport, edition, notice, start, link:address => 'https://game.example/index.html#join=' + address,
    command:line => { lines.push(line); Promise.resolve().then(() => { if (roster) control.reported(rotation, latin1(roster.map(row => row + '\n').join(''))); }); },
    kickPlayer:(...player) => kicks.push(player), matchAddress:(...ip) => places.push([control.state.phase, ...ip]),
    matchFiles:(...words) => shared.push(words), archives, changed:state => states.push(state)});
  return {control, transport, shared, lines, kicks, places, answer:value => { answering = value; }, closed, asked:() => asked, password:() => { fields = '\\sv_maxclients\\12\\pswrd\\1'; }, states, rooms, requests, Host, players:rows => { roster = rows; },
    tick: async ms => { t.mock.timers.tick(ms); await settle(); }};
}

test('a server that starts in the tab can be opened, and nothing is opened by itself', async t => {
  const {control, rooms, requests, lines, places} = host(t);
  await control.serverRunning(true);
  assert.deepEqual(requests, [['https://game.example/match', 'HEAD']]);
  assert.equal(control.state.phase, 'closed');
  assert.equal(control.state.listing, true);
  assert.deepEqual([rooms.length, lines.length], [0, 0]);
  await control.open(true);
  await settle();
  assert.deepEqual(rooms, [{edition:'stock', listed:true}]);
  const {phase, address, link, listed, rotation} = control.state;
  assert.deepEqual({phase, address, link, listed, rotation}, {phase:'open', address:'198.51.100.1:28961',
    link:'https://game.example/index.html#join=198.51.100.1:28961', listed:true, rotation:true});
  // The game knows where players in other browsers come from before anybody can join.
  assert.deepEqual(places, [['opening', 198, 51, 100, 1]]);
  // A map change reports the server again. The match stays as it is.
  await control.serverRunning(true);
  assert.equal(requests.length, 1);
  assert.equal(control.state.phase, 'open');
});

test('the game sends players to the relay for the files that it passes on, and only while the match is open', async t => {
  const files = new Map([['main/a.iwd', {size:9}], ['main/iw_01.iwd', {size:9}], ['mod/b.iwd', {size:9}]]);
  for (const [archives, last] of [[async () => files, ['https://game.example/match/files/abc', 'main/a.iwd\nmod/b.iwd']],
    [async () => new Map()], [async () => { throw Error('gone'); }], [undefined]]) {
    const {control, shared} = host(t, {archives});
    await control.serverRunning(true);
    assert.deepEqual(shared, []);
    await control.open(false);
    await settle();
    assert.deepEqual(shared, last ? [last] : []);
    control.stop();
    assert.deepEqual(shared.slice(1), last ? [['', '']] : []);
    t.mock.timers.reset();
  }
});

test('a saved server gives its archives under the names that players ask for', async () => {
  const Server = runInNewContext(source + '\nCoD2HostedServer', {});
  const server = new Server({files:{'main/a.iwd':'1', 'mod/B.IWD':'2', 'main/server.cfg':'3', 'mod/maps/x.iwd':'4'}},
    {scope:'', storage:{read:async name => ({name})}});
  assert.deepEqual([...await server.archives()].map(([path, {name}]) => [path, name]), [['main/a.iwd', '1'], ['mod/B.IWD', '2']]);
});

test('hosting is offered only where the site can do it', async t => {
  for (const options of [{available:false}, {origin:'http://127.0.0.1:18743/cod2.html'}]) {
    const {control} = host(t, options);
    await control.serverRunning(true);
    assert.equal(control.state.phase, 'none');
    await control.open(true);
    assert.equal(control.state.phase, 'none');
    t.mock.timers.reset();
  }
  // A site without a public list never promises one.
  for (const listing of ['', 'cod2x']) {
    const {control, rooms} = host(t, {listing});
    await control.serverRunning(true);
    assert.equal(control.state.listing, false);
    await control.open(true);
    assert.deepEqual(rooms, [{edition:'stock', listed:false}]);
    assert.equal(control.state.listed, false);
    t.mock.timers.reset();
  }
  // Nobody can join a server of an edition the relay refuses. The panel says so.
  {
    const {control, rooms} = host(t, {edition:'other', listing:'stock,cod2x,other'});
    await control.serverRunning(true);
    const {phase, available, listing} = control.state;
    assert.deepEqual({phase, available, listing}, {phase:'closed', available:false, listing:false});
    await control.open(false);
    assert.deepEqual([rooms.length, control.state.phase], [0, 'closed']);
    t.mock.timers.reset();
  }
  // export-begin: codx
  // A CoD2x server opens as one, and is listed only where CoD2x has a list.
  for (const [listing, listed] of [['stock,cod2x', true], ['stock', false]]) {
    const {control, rooms} = host(t, {edition:'cod2x', listing});
    await control.serverRunning(true);
    assert.deepEqual([control.state.available, control.state.listing], [true, listed]);
    await control.open(true);
    assert.deepEqual(rooms, [{edition:'cod2x', listed}]);
    t.mock.timers.reset();
  }
  // export-end
});

test('a host learns that the key server keeps new players out, and when it is over', async t => {
  const {control, transport, states, tick} = host(t);
  let answer = 'answers';
  const asked = [];
  transport.keyServer = async address => { asked.push(address); return answer; };
  await control.serverRunning(true);
  await control.open(false);
  await settle();
  const polls = async n => { for (let i=0; i<n; ++i) await tick(3000); };
  await polls(3);
  assert.deepEqual([asked, control.state.keysSilent], [['198.51.100.1:28961'], false]);
  answer = 'silent';
  await polls(3);
  assert.equal(control.state.keysSilent, false);
  await polls(1);
  assert.equal(control.state.keysSilent, true);
  // The same answer again tells the page nothing new.
  await polls(4);
  assert.equal(states.filter((state, i) => i && state.keysSilent !== states[i - 1].keysSilent).length, 1);
  // It answers late, or the relay can't be asked. Either way nobody knows of a silence.
  for (const known of ['answers', undefined]) {
    answer = known;
    await polls(4);
    assert.equal(control.state.keysSilent, false);
    answer = 'silent';
    await polls(4);
    assert.equal(control.state.keysSilent, true);
  }
  // Nobody else can join any more, whatever the key server does, and whatever the relay still says about it.
  let late;
  answer = new Promise(resolve => { late = resolve; });
  await polls(4);
  control.stop();
  late('silent');
  await settle();
  assert.deepEqual([control.state.phase, control.state.keysSilent], ['closed', false]);
  const before = asked.length;
  await polls(8);
  assert.equal(asked.length, before);
});

// export-begin: app
test('while the key server is silent the bar and the title of the sheet both say that nobody new can join', async () => {
  const {whoCanJoin} = await import('../../src/web/launcher/src/lib/key-silence.ts');
  const silent = 'Nobody new can join right now';
  assert.deepEqual(whoCanJoin(true), {bar:silent, title:silent});
  for (const state of [false, undefined])
    assert.deepEqual(whoCanJoin(state), {bar:'Others can join', title:'Others can join this match'});
  const panel = readFileSync(new URL('../../src/web/launcher/src/components/host-panel.tsx', import.meta.url), 'utf8');
  assert.match(panel, /<Head title=\{whoCanJoin\(state\.keysSilent\)\.title\}>/);
  assert.match(panel, /whoCanJoin\(state\.keysSilent\)\.bar/);
});
// export-end

// export-begin: codx
test('a CoD2x match lets players in without the key server, so its host hears nothing of it', async t => {
  const {control, transport, tick} = host(t, {edition:'cod2x'});
  let asked = 0;
  transport.keyServer = async () => { ++asked; return 'silent'; };
  await control.serverRunning(true);
  await control.open(false);
  for (let i=0; i<12; ++i) await tick(3000);
  assert.deepEqual([asked, control.state.keysSilent, control.state.phase], [0, false, 'open']);
});
// export-end

test('the player list follows the game, with its own places', async t => {
  const {control, players, tick, asked, answer} = host(t);
  players(['0 0 1 5 0 ^2Host', '2 -71 0 -10 48 ^3Blue', '5 9 0 0 999 J\u00f6rg', '7 8 0 1 2 ', 'broken', '3 1 2 0 0 x']);
  await control.serverRunning(true);
  await control.open(false);
  await settle();
  const {status} = control.state;
  assert.deepEqual([status.name, status.map, status.mode, status.limit], ['Maple', 'mp_toujane', 'tdm', 12]);
  const shown = () => Array.from(control.state.players, ({id, session, name, host, score, ping}) => [id, session, name, host, score, ping]);
  assert.deepEqual(shown(), [[0, 0, 'Host', true, 5, 0], [2, -71, 'Blue', false, -10, 48], [5, 9, 'J\u00f6rg', false, 0, 999],
    [7, 8, 'Player 8', false, 1, 2]]);
  players(['0 0 1 5 0 ^2Host']);
  await tick(3000);
  assert.equal(shown().length, 1);
  // A map that is loading does not answer. The last list stays.
  players(null);
  answer(false);
  await tick(3000);
  assert.deepEqual([shown().length, control.state.status.limit], [1, 12]);
  // Once before it was opened, then every three seconds.
  assert.equal(asked(), 4);
});

test('when nobody can reach the server any more, its players leave their places at once', async t => {
  const {control, players, lines, tick} = host(t);
  players(['0 0 1 5 0 Host', '2 -71 0 0 48 Blue', '3 9 0 0 50 Red']);
  await control.serverRunning(true);
  for (const end of ['stop', 'disconnected']) {
    await control.open(false);
    await settle();
    lines.length = 0;
    control[end]();
    await settle();
    assert.deepEqual(lines, ['', 'clientkick 2', 'clientkick 3'], end);
    await tick(3000);
    assert.equal(lines.length, 3);
  }
});

test('a page that is left closes its match, and tells so when it comes back', async t => {
  const {control, closed} = host(t);
  await control.serverRunning(true);
  control.leave();
  assert.deepEqual([control.state.phase, closed.length], ['closed', 0], 'a match that nobody else can join goes on');
  await control.open(false);
  await settle();
  control.leave();
  assert.equal(closed.length, 1);
  assert.deepEqual([control.state.phase, control.state.notice], ['none', 'away']);
  await control.serverRunning(false);
  assert.deepEqual([control.state.notice, closed.length], ['away', 1]);
  control.dismiss();
  assert.equal(control.state.notice, '');
  // The next match starts without it.
  await control.serverRunning(true);
  assert.deepEqual([control.state.phase, control.state.notice], ['closed', '']);
});

test('every player but the host can be kicked, whatever the name', async t => {
  const {control, players, tick, kicks, lines} = host(t);
  const names = ['a;b', 'say "hi"', 'J\u00f6rg', 'all', 'Same', '^1same', '//', '', ' ', 'x\\y', '3', 'Host'];
  players(['0 0 1 5 0 Host', ...names.map((name, i) => `${i + 2} ${100 + i} 0 0 40 ${name}`)]);
  await control.serverRunning(true);
  await control.open(false);
  await settle();
  assert.equal(control.state.players.length, names.length + 1);
  for (const {id, session} of control.state.players) control.kick(id, session);
  assert.deepEqual(kicks, names.map((_, i) => [i + 2, 100 + i]));
  assert(lines.every(line => line === ''), 'no name ever reaches the console');
  // The player left between the list and the click, or somebody else has the place.
  kicks.length = 0;
  const [, left, replaced] = control.state.players;
  players(['0 0 1 5 0 Host', `${replaced.id} 999 0 0 40 New`]);
  await tick(3000);
  control.kick(left.id, left.session);
  control.kick(replaced.id, replaced.session);
  assert.deepEqual(kicks, []);
  control.kick(replaced.id, 999);
  assert.deepEqual(kicks, [[replaced.id, 999]]);
});

test('the game itself compares the place and the connection before it kicks', () => {
  const engine = readFileSync(new URL('../../src/web/host_main_loop.c', import.meta.url), 'utf8');
  const kick = engine.slice(engine.indexOf('static void Web_Kick('), engine.indexOf('static void Web_OnGameThread('));
  const check = kick.indexOf('cl->challenge != kick.challenge'), run = kick.indexOf('tempBanClient %i');
  assert(check > 0 && run > check);
  assert.match(kick, /cl->state <= 1 \|\|/);
  assert.match(kick, /NA_LOOPBACK\) return;/);
  const table = readFileSync(new URL('../../src/PC/server_mp/sv_ccmds_mp.c', import.meta.url), 'utf8');
  assert.match(table, /"tempBanClient", \(void \(\*\)\(void\)\)SV_TempBanNum_f/);
});

test('Next Map is a line for the game itself, whatever the admin password is', async t => {
  const {control, lines, kicks} = host(t);
  await control.serverRunning(true);
  await control.open(false);
  await settle();
  control.nextMap();
  assert.deepEqual(lines, ['', 'map_rotate']);
  assert.doesNotMatch(source, /rcon/);
  control.stop();
  control.nextMap();
  control.kick(1, 71);
  assert.deepEqual([lines, kicks.length], [['', 'map_rotate', ''], 0], 'only the last report is asked for');
});

test('a password reaches the game before anybody can join, and only as one word', async t => {
  let opened;
  const {control, lines, password, tick} = host(t, {opening:async () => {
    opened = [...lines];
    password();
    return {address:'198.51.100.1:28961', listed:false};
  }});
  await control.serverRunning(true);
  await settle();
  assert.equal(control.state.locked, false);
  for (const wrong of ['two words', 'a"b', 'a;quit', 'a\\b', 'a\nquit', 'p\u00e4ss', 'x'.repeat(33), null]) {
    await control.open(false, wrong);
    assert.deepEqual([control.state.phase, lines.length], ['closed', 0]);
  }
  await control.open(false, 'scrim-night!');
  assert.deepEqual(opened, ['set g_password "scrim-night!"']);
  assert.equal(control.state.locked, true);
  await tick(3000);
  assert.equal(control.state.locked, true);
  control.stop();
  assert.equal(control.state.locked, true);
  // Opened again without a new one, the server keeps its password.
  lines.length = 0;
  await control.open(false);
  assert.deepEqual(opened, []);
  assert.equal(control.state.locked, true);
});

test('a server that had a password before it was opened says so', async t => {
  const {control, password} = host(t);
  password();
  await control.serverRunning(true);
  await settle();
  assert.deepEqual([control.state.phase, control.state.locked], ['closed', true]);
});

test('the notice after a reload goes once it was read, or when a new server starts', async t => {
  const {control} = host(t, {notice:'reloaded'});
  assert.deepEqual([control.state.phase, control.state.notice], ['none', 'reloaded']);
  control.dismiss();
  assert.equal(control.state.notice, '');
  t.mock.timers.reset();
  const again = host(t, {notice:'reloaded'});
  await again.control.serverRunning(true);
  assert.deepEqual([again.control.state.phase, again.control.state.notice], ['closed', '']);
});

test('a server with one map has no next map', async t => {
  const {control, lines, tick} = host(t, {rotation:false});
  await control.serverRunning(true);
  await control.open(false);
  await settle();
  assert.equal(control.state.rotation, false);
  control.nextMap();
  await tick(5000);
  assert(lines.length && lines.every(line => line === ''));
});

test('each way a match closes says so, and the game goes on', async t => {
  const {control, closed, asked, tick} = host(t);
  const open = async () => { await control.open(false); await settle(); assert.equal(control.state.phase, 'open'); };
  await control.serverRunning(true);
  await open();
  control.stop();
  assert.deepEqual([control.state.phase, control.state.notice, control.state.address, control.state.link], ['closed', 'stopped', '', '']);
  await open();
  assert.equal(control.state.notice, '');
  control.disconnected();
  assert.deepEqual([control.state.phase, control.state.notice], ['closed', 'lost']);
  await open();
  control.serverRunning(false);
  assert.equal(control.state.phase, 'none');
  assert.deepEqual(closed, [1000, undefined, 4001]);
  const before = asked();
  await tick(10000);
  assert.equal(asked(), before);
  control.disconnected();
  control.stop();
  assert.equal(control.state.phase, 'none');
});

test('a refused opening says why and can be tried again', async t => {
  let reason = 'busy';
  const {control, closed} = host(t, {opening:async transport => { transport.roomProblem = reason; throw Error('closed'); }});
  await control.serverRunning(true);
  for (const problem of ['busy', 'limit', 'offline', undefined]) {
    reason = problem;
    await control.open(true);
    assert.deepEqual([control.state.phase, control.state.problem], ['closed', problem || 'offline']);
  }
  assert.deepEqual(closed, []);
});

test('a server that ends while its match opens leaves nothing behind', async t => {
  let finish;
  const {control, closed} = host(t, {opening:() => new Promise(done => { finish = done; })});
  await control.serverRunning(true);
  const opening = control.open(true);
  assert.equal(control.state.phase, 'opening');
  control.serverRunning(false);
  finish({address:'198.51.100.1:28961', listed:true});
  await opening;
  assert.equal(control.state.phase, 'none');
  assert.deepEqual(closed, [4001]);
});

test('Next Map changes the map once for a double click', async t => {
  const {control, lines, tick} = host(t);
  await control.serverRunning(true);
  await control.open(true);
  await settle();
  await tick(600);
  control.nextMap();
  control.nextMap();
  assert.equal(control.state.rotating, true);
  for (let i=0; i<10; ++i) await tick(600);
  assert.equal(lines.filter(line => line === 'map_rotate').length, 1);
  assert.equal(control.state.rotating, false);
});

// export-begin: app
test('the pages over the game never scroll, because a scroll bar that takes room keeps itself there', () => {
  const main = readFileSync(new URL('../../src/web/launcher/src/main.tsx', import.meta.url), 'utf8');
  const pages = main.split(/query\.has\("(?:host|start)"\)/).slice(1);
  assert.equal(pages.length, 2);
  for (const page of pages) assert.match(page.split('root.render')[0], /documentElement\.classList\.add\([^)]*"overflow-hidden"/);
});
// export-end

function panel(phase = 'closed') {
  const frames = [], updates = [], calls = [], classes = new Set(), style = new Map();
  let load, actions, free = true, menu = true, closed = 0;
  const control = {state:{phase}};
  for (const name of ['open', 'stop', 'nextMap', 'kick', 'serverRunning', 'dismiss']) control[name] = (...values) => calls.push([name, ...values]);
  const Panel = runInNewContext(source + '\nCoD2HostPanel', {URL, document:{
    body:{append:frame => frames.push(frame)},
    createElement:() => ({addEventListener:(_name, fn) => { load = fn; }, remove() { this.removed = true; },
      style:{setProperty:(name, value) => style.set(name, value)},
      classList:{toggle:(name, on) => on ? classes.add(name) : classes.delete(name)},
      contentWindow:{cod2Host:{connect:given => { actions = given; }, update:state => updates.push(state)}}}),
  }});
  const view = new Panel({home:'https://game.example/index.html#home', control, closed:() => ++closed, free:() => free, menu:() => menu,
    leave:url => calls.push(['leave', url])});
  return {view, control, frames, updates, calls, classes, style, load:() => load(), actions:() => actions,
    setFree:value => { free = value; }, setMenu:value => { menu = value; }, closed:() => closed};
}

test('the panel shows only while the mouse is free, or while its sheet is open', () => {
  const {view, control, frames, classes, style, load, actions, setFree, closed} = panel('none');
  view.show();
  assert.equal(frames.length, 0);
  control.state = {phase:'closed'};
  setFree(false);
  view.show();
  assert.equal(frames.length, 0);
  setFree(true);
  view.show();
  assert.equal(frames[0].src, 'https://game.example/index.html?host');
  load();
  actions().size(400.2, 76);
  assert.deepEqual([...style], [['--bar-width', '401px'], ['--bar-height', '76px']]);
  setFree(false);
  view.show();
  assert.equal(frames[0].hidden, true);
  setFree(true);
  view.show();
  actions().wide(true);
  assert(classes.has('wide'));
  // The match took the mouse while the sheet was open.
  setFree(false);
  view.show();
  assert.equal(frames[0].hidden, false);
  actions().wide(false);
  assert.deepEqual([frames[0].hidden, classes.has('wide'), closed()], [true, false, 1]);
  // The match ended under an open sheet.
  setFree(true);
  actions().wide(true);
  control.state = {phase:'none'};
  view.show();
  assert.deepEqual([frames[0].hidden, classes.has('wide'), frames.length], [true, false, 1]);
});

test('the panel passes on what the player chose, and a launcher without one changes nothing', () => {
  const {view, frames, updates, calls, load, actions} = panel();
  view.show();
  load();
  assert.deepEqual(updates.map(state => state.phase), ['closed']);
  actions().open(false, 'word');
  actions().kick(2, -9);
  actions().nextMap();
  actions().stop();
  assert.deepEqual(calls, [['open', false, 'word'], ['kick', 2, -9], ['nextMap'], ['stop']]);
  view.remove();
  view.show();
  assert.deepEqual(calls.at(-1), ['serverRunning', false]);
  assert(frames[0].removed && updates.length === 1);
  const old = panel();
  old.view.show();
  old.frames[0].contentWindow = {};
  old.load();
  old.view.show();
  assert(old.frames[0].removed && old.frames.length === 1);
});

test('the card about an ended server is ready before the connection is lost, and goes above everything', () => {
  const link = 'https://game.example/index.html#join=198.51.100.1:28961';
  const {view, frames, updates, calls, load, actions, setFree, closed} = panel('none');
  setFree(false);
  view.prepare();
  view.prepare();
  load();
  assert.deepEqual([frames.length, frames[0].hidden], [1, true]);
  view.serverEnded('offline', link);
  assert.equal(frames[0].hidden, false);
  assert.deepEqual({...updates.at(-1).ended}, {why:'offline', link});
  actions().wide(true);
  view.show();
  assert(view.wide, 'the game reports its menu while the card is open');
  actions().leave(true);
  actions().leave(false);
  assert.deepEqual(calls, [['leave', link], ['leave', undefined]]);
  actions().dismiss();
  actions().wide(false);
  assert.equal(frames[0].hidden, true);
  assert.equal(updates.at(-1).ended, null);
  assert(closed() >= 1);
  view.remove();
  view.serverEnded('host', link);
  view.prepare();
  assert.equal(frames.length, 1);
});

test('a failed start from the launcher shows in the middle of a match too, until it is read', () => {
  const {view, control, frames, setFree} = panel('closed');
  setFree(false);
  control.state = {phase:'closed', problem:'offline', startFailed:true};
  view.show();
  assert.equal(frames[0]?.hidden, false);
  control.state = {phase:'closed', problem:'offline', startFailed:false};
  view.show();
  assert.equal(frames[0].hidden, true);
});

test('the notice after a reload shows over the main menu only', () => {
  const {view, control, frames, setMenu} = panel('none');
  control.state = {phase:'none', notice:'reloaded'};
  setMenu(false);
  view.show();
  assert.equal(frames.length, 0);
  setMenu(true);
  view.show();
  assert.equal(frames[0].hidden, false);
  control.state = {phase:'none', notice:''};
  view.show();
  assert.equal(frames[0].hidden, true);
});

// export-begin: app
test('the panel has a line for every way a page can end its match, and none during a match', async t => {
  const {overLine} = await import('../../src/web/launcher/src/core/host-notice.ts');
  assert.equal(overLine({phase:'none', notice:''}), null);
  for (const notice of ['constructor', '__proto__', 'toString'])
    assert.equal(overLine({phase:'none', notice}), null);
  assert.match(overLine({phase:'none', notice:'reloaded'}), /page was reloaded/);
  const {control} = host(t);
  await control.serverRunning(true);
  await control.open(false);
  await settle();
  assert.equal(overLine(control.state), null);
  control.leave();
  assert.match(overLine(control.state), /you left this page/);
});
// export-end

const shell = readFileSync(new URL('../../src/web/shell.html', import.meta.url), 'utf8');
function gamePage({origin = 'https://game.example/', home = 'https://game.example/index.html?old=1#home', relay = null, cod2x = false,
                   reloaded, shared = false, saved} = {}) {
  const block = readFileSync(new URL('../../src/web/game_start.js', import.meta.url), 'utf8');
  const made = [], running = [], lines = [], left = [], notes = new Map(shared ? [['app:shared', '1']] : []);
  const place = new URL(origin);
  place.replace = url => left.push(url);
  const told = [];
  const context = {URL, gameLaunch:home && {home, scope:'app:', reloaded}, hostedHostRelay:relay, location:place,
    document:{getElementById:()=>({})}, serverStuck() {}, cod2HostedServer:saved, CoD2HostedServer:{told:scope => told.push(scope)},
    Module:{_cod2_web_command() {}, _cod2_web_kick:(...player) => lines.push(['kick', ...player]),
      _cod2_web_match_address:(...ip) => lines.push(['address', ...ip]), ccall:(name, _type, _types, args) => lines.push([name, ...args]),
      ...(cod2x ? {_cod2_set_local_identity() {}} : {})}, transport:{}, canvas:{focus() {}},
    sessionStorage:{getItem:key => notes.get(key) ?? null, setItem:(key, value) => notes.set(key, value), removeItem:key => notes.delete(key)},
    enableBackgroundHost() {}, connectionState:8, input:{wantsMouse:false}, acceptsGameInput:() => true, leavingPage:false, leavingFor:undefined,
    CoD2GameHost:class { constructor(options) { made.push(options); } serverRunning(value) { running.push(value); } },
    CoD2HostPanel:class { constructor(options) { Object.assign(this, options); } show() {} }};
  const start = runInNewContext(block + '\nGameStart.matchHost(globalThis, () => leavingPage, enableBackgroundHost)', context);
  start.prepareHosting();
  return {made, running, lines, left, notes, told, context, start};
}

test('the game page hands its server lines to the game and links to the address', async () => {
  const first = gamePage();
  first.made[0].command('map_rotate');
  first.made[0].kickPlayer(3, -71);
  first.made[0].matchAddress(198, 51, 100, 1);
  assert.deepEqual(first.lines, [['cod2_web_command', 'map_rotate'], ['kick', 3, -71], ['address', 198, 51, 100, 1]]);
  assert.equal(first.made[0].edition ?? 'stock', 'stock');
  // export-begin: codx
  assert.equal(gamePage({cod2x:true}).made[0].edition, 'cod2x');
  // export-end
  assert.equal(first.made[0].link('198.51.100.1:28961'), 'https://game.example/index.html#join=198.51.100.1:28961');
  await first.start.localServerState(true);
  await first.start.localServerState(false);
  assert.deepEqual(first.running, [true, false]);
  const {free, menu} = first.context.cod2HostPanel;
  assert.deepEqual([free(), menu()], [true, false]);
  first.context.input.wantsMouse = true;
  assert.equal(free(), false);
  first.context.input.wantsMouse = false;
  first.context.connectionState = 0;
  assert.deepEqual([free(), menu()], [false, true]);
});

test('only opening a match shows a sharing error and a successful retry clears it', async () => {
  const {context,start,made}=gamePage();
  const notice={hidden:true};
  context.document={getElementById:id=>{assert.equal(id,'hostError');return notice;}};
  const failed=Promise.reject(Error('storage denied'));
  failed.catch(()=>{});
  context.cod2HostPanel.control.serverRunning=()=>failed;
  await start.localServerState(true);
  assert.equal(notice.hidden,false);
  assert.match(notice.textContent,/Could not share/);
  made[0].changed({phase:'open'});
  assert.equal(notice.hidden,true,'open');

  await start.localServerState(false);
  assert.equal(notice.hidden,true);
});

test('a page that has its own hosting relay, no launcher or no HTTPS hosts nothing for others', () => {
  for (const options of [{relay:'ws://127.0.0.1/host'}, {home:null}, {origin:'http://127.0.0.1:18743/'}])
    assert.equal(gamePage(options).made.length, 0);
});

test('only a reload of a shared match brings the notice, once', () => {
  for (const [options, notice] of [[{shared:true, reloaded:true}, 'reloaded'], [{shared:true}, ''], [{reloaded:true}, '']]) {
    const {made, notes, context} = gamePage(options);
    assert.equal(made[0].notice, notice);
    assert.equal(notes.size, 0);
    made[0].changed({phase:'open'});
    assert.deepEqual([...notes], [['app:shared', '1']]);
    // The match ends with the page. That is the reload to tell about.
    context.leavingPage = true;
    made[0].changed({phase:'none'});
    assert.equal(notes.size, 1);
    context.leavingPage = false;
    made[0].changed({phase:'closed'});
    assert.equal(notes.size, 0);
  }
});

test('a server started in the launcher opens by itself, and hears of its end from the page', async () => {
  const running = [], saved = {server:{listed:true}, running:value => running.push(value)};
  const {made, start, context, told} = gamePage({saved});
  assert.deepEqual({...made[0].start}, {listed:true});
  assert.equal(gamePage().made[0].start, null);
  await start.localServerState(true);
  await start.localServerState(false);
  context.leavingPage = true;
  await start.localServerState(false);
  assert.deepEqual(running, [true, false]);
  assert.deepEqual(told, []);
  assert.deepEqual(gamePage({shared:true, reloaded:true}).told, ['app:']);
});

test('a start from the launcher opens the match once, with the reach the player chose', async t => {
  const {control, rooms, lines, states} = host(t, {start:{listed:true}});
  await control.serverRunning(true);
  assert.deepEqual(rooms, [{edition:'stock', listed:true}]);
  assert.equal(control.state.phase, 'open');
  assert(!states.some(state => state.startFailed));
  assert(!lines.some(line => line.includes('g_password')), 'its password is in the settings the game has read');
  // The next match in this tab is the player's own business.
  await control.serverRunning(false);
  await control.serverRunning(true);
  assert.deepEqual([rooms.length, control.state.phase], [1, 'closed']);
});

test('a start that nobody else can reach says so until it is read, and can be tried again', async t => {
  for (const [options, problem] of [[{available:false}, 'offline'], [{opening:transport => { transport.roomProblem = 'limit'; throw Error('full'); }}, 'limit']]) {
    const {control, rooms} = host(t, {...options, start:{listed:true}});
    await control.serverRunning(true);
    const {phase, problem:why, startFailed, wanted, available} = control.state;
    assert.deepEqual({phase, why, startFailed, wanted, available}, {phase:'closed', why:problem, startFailed:true, wanted:true, available:true});
    control.dismiss();
    assert.equal(control.state.startFailed, false);
    const before = rooms.length;
    await control.open(true);
    assert.equal(rooms.length, before + 1);
    // Asked for in the game: its own sheet is open already.
    assert.equal(control.state.startFailed, false);
    t.mock.timers.reset();
  }
});

const Hosted = (over = {}) => {
  const notes = new Map(), shared = new Map(), logs = [], locks = [];
  const store = map => ({getItem:key => map.get(key) ?? null, setItem:(key, value) => map.set(key, value), removeItem:key => map.delete(key)});
  const kind = runInNewContext(source + '\nCoD2HostedServer', {Uint8Array, setTimeout:() => 1, clearTimeout() {}, sessionStorage:store(notes), localStorage:store(shared),
    navigator:{locks:{request:async (name, options, task) => { locks.push([name, options.ifAvailable]); return task(over.taken ? null : {}); }}}});
  const saved = {id:'a1', name:'LAN night', config:'set sv_hostname "J\u00f6rg \u2019"\n', mod:'league', listed:false, secrets:['mapletree7'], names:{prf:'Proof Deathmatch'},
    files:{'main/old_mill.iwd':'0'.repeat(36), 'league/sub/z.iwd':'1'.repeat(36)}, ...over.saved};
  const server = kind.read(over.text ?? JSON.stringify(saved), {scope:'app:', storage:{directory:'hosting',
    keepLog:id => ({write:async text => logs.push([id, text]), close:() => { ++server.closed; }})}});
  if (server) server.closed = 0;
  return {kind, server, notes, shared, logs, locks};
};

test('a saved server gets its own folder in the game, its settings only in memory', () => {
  const {server} = Hosted(), made = [], links = [], written = [];
  server.mount({mkdirTree:path => made.push(path), symlink:(...link) => links.push(link), writeFile:(...file) => written.push(file)});
  assert.deepEqual(links, [['/opfs/hosting/' + '0'.repeat(36), '/server/main/old_mill.iwd'], ['/opfs/hosting/' + '1'.repeat(36), '/server/league/sub/z.iwd']]);
  links.length = 0;
  server.mount({mkdirTree() {}, writeFile() {}, symlink:(...link) => links.push(link)}, ['main/menus.iwd']);
  assert.deepEqual(links[0], ['/opfs/home/main/menus.iwd', '/server/main/menus.iwd']);
  // The game knows a saved server by its folder.
  assert.match(readFileSync(new URL('../../src/web/hosted_server.c', import.meta.url), 'utf8'), new RegExp('"' + server.constructor.folder + '"'));
  assert(made.includes('/server/main') && made.includes('/server/league/sub'));
  assert.equal(written.length, 1);
  assert.equal(written[0][0], '/server/main/unbound_server.cfg');
  assert.equal(Buffer.from(written[0][1]).toString('latin1'), 'set sv_hostname "J\u00f6rg ?"\n');
  // The game takes a file from the last of its folders that has it: fs_cdpath, fs_basepath, fs_homepath.
  const args = ['+set', 'fs_basepath', '/install', '+set', 'fs_homepath', '/opfs/home'], plain = [...args];
  server.into(args);
  assert.deepEqual(args, ['+set', 'fs_basepath', '/server', '+set', 'fs_homepath', '/opfs/home',
    '+set', 'fs_cdpath', '/install', '+set', 'fs_game', 'league', '+exec', 'unbound_server.cfg']);
  Hosted({saved:{mod:''}}).server.into(plain);
  assert(!plain.includes('fs_game'));
});

test('nothing that could leave its folder or start a command is read as a saved server', () => {
  const stored = '0'.repeat(36);
  for (const saved of [{mod:'a b'}, {mod:'a" +quit'}, {mod:'..'}, {id:'a/b'}, {files:{'../x.iwd':stored}}, {files:{'main/../../x':stored}},
    {files:{'main//x':stored}}, {files:{main:stored}}, {files:{'main/x.iwd':'../../home/x'}}, {secrets:'x'}, {names:null}, {names:{prf:1}}, {config:1}])
    assert.equal(Hosted({saved}).server, null, JSON.stringify(saved));
  for (const text of ['', 'null', '{}', '[]']) assert.equal(Hosted({text}).server, null);
});

test('the launcher learns how a server ended, and its log has no password', async () => {
  const first = Hosted();
  assert.equal(await first.server.claim(), true);
  assert.deepEqual(first.locks, [['cod2-hosting:a1', true]]);
  assert(first.shared.has('app:hosting-run'));
  assert.equal(first.notes.size, 0, 'a server that never ran has no end to tell about');
  first.server.running(true);
  assert.deepEqual(JSON.parse(first.notes.get('app:hosting-ended')), {id:'a1'});
  first.server.add('^1Server: ^7mp_toujane with mapletree7');
  first.server.add("Download failure while getting 'https://game.example/match/files/aB_c-1/main/mp_old.iwd'");
  first.server.running(false);
  assert.equal(first.notes.size, 0);
  assert.deepEqual(first.logs, [['a1', "Server: mp_toujane with •••\nDownload failure while getting 'https://game.example/match/files/•••/main/mp_old.iwd'\n"]]);
  assert.equal(first.server.closed, 1);
  // The player starts another match from the menu.
  first.server.running(true);
  first.server.add('later');
  first.server.failed();
  assert.deepEqual([first.notes.size, first.server.log.length], [0, 2]);

  const broken = Hosted();
  await broken.server.claim();
  broken.server.running(true);
  broken.server.failed();
  assert.deepEqual(JSON.parse(broken.notes.get('app:hosting-ended')), {id:'a1', error:true});
  broken.kind.told('app:');
  assert.equal(broken.notes.size, 1, 'an error is still to be told');
  const reloaded = Hosted();
  await reloaded.server.claim();
  reloaded.server.running(true);
  reloaded.kind.told('app:');
  assert.equal(reloaded.notes.size, 0);

  // The game came up without it. Before the game itself started, the page has its own words and the log is empty.
  const line = "Can't find map maps/mp/mp_Old_Mill.d3dbsp";
  for (const [launched, said, names, note] of [
    [false, [], {}, null], [true, ['Loading the map'], {}, {}], [true, [line], {}, {map:'mp_Old_Mill'}],
    [true, [line, "Can't find map maps/mp/mp_second.d3dbsp"], {mp_old_mill:'Old Mill'}, {map:'mp_Old_Mill', name:'Old Mill'}]]) {
    const {server, notes} = Hosted({saved:{names}});
    assert.equal(server.idle, false);
    await server.claim();
    server.launched = launched;
    said.forEach(text => server.add(text));
    assert.equal(server.idle, true);
    assert.deepEqual(JSON.parse(JSON.stringify(server.failed())), note && {start:true, ...note});
    assert.deepEqual(JSON.parse(notes.get('app:hosting-ended') ?? 'null'), note && {id:'a1', error:true, start:true, ...note});
    assert.deepEqual([server.idle, server.failed()], [false, null]);
  }
  // A later map. The engine stays at the end of the last one when it is missing, and ends the server over a damaged one.
  for (const [names, words] of [[{}, {map:'mp_Old_Mill'}], [{mp_old_mill:'Old Mill'}, {map:'mp_Old_Mill', name:'Old Mill'}]]) {
    const {server, notes} = Hosted({saved:{names}}), told = [];
    server.stuck = () => told.push(JSON.parse(JSON.stringify(server.failed())));
    await server.claim();
    server.launched = true;
    server.running(true);
    // Somebody typed a name.
    server.add(line);
    server.add('Setting map: mp_toujane.');
    server.add(line);
    assert.deepEqual(told, []);
    server.add('Setting map: mp_Old_Mill.');
    server.add(line);
    assert.deepEqual([told, JSON.parse(notes.get('app:hosting-ended'))], [[words], {id:'a1', error:true, ...words}]);
  }
  const wrong = '\x15Map maps/mp/mp_broken.d3dbsp has the wrong version number.', logged = 'ERROR: Map maps/mp/mp_broken.d3dbsp has the wrong version number.\n';
  for (const [ran, map, words] of [[true, 'mp_broken', {map:'mp_broken', damaged:true}], [false, 'mp_broken', {start:true, map:'mp_broken', damaged:true}], [true, '', null]]) {
    const {server, notes, logs} = Hosted();
    await server.claim();
    server.launched = true;
    if (ran) server.running(true);
    server.broke(wrong, map);
    if (map) assert.deepEqual(JSON.parse(JSON.stringify(server.failed(ran ? 'It stopped.' : wrong))), words);
    // Any other error: the game shows its own menu with it, and Hosting says the rest.
    else server.running(false);
    assert.deepEqual([JSON.parse(notes.get('app:hosting-ended')), logs], [{id:'a1', error:true, ...words}, [['a1', logged]]]);
  }
  // A map that was missing at the start and one that ran: a crash much later has nothing to do with the first.
  const other = Hosted();
  await other.server.claim();
  other.server.launched = true;
  other.server.add(line);
  other.server.running(true);
  assert.equal(other.server.failed(), null);
  assert.deepEqual(JSON.parse(other.notes.get('app:hosting-ended')), {id:'a1', error:true});

  const damaged = Hosted();
  await damaged.server.claim();
  damaged.server.launched = true;
  damaged.server.failed('Error during initialization:\nA damaged map, mapletree7');
  assert.deepEqual(damaged.logs, [['a1', 'Error during initialization:\nA damaged map, •••\n']]);
  // The first map: the engine loads it before it says that a server runs.
  const beginning = Hosted();
  await beginning.server.claim();
  beginning.server.launched = true;
  assert.deepEqual(JSON.parse(JSON.stringify(beginning.server.failed('Error during initialization:\nMap maps/mp/mp_broken.d3dbsp has the wrong version number.\n'))),
    {start:true, map:'mp_broken', damaged:true});
  assert(beginning.server.broken);
  // A map that is missing later, and a server that its player ended.
  const played = Hosted();
  await played.server.claim();
  played.server.launched = true;
  played.server.running(true);
  assert.equal(played.server.idle, false);
  played.server.add(line);
  played.server.running(false);
  assert.deepEqual([played.server.idle, played.server.failed(), played.notes.size], [false, null, 0]);

  const left = Hosted();
  await left.server.claim();
  left.server.running(true);
  let free = 0;
  left.server.release = () => { ++free; };
  left.server.add('last line');
  left.server.leave();
  assert.deepEqual([free, left.notes.size, left.logs.length], [1, 1, 1], 'the launcher still tells about a reload');

  const taken = Hosted({taken:true});
  assert.equal(await taken.server.claim(), false);
  taken.server.failed();
  assert.equal(taken.notes.size, 0);
  const long = Hosted();
  for (let line = 0; line < 2100; line++) long.server.add('line ' + line);
  assert.deepEqual([long.server.log.length, long.server.log[0]], [2000, 'line 100']);
});

// A browser's database that takes its time, and a page that can go away: what is still waited for then never
// comes, and a change that is not committed is dropped.
const lateDatabase = () => {
  const stored = new Map(), waiting = [], pages = [];
  let opened = 0;
  const open = page => {
    const request = {};
    waiting.push(() => {
      if (page.gone) return;
      ++opened;
      const db = {close() { db.closed = true; }, transaction() {
        if (db.closed) throw new DOMException('closed', 'InvalidStateError');
        const changes = [], work = {error:null};
        const finish = () => { while (changes.length) changes.shift()(); };
        waiting.push(() => { if (!page.gone) { finish(); work.oncomplete?.(); } });
        return Object.assign(work, {commit:finish, objectStore:() => ({
          put:(value, key) => changes.push(() => stored.set(key, value)),
          get:key => { const get = {}; waiting.push(() => { get.result = stored.get(key); get.onsuccess?.(); }); return get; }})});
      }};
      page.databases.push(db);
      request.result = db;
      request.onsuccess();
    });
    return request;
  };
  return {stored, opened:() => opened,
    async answer() {
      for (let turn = 0; turn < 20; ++turn) {
        await new Promise(resolve => setImmediate(resolve));
        for (const next of waiting.splice(0)) next();
      }
    },
    page() {
      const page = {gone:false, databases:[]};
      pages.push(page);
      page.Cod2Fs = runInNewContext(readFileSync(new URL('../../src/web/cod2_fs.js', import.meta.url), 'utf8') + '\nCod2Fs',
        {indexedDB:{open:() => open(page)}, navigator:{}, crypto, DOMException, Uint8Array});
      return page;
    }};
};
const lateHosted = async () => {
  const database = lateDatabase(), page = database.page(), {kind, server:{server:saved}} = Hosted();
  const server = kind.read(JSON.stringify(saved), {scope:'app:', storage:page.Cod2Fs.hosted});
  await server.claim();
  server.running(true);
  await database.answer();
  return {database, page, server, log:() => database.stored.get('hosted-log:a1')};
};

test('the last lines of the log are stored although the page is gone at once', async () => {
  const {database, page, server, log} = await lateHosted();
  server.add('first');
  server.save();
  await database.answer();
  assert.equal(log(), 'first\n');
  server.add('last');
  server.leave();
  page.gone = true;
  await database.answer();
  assert.equal(log(), 'first\nlast\n');
  assert.equal(database.opened(), 1);
});

test('the log gives way to another page and goes on afterwards', async () => {
  const {database, page, server, log} = await lateHosted();
  page.databases[0].onversionchange();
  assert(page.databases[0].closed);
  server.add('one');
  server.save();
  server.add('two');
  server.save();
  await database.answer();
  assert.deepEqual([log(), database.opened()], ['one\ntwo\n', 2]);
  // The browser closed it by itself.
  page.databases[1].closed = true;
  page.databases[1].onclose();
  server.add('three');
  server.running(false);
  await database.answer();
  assert.deepEqual([log(), database.opened()], ['one\ntwo\nthree\n', 3]);
  assert(page.databases[2].closed);
  // Leaving after the end needs no database again.
  server.leave();
  await database.answer();
  assert.equal(database.opened(), 3);
});

test('leaving from a card closes the game first, so that the profile is saved', async () => {
  const link = 'https://game.example/index.html#join=198.51.100.1:28961';
  const {context, lines, left} = gamePage();
  context.cod2HostPanel.leave(link);
  assert.deepEqual([lines, left, context.leavingFor], [[['cod2_web_command', 'quit']], [], link]);
  const moved = [];
  await runInNewContext(readFileSync(new URL('../../src/web/game_start.js', import.meta.url), 'utf8') +
    '\nGameStart.playerProfile(globalThis).returnHome()', {
    ...context, isWasmfsBuild:() => true, location:{replace:target => moved.push(target)}
  });
  assert.deepEqual(moved, [link]);
  delete context.Module._cod2_web_command;
  context.cod2HostPanel.leave(undefined);
  assert.deepEqual(left, [context.gameLaunch.home]);
});

test('a lost server shows its reason only to a player who was on it', () => {
  const block = readFileSync(new URL('../../src/web/game_start.js',import.meta.url),'utf8') + '\nGameStart';
  const run = overrides => {
    const cards = [], calls = [];
    let losses = 0;
    const context = {voiceInput:{reset() {}}, stopBackgroundClock() {}, localServerRunning:false, failed:false, connectionState:8,
      joinedServer:'198.51.100.1:28961', endedServer:null, transport:{suspended:false, ending:'match'}, gameHost:undefined,
      requestDisconnect:leaving => calls.push(leaving), serverLink:address => 'link:' + address,
      cod2HostPanel:{serverEnded:(...card) => cards.push(card)}, ...overrides};
    const {installConnection} = runInNewContext(block,{window:{addEventListener() {}},setTimeout:()=>0});
    installConnection({...context,resetVoice(){},lostHost(){++losses;},serverEnded:(reason,address)=>cards.push([reason,'link:'+address]),
      engine:{_cod2_web_connection_event:leaving=>calls.push(leaving),_Sys_WebFrame(){}}});
    context.transport.onDisconnect();
    return [calls.length, cards, losses];
  };
  assert.deepEqual(run(), [1, [['match', 'link:198.51.100.1:28961']], 0]);
  assert.deepEqual(run({joinedServer:null}), [1, [], 0]);
  assert.deepEqual(run({connectionState:0}), [0, [], 0]);
  assert.deepEqual(run({localServerRunning:true}), [0, [], 1]);
  assert.deepEqual(run({transport:{suspended:true}}), [0, [], 0]);
});

test('the game page tells the panel about every change of the mouse, the connection and the server', () => {
  assert.match(shell, /showHost\(\) \{ globalThis\.cod2HostPanel\?\.show\(\); \}/);
  const shown = [];
  const page = {
    Module:{}, voiceInput:{reset() {}}, enableBackgroundHost() {}, transport:{},
    canvas:{focus() {}}, overlay:{style:{display:'grid'}}, input:{refreshHiddenCursor() {}},
    cod2HostPanel:{show() { shown.push(page.overlay.style.display); }},
  };
  const report = runInNewContext(readFileSync(new URL('../../src/web/game_start.js', import.meta.url), 'utf8') + '\nGameStart.clientState(page)', {page});
  report(8);
  assert.deepEqual(shown, ['grid','none']);
  page.failed = true;
  report(0);
  assert.deepEqual(shown, ['grid','none','none']);
  const calls = [];
  runInNewContext(readFileSync(new URL('../../src/web/game_start.js', import.meta.url), 'utf8') +
    '\nGameStart.gameQuit(globalThis)', {
    Module:{}, inputEvents:{abort() {}}, voiceInput:{reset() {}}, connection:{stopBackgroundClock() {}},
    hosting:{quit() {}}, cod2HostPanel:{remove() { calls.push('remove'); }}, transport:{close() { calls.push('close'); }},
    document:{getElementById:()=>({})}, canvas:{style:{}}, overlay:{style:{}}, showBar() {}, setMsg() {}
  });
  assert.deepEqual(calls, ['remove','close']);
  // A game that stopped by itself leaves no open match either.
  let removed = 0;
  runInNewContext(readFileSync(new URL('../../src/web/game_start.js', import.meta.url), 'utf8') +
    '\nGameStart.gameFailure(globalThis).startupError("stopped")', {
    cod2HostPanel:{remove() { removed++; }}, inputEvents:{abort() {}}, overlay:{style:{}}, document:{getElementById:()=>({})},
    Module:{}, showBar() {}, setMsg() {}
  });
  assert.equal(removed, 1);
});
