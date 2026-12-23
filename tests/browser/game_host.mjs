import {test} from 'node:test';
import {readFileSync} from 'node:fs';
import {runInNewContext} from 'node:vm';
import assert from 'node:assert/strict';

const source = readFileSync(new URL('../../src/web/game_host.js', import.meta.url), 'utf8');
const status = (rows = [], fields = '\\mapname\\mp_toujane\\g_gametype\\tdm\\sv_maxclients\\12\\sv_hostname\\^1Maple') =>
  'statusResponse\n' + fields + '\n' + rows.map(row => row + '\n').join('');
const settle = async () => { for (let i=0; i<20; ++i) await Promise.resolve(); };

function host(t, {edition = 'stock', listing = 'stock,cod2x', available = true, origin = 'https://game.example/cod2.html',
                  rotation = 'map mp_toujane map mp_carentan', opening} = {}) {
  t.mock.timers.enable({apis:['setTimeout']});
  const asked = [], closed = [], states = [], rooms = [];
  let roster = ['5 0 "^2Host"', '10 48 "Blue"'];
  const transport = {
    hostRoom: async options => {
      rooms.push({...options});
      if (opening) return opening(transport);
      return {address:'198.51.100.1:28961', listed:options.listed};
    },
    close: code => closed.push(code), probeRoom() {},
    askServer: async command => {
      asked.push(command);
      if (command === 'getstatus') return roster && status(roster);
      return command.endsWith('sv_maprotation') ? `print\n"sv_mapRotation" is: "${rotation}^7" default: "^7"\n` : 'print\n';
    },
  };
  const requests = [];
  const Host = runInNewContext(source + '\nCoD2GameHost', {
    URL, AbortSignal, setTimeout, clearTimeout, location:new URL(origin),
    fetch: async (url, options) => {
      requests.push([String(url), options.method]);
      return {status:available ? 204 : 404, headers:new Headers(available ? {'X-CoD2-Matches':'1', 'X-CoD2-Listing':listing} : {})};
    },
  });
  const control = new Host({transport, edition, password:'secret', link:address => 'https://game.example/index.html#join=' + address,
    changed:state => states.push(state)});
  return {control, transport, asked, closed, states, rooms, requests, Host, players:rows => { roster = rows; },
    tick: async ms => { t.mock.timers.tick(ms); await settle(); }};
}

test('a server that starts in the tab can be opened, and nothing is opened by itself', async t => {
  const {control, rooms, requests, asked} = host(t);
  await control.serverRunning(true);
  assert.deepEqual(requests, [['https://game.example/match', 'HEAD']]);
  assert.equal(control.state.phase, 'closed');
  assert.equal(control.state.listing, true);
  assert.deepEqual([rooms.length, asked.length], [0, 0]);
  await control.open(true);
  await settle();
  assert.deepEqual(rooms, [{edition:'stock', listed:true}]);
  const {phase, address, link, listed, rotation} = control.state;
  assert.deepEqual({phase, address, link, listed, rotation}, {phase:'open', address:'198.51.100.1:28961',
    link:'https://game.example/index.html#join=198.51.100.1:28961', listed:true, rotation:true});
  // A map change reports the server again. The match stays as it is.
  await control.serverRunning(true);
  assert.equal(requests.length, 1);
  assert.equal(control.state.phase, 'open');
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
  // Nobody can join a CoD2x server in the browser yet. The panel says so.
  const {control, rooms} = host(t, {edition:'cod2x'});
  await control.serverRunning(true);
  const {phase, available, listing} = control.state;
  assert.deepEqual({phase, available, listing}, {phase:'closed', available:false, listing:false});
  await control.open(false);
  assert.deepEqual([rooms.length, control.state.phase], [0, 'closed']);
});

