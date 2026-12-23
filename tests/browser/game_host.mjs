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
      return {invite:'a'.repeat(32), address:'198.51.100.1:28961', listed:options.listed};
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
  // A site without a public list never promises one, and a CoD2x server in
  // the browser stays off it even where the site has one.
  for (const [edition, listing] of [['stock', ''], ['stock', 'cod2x'], ['cod2x', 'stock,cod2x']]) {
    const {control, rooms} = host(t, {edition, listing});
    await control.serverRunning(true);
    assert.equal(control.state.listing, false);
    await control.open(true);
    assert.deepEqual(rooms, [{edition, listed:false}]);
    assert.equal(control.state.listed, false);
    t.mock.timers.reset();
  }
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
  let reason = 'full';
  const {control, closed} = host(t, {opening:async transport => { transport.roomEnd = reason; throw Error('closed'); }});
  await control.serverRunning(true);
  for (const [end, problem] of [['full','busy'], ['ended','limit'], ['offline','offline']]) {
    reason = end;
    await control.open(true);
    assert.deepEqual([control.state.phase, control.state.problem], ['closed', problem]);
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
  finish({invite:'a'.repeat(32), address:'198.51.100.1:28961', listed:true});
  await opening;
  assert.equal(control.state.phase, 'none');
  assert.deepEqual(closed, [4001]);
});