test('the player list follows the game and marks who can be kicked', async t => {
  const {control, players, tick, asked} = host(t);
  players(['5 0 "^2Host"', '10 48 "^3Blue"', '1 50 "Same"', '1 51 "^1same"', '0 9 "a;b"', '0 9 "all"', '0 999 "J\u00f6rg"', '-2 30 " x"', 'broken']);
  await control.serverRunning(true);
  await control.open(false);
  await settle();
  const {status} = control.state;
  assert.deepEqual([status.name, status.map, status.mode, status.limit], ['Maple', 'mp_toujane', 'tdm', 12]);
  assert.deepEqual(Array.from(status.players, player => [player.name, player.host, player.canKick]), [
    ['Host', true, false], ['Blue', false, true], ['Same', false, false], ['same', false, false],
    ['a;b', false, false], ['all', false, false], ['J\u00f6rg', false, false], [' x', false, false]]);
  players(['5 0 "^2Host"']);
  await tick(3000);
  assert.equal(control.state.status.players.length, 1);
  // A map that is loading does not answer. The last list stays.
  players(null);
  await tick(3000);
  assert.equal(control.state.status.players.length, 1);
  assert.equal(asked.filter(command => command === 'getstatus').length, 3);
});

test('Next Map and Kick use the admin channel, one at a time', async t => {
  const {control, asked, tick} = host(t);
  const admin = () => asked.filter(command => command.startsWith('rcon'));
  await control.serverRunning(true);
  await control.open(false);
  await settle();
  control.nextMap();
  control.kick(1);
  control.kick(0);
  control.kick(7);
  await settle();
  assert.deepEqual(admin(), ['rcon secret sv_maprotation']);
  await tick(550);
  assert.deepEqual(admin().slice(1), ['rcon secret map_rotate']);
  await tick(549);
  assert.equal(admin().length, 2);
  await tick(1);
  assert.deepEqual(admin().slice(2), ['rcon secret kick "Blue"']);
  // Nothing that was still waiting reaches a later server.
  control.nextMap();
  control.stop();
  await tick(5000);
  assert.equal(admin().length, 3);
});

test('a server with one map has no next map', async t => {
  const {control, asked, tick} = host(t, {rotation:''});
  await control.serverRunning(true);
  await control.open(false);
  await settle();
  assert.equal(control.state.rotation, false);
  control.nextMap();
  await tick(5000);
  assert(!asked.includes('rcon secret map_rotate'));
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
  const before = asked.length;
  await tick(10000);
  assert.equal(asked.length, before);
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
  const {control, asked, tick} = host(t);
  await control.serverRunning(true);
  await control.open(true);
  await settle();
  await tick(600);
  control.nextMap();
  control.nextMap();
  assert.equal(control.state.rotating, true);
  for (let i=0; i<10; ++i) await tick(600);
  assert.equal(asked.filter(text => text.endsWith('map_rotate')).length, 1);
  assert.equal(control.state.rotating, false);
});

function panel(phase = 'closed') {
  const frames = [], updates = [], calls = [], classes = new Set(), style = new Map();
  let load, actions, free = true, closed = 0;
  const control = {state:{phase}};
  for (const name of ['open', 'stop', 'nextMap', 'kick', 'serverRunning']) control[name] = (...values) => calls.push([name, ...values]);
  const Panel = runInNewContext(source + '\nCoD2HostPanel', {URL, document:{
    body:{append:frame => frames.push(frame)},
    createElement:() => ({addEventListener:(_name, fn) => { load = fn; }, remove() { this.removed = true; },
      style:{setProperty:(name, value) => style.set(name, value)},
      classList:{toggle:(name, on) => on ? classes.add(name) : classes.delete(name)},
      contentWindow:{cod2Host:{connect:given => { actions = given; }, update:state => updates.push(state.phase)}}}),
  }});
  const view = new Panel({home:'https://game.example/index.html#home', control, closed:() => ++closed, free:() => free});
  return {view, control, frames, updates, calls, classes, style, load:() => load(), actions:() => actions,
    setFree:value => { free = value; }, closed:() => closed};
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
  assert.deepEqual(updates, ['closed']);
  actions().open(false);
  actions().kick(2);
  actions().nextMap();
  actions().stop();
  assert.deepEqual(calls, [['open', false], ['kick', 2], ['nextMap'], ['stop']]);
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

const shell = readFileSync(new URL('../../src/web/shell.html', import.meta.url), 'utf8');
function gamePage({origin = 'https://game.example/', home = 'https://game.example/index.html?old=1#home', relay = null, cod2x = false} = {}) {
  const block = shell.slice(shell.indexOf('let gameHost;'), shell.indexOf('function hostRelayState'));
  const args = [], made = [], running = [];
  const context = {URL, Uint8Array, Array, gameLaunch:home && {home}, hostedHostRelay:relay, location:new URL(origin),
    crypto:globalThis.crypto, Module:cod2x ? {_cod2_set_local_identity() {}} : {}, transport:{}, canvas:{focus() {}},
    enableBackgroundHost() {}, connectionState:8, gameWantsMouse:false, acceptsGameInput:() => true,
    CoD2GameHost:class { constructor(options) { made.push(options); } serverRunning(value) { running.push(value); } },
    CoD2HostPanel:class { constructor(options) { Object.assign(this, options); } show() {} }};
  const state = shell.slice(shell.indexOf('async function localServerState'), shell.indexOf('let connectionState = 0;'));
  const start = runInNewContext('let localServerRunning = false, hostGeneration = 0;' + block + state +
    '\n({prepareHosting, localServerState})', context);
  start.prepareHosting(args);
  return {args, made, running, context, start};
}

test('the game page gives its server a new secret and links to the address', async () => {
  const first = gamePage(), second = gamePage({cod2x:true});
  assert.deepEqual(first.args.slice(0, 2), ['+set', 'rcon_password']);
  assert.match(first.args[2], /^[0-9a-f]{32}$/);
  assert.notEqual(first.args[2], second.args[2]);
  assert.equal(first.made[0].password, first.args[2]);
  assert.deepEqual([first.made[0].edition, second.made[0].edition], ['stock', 'cod2x']);
  assert.equal(first.made[0].link('198.51.100.1:28961'), 'https://game.example/index.html#join=198.51.100.1:28961');
  await first.start.localServerState(true);
  await first.start.localServerState(false);
  assert.deepEqual(first.running, [true, false]);
  const {free} = first.context.cod2HostPanel;
  assert.equal(free(), true);
  first.context.gameWantsMouse = true;
  assert.equal(free(), false);
});

test('a page that has its own hosting relay, no launcher or no HTTPS sets no secret', () => {
  for (const options of [{relay:'ws://127.0.0.1/host'}, {home:null}, {origin:'http://127.0.0.1:18743/'}]) {
    const {args, made} = gamePage(options);
    assert.deepEqual([args.length, made.length], [0, 0]);
  }
});

test('the game page tells the panel about every change of the mouse, the connection and the server', () => {
  for (const [from, to] of [['function setGameMouseCapture', 'if (wanted && captureAttempt?.escape)'],
                            ['clientState: function', 'if (failed) return;'],
                            ["const revealingGame = overlay", 'canvas.focus()']])
    assert.match(shell.slice(shell.indexOf(from), shell.indexOf(to, shell.indexOf(from))), /cod2HostPanel\?\.show\(\)/);
  assert.match(shell.slice(shell.indexOf('transport.onDisconnect ='), shell.indexOf('let gameWantsMouse')),
    /if \(localServerRunning\) gameHost\?\.disconnected\(\)/);
  assert.match(shell.slice(shell.indexOf('gameQuit() {'), shell.indexOf('archiveProgress:')),
    /cod2HostPanel\?\.remove\(\)[^]*transport\.close\(\)/);
  // A game that stopped by itself leaves no open match either.
  assert.match(shell.slice(shell.indexOf('function startupError'), shell.indexOf('const needsKey')), /cod2HostPanel\?\.remove\(\)/);
  assert.match(shell, /Module\.prepareHosting\?\.\(GAME_ARGS\);[^]*Module\.callMain\(GAME_ARGS\)/);
});
