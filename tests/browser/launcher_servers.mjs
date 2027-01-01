import {test} from 'node:test';
import {readFileSync} from 'node:fs';
import {runInNewContext} from 'node:vm';
import assert from 'node:assert/strict';

const source = readFileSync(new URL('../../src/web/launcher_servers.js', import.meta.url), 'utf8');
const peer = Uint8Array.of(192,0,2,1,113,32);
const other = Uint8Array.of(192,0,2,2,113,32);
const address = '192.0.2.1:28960';

// How far the list has come with one address.
function known(servers, address) {
  if (servers.servers.get(address)?.pending === false) return 'ready';
  if (servers.unanswered.has(address)) return 'unavailable';
  return servers.unresolved.has(address) || servers.servers.has(address) || servers.waiting.has(address) ? 'checking' : 'missing';
}

function fixture(extended = false) {
  const timers = new Map(), sent = [], messages = [];
  let now = 0;
  function advance(ms) {
    const end = now + ms;
    while (timers.size) {
      let next;
      for (const fn of timers.keys()) {
        if (!next || timers.get(fn).due < timers.get(next).due) next = fn;
      }
      if (timers.get(next).due>end) break;
      now = timers.get(next).due;
      timers.delete(next);
      next();
    }
    now = end;
  }
  const document = Object.assign(new EventTarget(), {hidden:false});
  const Servers = runInNewContext(source + '\nLauncherServers', {
    TextDecoder, TextEncoder, crypto, Uint8Array, performance:{now:() => now}, document,
    setTimeout(fn,ms) { timers.set(fn,{delay:ms, due:now+ms}); return fn; }, clearTimeout(fn) { timers.delete(fn); },
  });
  const transport = {
    incoming:[], close() {}, configure() {}, async ensureRoute() {},
    // What the relay says of one server. Tests replace it where that matters.
    async findServer(server) {
      const [ip, port] = server.split(':');
      return {result:'listed', address:server, peer:Uint8Array.of(...ip.split('.').map(Number), port >> 8, port & 255)};
    },
    async refreshServers(ready, options) {
      assert.equal(options.launcher, true);
      this.directoryReply = Uint8Array.of(...peer,...peer,...other);
      ready();
    },
    sendAddressed(bytes,to) {
      assert.deepEqual([...bytes.slice(0,4)], [255,255,255,255]);
      const [command,id] = new TextDecoder().decode(bytes.slice(4)).split(' ');
      sent.push({command,id,to});
      return true;
    },
  };
  const servers = new Servers(transport,extended,message => messages.push(message));
  function run(ms) {
    const pair = [...timers].find(([,timer]) => timer.delay === ms);
    assert(pair, 'no timer for '+ms);
    timers.delete(pair[0]);
    now += ms;
    pair[0]();
  }
  function reply(from,id,fields,command='infoResponse') {
    const data = Buffer.from(command + '\n\\challenge\\' + id + fields, 'latin1');
    const packet = Uint8Array.of(255,255,255,255,...data);
    packet.peer = from;
    transport.incoming.push(packet);
    transport.onPacket();
  }
  return {servers, timers, messages, sent, transport, run, reply, advance, document};
}

test('only Refresh sends discovery, once per listed address, at a bounded rate', async () => {
  const {servers,sent,run,reply,timers} = fixture();
  assert.equal(sent.length,0);
  await servers.refresh('/route');
  assert.deepEqual(sent.map(s => s.command), ['getinfo','getstatus']);
  assert.deepEqual(sent[0].to,peer);
  assert.deepEqual(sent[1].to,peer);
  run(75);
  assert.equal(sent.length,4);
  assert.deepEqual(sent[2].to,other);
  assert.deepEqual(sent[3].to,other);
  const fields = '\\protocol\\118\\hostname\\^5München\\mapname\\mp_toujane\\gametype\\sd\\sv_maxclients\\16\\pswrd\\1';
  reply(other,sent[0].id,fields);
  reply(peer,'old',fields);
  assert.equal(servers.servers.size,0);
  reply(peer,sent[0].id,fields);
  assert.equal(servers.servers.get(address).pending,true);
  reply(peer,sent[1].id,'','statusResponse');
  const row = servers.servers.get(address);
  assert.equal(row.name,'München');
  assert.equal(row.players,0);
  assert.equal(row.capacity,16);
  assert.equal(row.ping,75);
  assert.equal(row.mode,'sd');
  assert.equal(row.locked,true);
  run(3000);
  reply(other,sent[2].id,fields);
  assert.equal(servers.servers.size,1);
  servers.stop();
  assert.equal(timers.size,0);
});

test('Refresh finishes with the last reply, including out-of-order servers', async () => {
  for (const slow of [peer,other]) {
    const {servers,sent,run,reply,timers,messages} = fixture();
    await servers.refresh('/route');
    const info = '\\protocol\\118\\hostname\\Live';
    reply(peer,sent[0].id,info);
    if (slow===other) reply(peer,sent[0].id,'','statusResponse');
    assert.deepEqual(messages.filter(Boolean),['Refreshing…']);
    run(75);
    reply(other,sent[2].id,info);
    if (slow===peer) reply(other,sent[2].id,'','statusResponse');
    assert.deepEqual(messages.filter(Boolean),['Refreshing…']);
    reply(slow,sent[slow===peer ? 0 : 2].id,'','statusResponse');
    assert.match(messages.at(-1),/^Updated at /);
    assert.equal(timers.size,0);
    assert.equal(servers.servers.size,2);
    assert.equal(sent.length,4);
  }
});

test('protocol selection follows the game edition and stale roster replies are ignored', async () => {
  for (const extended of [false,true]) {
    const {servers,sent,reply,timers} = fixture(extended);
    await servers.refresh('/route');
    reply(peer,sent[0].id,'\\protocol\\120\\hostname\\Test');
    reply(peer,'old','\n0 0 "Late"','statusResponse');
    assert.equal(servers.servers.size,0);
    reply(peer,sent[1].id,'\n-1 48 "^3Test"\ninvalid\n','statusResponse');
    assert.equal(servers.servers.has(address), extended);
    if (extended) {
      const server = servers.servers.get(address);
      assert.equal(server.roster.length,1);
      assert.deepEqual({...server.roster[0]}, {name:'Test', displayName:'^3Test', score:'-1', ping:'48'});
    }
    servers.stop();
    assert.equal(timers.size,0);
  }
});

test('leaving Servers cancels a late directory and a disconnected relay clears Join', async () => {
  const {transport,servers,sent,messages,timers,reply} = fixture();
  const first = servers.refresh('/route');
  servers.stop();
  await first;
  assert.equal(sent.length,0);
  await servers.refresh('/route');
  reply(peer,sent[0].id,'\\protocol\\118');
  reply(peer,sent[1].id,'','statusResponse');
  assert(servers.servers.has(address));
  transport.onDisconnect();
  const {pending, kept, roster} = servers.servers.get(address);
  assert.deepEqual({pending, kept, roster}, {pending:true, kept:true, roster:null});
  assert.equal(servers.servers.size,1);
  assert.equal(timers.size,0);
  assert.match(messages.at(-1), /disconnected/);
});

test('status can identify a community server even when getinfo reports 118', async () => {
  for (const extended of [false,true]) {
    const {servers,sent,reply} = fixture(extended);
    await servers.refresh('/route');
    reply(peer,sent[1].id,'\\shortversion\\1.4.6.8\\sv_hostname\\Blue\\g_gametype\\SD\\fs_game\\league\n1 32 "Test"', 'statusResponse');
    reply(peer,sent[0].id,'\\protocol\\118\\hostname\\Other\\mapname\\mp_toujane');
    const server = servers.servers.get(address);
    assert.equal(!!server, extended);
    if (extended) {
      assert(server.extended);
      assert.equal(server.mode,'sd');
      assert.equal(server.name,'Blue');
      assert.equal(server.mod,'league');
      assert.equal(server.players,1);
    }
    servers.stop();
  }
});

test('one valid response suffices after the other times out', async () => {
  const {servers,sent,reply,run,timers} = fixture(true);
  await servers.refresh('/route');
  reply(peer,sent[0].id,'\\protocol\\118\\hostname\\First');
  run(75);
  reply(other,sent[3].id,'\\protocol\\120\\sv_hostname\\Second\\g_gametype\\dm\n4 30 "Test"', 'statusResponse');
  while (timers.size) run(3000);
  const [a,b] = servers.servers.values();
  assert.equal(a.roster,null);
  assert.equal(a.players,0);
  assert.equal(a.extended,null);
  assert(b.extended);
  assert.equal(b.players,1);
  assert.equal(b.mode,'dm');
  servers.stop();
});

test('conflicting protocol fields and broken pairs cannot determine an edition', async () => {
  const {servers,sent,reply,run,timers} = fixture(true);
  await servers.refresh('/route');
  reply(peer,sent[0].id,'\\protocol\\118\\Protocol\\120');
  reply(peer,sent[1].id,'\\protocol\\118\\bad', 'statusResponse');
  run(75);
  while (timers.size) run(3000);
  assert.equal(servers.servers.size,0);
});

test('a join link contacts only its own address and requires a matching reply', async () => {
  const {servers,sent,reply,messages,transport} = fixture();
  let joined = 0;
  const join = () => ++joined;
  const find = transport.findServer, words = [];
  for (const result of ['port','address','network','silent','busy','full']) {
    transport.findServer = async server => { assert.equal(server, '192.0.2.101:28960'); return {result}; };
    await servers.refresh('/route',{address:'192.0.2.101:28960',join,failed:word => words.push(word)});
    assert.match(messages.at(-1),/could not be reached/);
    assert.equal(sent.length,0);
  }
  assert.deepEqual(words, ['port','address','network','silent','busy','full']);
  transport.findServer = find;
  transport.refreshServers = () => assert.fail('A link never reads the whole list.');
  await servers.refresh('/route',{address,join});
  assert.equal(sent.length,2);
  assert(sent.every(q => q.to.join() === peer.join()));
  reply(peer,'expired','\\protocol\\118');
  assert.equal(joined,0);
  reply(peer,sent[0].id,'\\protocol\\118');
  reply(peer,sent[0].id,'','statusResponse');
  reply(peer,sent[0].id,'','statusResponse');
  assert.equal(joined,1);
});

// export-begin: app
// The launcher's own list rules live in src/web/launcher/src/lib, drawn by its screens.
const launcherLib = name => import(new URL('../../src/web/launcher/src/lib/' + name, import.meta.url));
function browser(list, {recent = [], favorites = [], data = new Map()} = {}) {
  return launcherLib('servers.ts').then(({ServerBrowser}) => new ServerBrowser({
    paired: false, extended: false, preferences: () => ({preferExtended: false}), autoRefresh: () => false,
    setupOpen: () => false, launch() {},
  }, {
    GameLaunch: {scope: 'test:', readList: name => name === 'recent' ? recent : name === 'favorites' ? favorites : []},
    LauncherServers: function (_transport, _extended, changed) { list.changed = changed; return list; }, CoD2GameTransport: class {},
    localStorage: {getItem: name => data.get(name) ?? null, setItem: (name, value) => data.set(name, value), removeItem: name => data.delete(name)},
    location: {hash: '', search: '?relay=/route'}, setTimeout, clearTimeout,
  }));
}

/* A finished refresh with two servers, and what the browser keeps of it. */
async function visit(data, options) {
  const {servers,transport,sent,reply,run} = fixture(true);
  const view = await browser(servers, {data, ...options});
  view.env.GameLaunch.invitation = () => null;
  transport.refreshServers = async () => { transport.directoryReply = Uint8Array.of(...peer, ...other); };
  view.env.location.hash = '#servers';
  view.navigate();
  await view.refresh();
  reply(peer, sent[0].id, '\\protocol\\118\\hostname\\^5Oak ^7Club\\mapname\\mp_toujane\\gametype\\SD\\fs_game\\mods/oak\\sv_maxclients\\16\\clients\\1\\pswrd\\1');
  reply(peer, sent[1].id, '\\shortversion\\1.3\\protocol\\118\n5 40 "Somebody"', 'statusResponse');
  run(75);
  reply(other, sent[2].id, '\\protocol\\120\\hostname\\Elm\\mapname\\mp_burgundy\\gametype\\tdm\\sv_maxclients\\20');
  reply(other, sent[3].id, '\\shortversion\\1.4.6.8', 'statusResponse');
  view.stop();
}
const key = 'test:serverList';

test('a new visit shows the last finished list with its age and asks nobody', async () => {
  const data = new Map();
  await visit(data);
  assert.doesNotMatch(data.get(key), /Somebody|challenge/);
  const kept = JSON.parse(data.get(key));
  assert(Math.abs(kept.at - Date.now()) < 5000);
  data.set(key, JSON.stringify({...kept, at: Date.now() - 3 * 3600000}));

  const {servers,sent,transport,reply,run} = fixture(true);
  for (const name of ['findServer', 'configure']) transport[name] = () => assert.fail('nothing may be contacted');
  const view = await browser(servers, {data, favorites: [address]});
  view.env.GameLaunch.invitation = () => null;
  view.env.location.hash = '#servers';
  view.navigate();
  assert(Date.now() - view.state.updated >= 3 * 3600000);
  assert.deepEqual(view.state.rows.map(({name, displayName, map, mode, mod, extended, players, capacity, locked, pending, roster, claims}) =>
    [name, displayName, map, mode, mod, extended, players, capacity, locked, pending, roster, claims]), [
    ['Oak Club', '^5Oak ^7Club', 'mp_toujane', 'sd', 'mods/oak', false, 1, 16, true, true, null, undefined],
    ['Elm', undefined, 'mp_burgundy', 'tdm', '', true, 0, 20, false, true, null, undefined],
  ]);
  assert.equal(view.state.details.join, 'Join');
  assert.equal(view.state.details.rosterNote, 'Refresh to see who’s playing.');
  // Favorites use it, and it stays on the way over Home.
  view.env.location.hash = '#favorites';
  view.navigate();
  assert.deepEqual(view.state.rows.map(row => row.name), ['Oak Club']);
  view.env.location.hash = '#home';
  view.navigate();
  assert.equal(servers.servers.size, 2);
  assert.equal(sent.length, 0);

  // A refresh replaces it row by row. Stopped early, the rest is as old as it was.
  const {findServer} = fixture().transport;
  Object.assign(transport, {findServer, configure() {}, async refreshServers() { this.directoryReply = Uint8Array.of(...peer, ...other); }});
  view.env.location.hash = '#servers';
  view.navigate();
  await view.refresh();
  assert.equal(view.state.details.canJoin, false);
  assert.equal(view.state.details.join, 'Checking server…');
  reply(peer, sent[0].id, '\\protocol\\118\\hostname\\Oak now\\mapname\\mp_toujane\\gametype\\sd');
  reply(peer, sent[1].id, '\\shortversion\\1.3', 'statusResponse');
  view.halt();
  assert.deepEqual(view.state.rows.map(({name, pending}) => [name, pending]), [['Oak now', false], ['Elm', true]]);
  assert(Date.now() - view.state.updated >= 3 * 3600000);
  assert.match(data.get(key), /Oak \^7Club/);
  view.stop();
});

test('Join on an older row asks that server first', async () => {
  const data = new Map();
  await visit(data);
  const {servers,sent,reply,advance} = fixture(true);
  const view = await browser(servers, {data});
  const started = [], settle = () => new Promise(resolve => setImmediate(resolve));
  view.env.GameLaunch.invitation = () => null;
  view.launchGame = address => started.push(address);
  view.env.location.hash = '#servers';
  view.navigate();
  const elm = '192.0.2.2:28960';
  view.choose(elm);
  view.join();
  await settle();
  assert.equal(view.state.details.canJoin, false);
  assert.deepEqual(sent.map(({to}) => [...to]), [[...other], [...other]]);
  assert.deepEqual(started, []);
  reply(other, sent[0].id, '\\protocol\\120\\hostname\\Elm\\mapname\\mp_burgundy\\gametype\\tdm\\sv_maxclients\\20');
  reply(other, sent[1].id, '\\shortversion\\1.4.6.8', 'statusResponse');
  await settle();
  assert.deepEqual(started, [elm]);
  // One that stays silent is said to, and going elsewhere takes the join back.
  view.start(address);
  await settle();
  advance(3000);
  await settle();
  assert.match(view.state.notice, /^Oak Club didn’t answer/);
  assert.equal(servers.servers.get(address).kept, true);
  view.start(address);
  await settle();
  view.env.location.hash = '#home';
  view.navigate();
  await settle();
  assert.deepEqual(started, [elm]);
  view.stop();
});

test('a kept list is read like a reply from a stranger', async () => {
  const good = '\\protocol\\118\\hostname\\Oak\\mapname\\mp_toujane\\gametype\\sd';
  const read = async (text, extended = true) => {
    const {servers} = fixture(extended);
    const view = await browser(servers, {data: new Map([[key, text]])});
    const rows = [...servers.servers.values()];
    view.stop();
    return rows;
  };
  const at = 1000;
  for (const text of ['', '{', 'null', '[]', '{"at":1000}', JSON.stringify({at: 'x', servers: []}), JSON.stringify({at: -1, servers: [{address, ping: 1, info: good}]}),
    JSON.stringify({at, servers: [null, 1, {}, {address}, {address, ping: '1', info: good}, {address, ping: -1, info: good}, {address, ping: 1, info: 7}]}),
    JSON.stringify({at, servers: ['192.0.2.300:28960', '192.0.2.1', '192.0.2.1:0', '192.0.2.1:70000', '192.0.2.01:28960', 'example.com:28960', '192.0.2.1:28960;quit', '__proto__']
      .map(address => ({address, ping: 1, info: good}))}),
    JSON.stringify({at, servers: ['', 'protocol', '\\protocol\\7', '\\protocol', good + '\\hostname\\Elm', good + '\\x\\' + 'x'.repeat(2049)].map(info => ({address, ping: 1, info}))}),
  ]) assert.deepEqual(await read(text), [], text);
  const [row] = await read(JSON.stringify({at, servers: [{address, ping: 41.6, info: '\\protocol\\118\\hostname\\ \u0007^1' + 'o'.repeat(200) + '\n\\clients\\9999\\gametype\\S\u0000D'}]}));
  assert.equal(row.name, 'o'.repeat(96));
  assert.deepEqual([row.ping, row.players, row.mode, row.pending], [42, null, 'sd', true]);
  // An edition this page doesn't have is not on its list.
  const modern = JSON.stringify({at, servers: [{address, ping: 1, info: good.replace('118', '120')}]});
  assert.equal((await read(modern)).length, 1);
  assert.equal((await read(modern, false)).length, 0);
});

test('a lost relay shows the older list, a link leaves it, and it goes with everything else', async () => {
  const data = new Map();
  await visit(data);
  const {servers,transport,reply,sent} = fixture(true);
  const view = await browser(servers, {data});
  view.env.GameLaunch.invitation = () => null;
  view.env.location.hash = '#servers';
  view.navigate();
  const {updated} = view.state;
  transport.refreshServers = async () => { throw Error('offline'); };
  await view.refresh();
  assert.match(view.state.status, /^Server list unavailable/);
  assert.equal(servers.servers.size, 2);
  assert.equal(view.state.updated, updated);

  // A link shows only its own server. It is no list to keep.
  const before = data.get(key);
  view.launchGame = () => {};
  await view.refresh({address});
  assert.equal(servers.servers.size, 0);
  reply(peer, sent[0].id, '\\protocol\\118\\hostname\\Oak\\mapname\\mp_toujane\\gametype\\sd');
  reply(peer, sent[1].id, '\\shortversion\\1.3', 'statusResponse');
  assert.match(view.state.status, /^Updated at/);
  assert.equal(data.get(key), before);
  view.cancelLink();
  assert.equal(servers.servers.size, 2);

  // Removed here or in another tab.
  data.delete(key);
  view.reloadSaved(key);
  assert.equal(servers.servers.size, 0);
  assert.equal(view.state.updated, null);
  assert.equal(view.state.showFirst, true);
  data.set(key, before);
  view.navigate();
  assert.equal(servers.servers.size, 2);
  view.forgetList();
  assert.equal(data.has(key), false);
  assert.equal(servers.servers.size, 0);

  // Without storage the page works as before.
  view.env.localStorage.setItem = view.env.localStorage.getItem = view.env.localStorage.removeItem = () => { throw Error('denied'); };
  view.navigate();
  view.forgetList();
  view.stop();
});

test('a join link stays in the checking state until relay selection completes', async () => {
  const {servers,sent} = fixture();
  const view = await browser(servers);
  view.page = 'servers';
  view.env.location = {search: ''};
  view.env.AbortController = AbortController;
  const relay = Promise.withResolvers();
  view.env.GameLaunch.siteRelay = () => relay.promise;
  try {
    const refresh = view.refresh({address});
    assert.equal(view.state.invite.address, address);
    assert.equal(view.state.refreshing, true);
    assert.equal(view.state.firstLabel, 'Refresh Server List');
    view.cancelLink();
    relay.resolve('/route');
    await refresh;
    assert.equal(view.state.invite, null);
    assert.equal(sent.length, 0);
  } finally { view.stop(); }
});

test('Connect to Address shares an in-progress relay choice and asks only its own server', async t => {
  t.mock.timers.enable({apis:['setTimeout']});
  const {servers,sent,reply} = fixture();
  const view = await browser(servers);
  view.page = 'servers';
  view.env.location = {search: ''};
  view.env.AbortController = AbortController;
  view.env.setTimeout = setTimeout;
  view.env.clearTimeout = clearTimeout;
  const relay = Promise.withResolvers();
  let attempts = 0;
  view.env.GameLaunch.siteRelay = () => { attempts++; return relay.promise; };
  servers.transport.findServer = async server => {
    assert.equal(server, 'play.example.com:28960');
    return {result: 'answered', address: '198.51.100.7:28961', peer: Uint8Array.of(198,51,100,7,113,33)};
  };
  const settle = () => new Promise(resolve => setImmediate(resolve));
  const started = [];
  view.launchGame = (address, _options, _folder, _relay, password) => started.push([address, password]);
  view.env.ServerPasswords = class { async hand(password) { return 'entry for ' + password; } };
  try {
    const refresh = view.refresh();
    view.openConnect();
    view.setTarget('Play.Example.com');
    assert.equal(view.state.connect.check, 'checking');
    assert.equal(view.connectLine().text, 'Asking play.example.com:28960…');
    t.mock.timers.tick(599);
    view.setTarget('Play.Example.com ');
    t.mock.timers.tick(599);
    await settle();
    assert.equal(sent.length, 0);
    t.mock.timers.tick(1);
    relay.resolve('/route');
    await refresh;
    await settle();
    assert.equal(attempts, 1);
    // The list goes on beside the question, and the answer stays off it.
    const own = sent.filter(query => query.to[0] === 198);
    assert.equal(own.length, 2);
    assert.equal(sent.length, 4);
    reply(own[0].to, own[0].id, '\\protocol\\118\\hostname\\^1Farmhouse\\mapname\\mp_farmhouse\\gametype\\tdm\\clients\\3\\sv_maxclients\\12\\pswrd\\1');
    reply(own[1].to, own[1].id, '\\shortversion\\1.3', 'statusResponse');
    await settle();
    assert.equal(view.state.connect.check, 'ready');
    assert.deepEqual({...view.connectLine()}, {tone: 'ok', help: 'play.example.com is 198.51.100.7:28961.',
      text: 'Farmhouse answered · Farmhouse · 3 of 12 players · 0 ms · needs a password'});
    assert.equal(servers.servers.has('198.51.100.7:28961'), false);
    view.setPassword('barn');
    view.joinTarget();
    await settle();
    assert.equal(servers.servers.get('198.51.100.7:28961').name, 'Farmhouse');
    assert.deepEqual(started, [['198.51.100.7:28961', 'entry for barn']]);
  } finally { view.stop(); }
});

test('Connect to Address says why it cannot join and never offers to', async t => {
  t.mock.timers.enable({apis:['setTimeout']});
  const {servers,sent} = fixture();
  const view = await browser(servers);
  view.env.location = {search: '?relay=/route'};
  view.env.setTimeout = setTimeout;
  view.env.clearTimeout = clearTimeout;
  let result, asked = 0;
  servers.transport.findServer = async () => { asked++; if (!result) throw Error('offline'); return {result}; };
  view.openConnect();
  for (const [word, expected, tone] of [
    ['silent', /Nothing answered at 198\.51\.100\.7:28960/, 'warn'], ['network', /own network/, 'bad'], ['name', /198\.51\.100\.7\./, 'warn'],
    ['port', /port 28960/, 'warn'], ['address', /public lists/, 'warn'], ['busy', /Too many/, 'warn'], ['full', /places for players/, 'warn'],
    ['invalid', /host name or IP address/, 'bad'], [undefined, /relay didn’t answer/, 'warn'], ['something new', /Nothing answered/, 'warn'],
  ]) {
    result = word;
    view.setTarget('198.51.100.7');
    t.mock.timers.tick(600);
    await new Promise(resolve => setImmediate(resolve));
    const line = view.connectLine();
    assert.match(line.text, expected);
    assert.equal(line.tone, tone);
    view.joinTarget();
  }
  // Text that is no address is never sent anywhere.
  const before = asked;
  for (const text of ['', 'a b', '198.51.100.7:0', '198.51.100.7;quit', 'https://example.com/']) {
    view.setTarget(text);
    t.mock.timers.tick(600);
    assert.equal(view.connectLine()?.tone, text ? 'bad' : undefined);
  }
  // Nor is a join code that can't be right, or one for somebody's own network.
  for (const [text, expected] of [['SC07-26GZ', /can’t be right/], ['R2M0-256A', /host’s own network/]]) {
    view.setTarget(text);
    t.mock.timers.tick(600);
    assert.match(view.connectLine().text, expected);
    assert.equal(view.connectLine().tone, 'bad');
    view.joinTarget();
  }
  assert.equal(asked, before);
  // A right code asks its address.
  result = 'silent';
  view.setTarget(' sc07 266z');
  assert.equal(view.connectLine().text, 'Asking 203.0.113.24:28960…');
  t.mock.timers.tick(600);
  await new Promise(resolve => setImmediate(resolve));
  assert.equal(asked, before + 1);
  assert.match(view.connectLine().help, /^The code itself is right/);
  // Closing the sheet takes the question back.
  view.setTarget('198.51.100.7');
  view.closeConnect();
  t.mock.timers.tick(600);
  await new Promise(resolve => setImmediate(resolve));
  assert.equal(asked, before + 1);
  assert.equal(sent.length, 0);
});

test('Connect to Address reads what the desktop launchers read', async () => {
  const {parseServer, joinLink} = await import(new URL('../../src/web/launcher/src/core/server-address.ts', import.meta.url));
  for (const [text, address, password = ''] of [
    ['203.0.113.24', '203.0.113.24:28960'], [' Play.Example.com:28961 ', 'play.example.com:28961'],
    ['cod2://203.0.113.24:28960', '203.0.113.24:28960'], ['COD2X://203.0.113.24/', '203.0.113.24:28960'],
    ['cod2x://%2Bconnect+203.0.113.24:28961/', '203.0.113.24:28961'], ['cod2x://connect/203.0.113.24', '203.0.113.24:28960'],
    ['cod2x://connect%20203.0.113.24%20password%20%22two%20words%22', '203.0.113.24:28960', 'two words'],
    ['cod2x://%2Bpassword+abc+%2Bconnect+play.example.com/', 'play.example.com:28960', 'abc'], ['connect 203.0.113.24', '203.0.113.24:28960'],
    ['https://play.example.com/index.html#join=203.0.113.24:28961&name=Pat', '203.0.113.24:28961'],
  ]) assert.deepEqual({...parseServer(text)}, {address, password, link: /:\/\//.test(text)}, text);
  for (const text of ['', 'cod2x://', '203.0.113.24:0', '203.0.113.24:65536', '203.0.113.24:x', '[::1]:28960', 'a_b.example', 'a b',
    'cod2x://%2Bconnect+203.0.113.24+%2Bexec+x', 'cod2x://connect+203.0.113.24%3Bquit', 'cod2x://connect+203.0.113.24+connect+203.0.113.25',
    'cod2x://%2Bset+name+x', 'https://example.com/', 'https://example.com/#join=203.0.113.24;quit', 'x'.repeat(300)])
    assert.equal(parseServer(text), null, text);
  assert.equal(joinLink('203.0.113.24'), 'cod2x://%2Bconnect+203.0.113.24:28960/');
  assert.equal(parseServer(joinLink('203.0.113.24:28961')).address, '203.0.113.24:28961');
});

test('Jump back in ignores incomplete cached details without losing other recent servers', async () => {
  const {recentInfo} = await launcherLib('servers.ts');
  const saved = {name: 'Farmhouse', map: 'mp_farmhouse', mode: 'tdm', extended: null, when: 123};
  const getItem = () => JSON.stringify({
    [address]: saved, '192.0.2.2:28960': {when: 124}, '192.0.2.3:28960': {...saved, map: 1},
  });
  assert.deepEqual(recentInfo({GameLaunch: {scope: 'test:'}, localStorage: {getItem}}), {[address]: saved});
});

test('a complete Recent address excludes other servers with the same prefix', async () => {
  const saved = '192.0.2.1:2981', longer = saved+'0';
  const row = address => ({address, name: address, map: '', mode: '', mod: '', ping: 1});
  const list = {servers: new Map([[longer, row(longer)], [saved, row(saved)]]), unresolved: new Map(), unanswered: new Set(), prioritize() {}, stop() {}};
  const view = await browser(list, {recent: [longer, saved], favorites: [longer]});
  const rows = (search, page = 'recent') => {
    view.page = page;
    view.state.search = search;
    view.render();
    return view.state.rows.map(server => server.address);
  };
  assert.deepEqual(rows(saved), [saved]);
  assert.deepEqual(rows('192.0.2.1:29'), [longer, saved]);
  assert.deepEqual(rows(''), [longer, saved]);
  assert.deepEqual(rows(saved, 'favorites'), [longer]);
  assert.deepEqual(rows(saved, 'servers').sort(), [longer, saved].sort());
});

test('a server with its own mod or map says so before the join', async () => {
  const {customFiles} = await launcherLib('names.ts');
  assert.equal(customFiles({mod: '', map: 'mp_toujane'}), '');
  assert.equal(customFiles({mod: '', map: ''}), '');
  assert.match(customFiles({mod: 'mods/northwind', map: 'mp_saltmarsh'}), /^Runs the mod northwind and the custom map Saltmarsh\. The game downloads/);
  assert.match(customFiles({mod: 'northwind', map: 'mp_Toujane'}), /^Runs the mod northwind\. /);
  assert.match(customFiles({mod: 'Modified', map: 'mp_toujane'}), /^Runs files of its own\. /);
  assert.match(customFiles({mod: 'Modified', map: 'mp_saltmarsh'}), /^Runs files of its own and the custom map Saltmarsh\. /);
  assert.match(customFiles({mod: '', map: 'mp_saltmarsh'}), /^Runs the custom map Saltmarsh\. /);
});

test('the roster count names the places when the server does', async () => {
  const {rosterCount} = await launcherLib('names.ts');
  assert.equal(rosterCount({players: 18, capacity: 24, roster: null}), '18 of 24');
  assert.equal(rosterCount({players: 0, capacity: 24, roster: []}), '0 of 24');
  assert.equal(rosterCount({players: null, capacity: 24, roster: [{name: 'a'}]}), '1 of 24');
  assert.equal(rosterCount({players: 3, capacity: null, roster: null}), '3');
  assert.equal(rosterCount({players: null, capacity: 24, roster: null}), '–');
});

test('server row names include the mode, edition, mod and access icon without colour codes', async () => {
  const {serverLabel} = await launcherLib('names.ts');
  const row = {name:'^3Maple ^12', address, map:'mp_toujane', mode:'ctf', mod:'Field test',
    extended:true, locked:true, players:0, capacity:10, ping:32};
  assert.equal(serverLabel(row),
    'Maple 2, Toujane, Capture the Flag, CoD2x, Field test, Password required, 0 of 10 players, 32 milliseconds');
  assert.equal(serverLabel({...row, name:'^3', mode:'dm', mod:'', extended:false, locked:false, players:null}),
    address + ', Toujane, Deathmatch, Original 1.3, unknown of 10 players, 32 milliseconds');
  assert.equal(serverLabel({address, unresolved:true}), address + ', waiting for reply');
});

test('Has room requires a known player count below the public capacity', async () => {
  const {hasRoom} = await launcherLib('names.ts');
  for (const [players,capacity,expected] of [
    [0,4,true], [3,4,true], [4,4,false], [5,4,false],
    [0,0,false], [0,null,false], [2,null,false], [null,4,false],
  ]) assert.equal(hasRoom({players,capacity}),expected,players+' / '+capacity);
});

test('server and roster colours survive discovery without changing plain names or search', async () => {
  const {servers,sent,reply,run} = fixture(true);
  const view = await browser(servers);
  const {serverLabel} = await launcherLib('names.ts');
  view.page = 'servers';
  await servers.refresh('/route');
  try {
    reply(peer,sent[0].id,'\\protocol\\118\\hostname\\^3Map^5le ^7Club\\mapname\\mp_toujane\\gametype\\sd');
    reply(peer,sent[1].id,'\n7 27 "^2Oa^1k"\n','statusResponse');
    run(75);
    reply(other,sent[2].id,'\\protocol\\118\\hostname\\^2^3');
    reply(other,sent[3].id,'','statusResponse');
    const row = servers.servers.get(address);
    assert.equal(row.name,'Maple Club');
    assert.equal(row.displayName,'^3Map^5le ^7Club');
    assert.equal(row.roster[0].name,'Oak');
    assert.equal(row.roster[0].displayName,'^2Oa^1k');
    const unnamed = servers.servers.get('192.0.2.2:28960');
    assert.equal(unnamed.name,unnamed.address);
    assert.equal(unnamed.displayName,undefined);
    assert.deepEqual({...servers.readName('^\t2')},{name:''});
    assert.deepEqual({...servers.readName('a'.repeat(100))},{name:'a'.repeat(96)});
    assert.deepEqual({...servers.readName('^1' + 'a'.repeat(100))},{name:'a'.repeat(96),displayName:'^1' + 'a'.repeat(96)});
    // Forty-eight colours make a name of 48 letters longer than 96 characters; it keeps them all.
    assert.deepEqual({...servers.readName('^1a^2b'.repeat(24))},{name:'ab'.repeat(24),displayName:'^1a^2b'.repeat(24)});
    assert.match(serverLabel(row),/^Maple Club, Toujane, Search & Destroy/);
    view.setFilter('search','maple club');
    assert.deepEqual(view.state.rows.map(r => r.address),[address]);
    assert.equal(view.state.details.hostname,row.displayName);
    assert.equal(view.state.details.canJoin,true);
  } finally { servers.stop(); }
});

test('a selected directory address acquires its map, mode and roster from the reply', async () => {
  const {servers,sent,reply} = fixture(true);
  const view = await browser(servers);
  await servers.refresh('/route');
  try {
    view.page = 'servers';
    view.choose(address);
    assert.equal(view.state.details.unresolved, true);
    assert.equal(view.state.details.canJoin, false);
    assert.equal(view.state.details.map, '');
    reply(peer,sent[0].id,'\\protocol\\120\\hostname\\Test\\mapname\\mp_farmhouse\\gametype\\tdm');
    reply(peer,sent[1].id,'\n-1 48 "Guest"\n','statusResponse');
    view.render(true);
    assert.equal(view.state.selected, address);
    assert.equal(view.state.details.unresolved, false);
    assert.equal(view.state.details.canJoin, true);
    assert.equal(view.state.details.map, 'Farmhouse · Team Deathmatch');
    assert.deepEqual({...view.state.details.roster[0]}, {name:'Guest', score:'-1', ping:'48'});
  } finally { servers.stop(); }
});

test('every page calls a map and a game type the same, and search knows the place too', async () => {
  const {mapName, mapPlace, modeName, shortMode} = await launcherLib('names.ts');
  const own = await import(new URL('../../src/web/launcher/src/core/maps.ts', import.meta.url));
  assert.equal(mapName, own.mapName);
  assert.equal(modeName('sd'), own.modeName('sd'));
  assert.deepEqual([mapName('mp_farmhouse'), mapPlace('mp_farmhouse')], ['Farmhouse', 'Beltot, France']);
  assert.deepEqual([mapName('MP_DECOY'), mapPlace('MP_DECOY')], ['Decoy', 'El Alamein, Egypt']);
  assert.deepEqual([modeName(''), shortMode('sd'), mapPlace('mp_custom_park')], ['Unknown mode', 'S&D', '']);
  assert.equal(mapName('mp_custom_park'), 'Custom Park');
  assert.equal(mapName(''), 'Unknown map');
});
// export-end

test('a selected preview gets the next scheduled check without duplicating other checks', async () => {
  const {servers,transport,sent,reply,run} = fixture();
  const count = 430, last = '192.0.2.1:29389';
  const peers = Array.from({length:count}, (_,i) => Uint8Array.of(192,0,2,1,(28960+i)>>8,28960+i));
  transport.refreshServers = async ready => {
    transport.directoryReply = Uint8Array.from(peers.flatMap(p => [...p]));
    const info = Buffer.from('\\protocol\\118\\hostname\\Maple\\mapname\\mp_brecourt\\gametype\\dm\0');
    transport.directoryDetails = Uint8Array.of((count-1)&255,(count-1)>>8,42,0,...info);
    ready();
  };
  await servers.refresh('/route');
  // export-begin: app
  (await browser(servers)).choose(last);
  // export-else
  //| servers.prioritize(last);
  // export-end
  assert.equal(servers.servers.get(last).pending,true);
  assert.equal(sent.length,2);
  run(75);
  assert.deepEqual(sent[2].to,peers.at(-1));
  assert.deepEqual(sent[3].to,peers.at(-1));
  reply(peers.at(-1),sent[2].id,'\\protocol\\118\\hostname\\Oak');
  assert.equal(servers.servers.get(last).pending,true);
  reply(peers.at(-1),sent[3].id,'','statusResponse');
  assert.equal(servers.servers.get(last).pending,false);
  for (let i=2;i<count;++i) run(75);
  assert.equal(sent.length,2*count);
  assert.deepEqual(sent.filter(q=>q.command==='getinfo').map(q=>q.to),
    [peers[0],peers.at(-1),...peers.slice(1,-1)]);
  servers.stop();
});

test('refresh checks the closest previously occupied row per edition after player choices', async () => {
  const {servers,sent,transport,advance,reply} = fixture(true);
  const peers = Array.from({length:11}, (_,i) => Uint8Array.of(192,0,2,i+1,113,32));
  const key = i => servers.address(peers[i]);
  transport.refreshServers = async ready => {
    transport.directoryReply = Uint8Array.from(peers.flatMap(p => [...p]));
    ready();
  };
  function previous(i, fields) {
    servers.servers.set(key(i), {address:key(i), players:2, capacity:12, extended:false,
      pending:false, ping:10, ...fields});
  }
  previous(0,{players:0});
  previous(1,{locked:true});
  previous(2,{players:12});
  previous(3,{punkbuster:true});
  previous(4,{capacity:null});
  previous(5,{ping:95});
  previous(6,{ping:63});
  previous(7,{extended:true,ping:81});
  previous(8,{extended:true,ping:45});
  previous(9,{players:0});
  previous(10,{players:0});
  await servers.refresh('/route', null, [key(10)]);
  servers.prioritize(key(9));
  advance(225);
  const order = () => sent.filter(q => q.command==='getstatus').map(q => q.to[3]-1);
  assert.deepEqual(order(),[10,9,6,8]);
  assert.equal(servers.servers.get(key(8)).pending,true);
  reply(peers[8],sent.at(-1).id,'\\protocol\\118\\hostname\\Changed\\clients\\0');
  reply(peers[8],sent.at(-1).id,'\\shortversion\\1.3','statusResponse');
  assert.equal(servers.servers.get(key(8)).players,0);
  assert.equal(servers.servers.get(key(8)).extended,false);
  advance(800);
  assert.deepEqual(order(),[10,9,6,8,0,1,2,3,4,5,7]);
  servers.stop();
});

test('a busy gateway preview can move up without authorizing Join', async () => {
  const {servers,transport,sent,advance} = fixture(true);
  const cached = Buffer.from('\\protocol\\118\\hostname\\Maple\\mapname\\mp_brecourt\\gametype\\dm\\clients\\3\\sv_maxclients\\12\0');
  transport.directoryDetails = Uint8Array.of(2,0,35,0,...cached);
  await servers.refresh('/route');
  assert.deepEqual(sent[0].to,other);
  assert.equal(servers.servers.get(servers.address(other)).pending,true);
  advance(75);
  assert.deepEqual(sent[2].to,peer);
  servers.stop();
});

test('shared protocol previews check other occupied matches before empty rows', async () => {
  const {servers,sent,transport,advance} = fixture(true);
  const peers = Array.from({length:8}, (_,i) => Uint8Array.of(192,0,2,i+1,113,32));
  const preview = (index,ping,players,flags='') => [index,0,ping,0,...Buffer.from(
    '\\protocol\\118\\hostname\\Tree\\mapname\\mp_brecourt\\gametype\\dm\\clients\\'+players+
    '\\sv_maxclients\\12'+flags+'\0')];
  transport.refreshServers = async ready => {
    transport.directoryReply = Uint8Array.from(peers.flatMap(p => [...p]));
    transport.directoryDetails = Uint8Array.of(
      ...preview(0,5,0), ...preview(1,6,12), ...preview(2,7,5,'\\pswrd\\1'),
      ...preview(3,8,2,'\\pb\\1'), ...preview(4,44,2), ...preview(5,32,1),
      ...preview(6,87,9), ...preview(7,40,1));
    ready();
  };
  await servers.refresh('/route');
  servers.prioritize(servers.address(peers[6]));
  advance(550);
  assert.deepEqual(sent.filter(q=>q.command==='getstatus').map(q=>q.to[3]-1),[5,6,7,4,0,1,2,3]);
  assert.ok([...servers.servers.values()].every(s => s.pending && s.extended === null));
  servers.stop();
});

test('selecting the next occupied preview during discovery never repeats its check', async () => {
  const {servers,sent,transport,advance} = fixture(true);
  const last = Uint8Array.of(192,0,2,3,113,32);
  transport.refreshServers = async ready => {
    transport.directoryReply = Uint8Array.of(...peer,...other,...last);
    ready();
  };
  for (const [to,extended] of [[other,false],[last,true]]) {
    const address = servers.address(to);
    servers.servers.set(address,{address,extended,ping:50,players:2,capacity:8});
  }
  await servers.refresh('/route');
  servers.prioritize(servers.address(last));
  advance(150);
  assert.deepEqual(sent.filter(q=>q.command==='getstatus').map(q=>q.to),[other,last,peer]);
  servers.stop();
});

test('directory previews stay provisional until a fresh reply from the same address', async () => {
  const {servers,transport,sent,reply,run,timers} = fixture();
  const cached = name => Buffer.from('\\protocol\\118\\hostname\\'+name+'\\mapname\\mp_brecourt\\gametype\\dm\0','latin1');
  transport.directoryDetails = Uint8Array.of(0,0,45,0,...cached('Juniper'),2,0,80,0,...cached('Maple'));
  await servers.refresh('/route');
  assert.equal(servers.servers.size,2);
  assert.equal(servers.servers.get(address).name,'Juniper');
  assert.equal(servers.servers.get(address).players,null);
  assert.equal(servers.servers.get(address).ping,45);
  assert.equal(servers.servers.get(address).pending,true);
  reply(peer,'expired','\\protocol\\118\\hostname\\Stale');
  assert.equal(servers.servers.get(address).pending,true);
  reply(peer,sent[0].id,'\\protocol\\118\\hostname\\Oak');
  reply(peer,sent[1].id,'','statusResponse');
  assert.equal(servers.servers.get(address).pending,false);
  assert.equal(servers.servers.get(address).name,'Oak');
  run(75);
  while (timers.size) run(3000);
  assert.equal(servers.servers.size,1);
  let joined = false;
  await servers.refresh('/route',{address,join:()=>{ joined=true; }});
  assert.equal(servers.servers.size,0);
  while (timers.size) run(3000);
  assert.equal(joined,false);
});

test('the launcher shows the advertised PunkBuster requirement independently of a password', async () => {
  for (const [info, status, required] of [
    ['\\pb\\1', '', true],
    ['', '\\sv_punkbuster\\1', true],
    ['\\pb\\0', '', false],
    // What the original servers send: only the lowest byte of the number is the setting.
    ['\\pb\\12962305', '\\sv_punkbuster\\1', true],
    ['\\pb\\12962304', '\\sv_punkbuster\\0', false],
    ['', '', false],
  ]) {
    const {servers,sent,reply} = fixture(true);
    await servers.refresh('/route');
    reply(peer,sent[0].id,'\\protocol\\118'+info);
    reply(peer,sent[1].id,'\\protocol\\118'+status, 'statusResponse');
    const server = servers.servers.get(address);
    assert.equal(server.punkbuster,required);
    assert.equal(server.locked,false);
    servers.stop();
  }
});

// export-begin: app
test('a server that needs PunkBuster is said to in the list, the details and Connect to Address, and can be hidden', async () => {
  const {serverLabel} = await launcherLib('names.ts');
  const {servers} = fixture();
  const view = await browser(servers);
  view.page = 'servers';
  const base = {pending: false, name: 'Oak', map: 'mp_burgundy', mode: 'tdm', mod: '', ping: 20, players: 7, capacity: 22, locked: false, extended: false, roster: []};
  servers.servers.set(address, {...base, address, punkbuster: true});
  servers.servers.set('192.0.2.2:28960', {...base, address: '192.0.2.2:28960', name: 'Elm', punkbuster: false});
  view.render();
  view.choose(address);
  assert.equal(view.state.details.punkbuster, true);
  assert.equal(view.state.details.facts.find(([name]) => name === 'Access')[1], 'Open');
  view.choose('192.0.2.2:28960');
  assert.equal(view.state.details.punkbuster, false);
  assert.match(serverLabel(servers.servers.get(address)), /, needs PunkBuster$/);
  // A saved address that has not answered is not called anything.
  assert.doesNotMatch(serverLabel({address, unresolved: true, pending: false, reason: 'No compatible reply'}), /PunkBuster/);
  view.setFilter('noPunkbuster', true);
  assert.deepEqual(view.state.rows.map(row => row.name), ['Elm']);
  view.clearFilters();
  assert.equal(view.state.rows.length, 2);
  view.state.connect = {...view.state.connect, target: address, asked: address, check: 'ready', server: servers.servers.get(address)};
  assert.deepEqual({...view.connectLine()}, {tone: 'warn', text: 'Oak answered · Burgundy · 7 of 22 players · 20 ms · needs PunkBuster',
    help: 'CoD2 Unbound doesn’t include it, and this server lets nobody in without it.'});
  view.stop();
});
// export-end

// export-begin: app
// The cases the Mac launcher writes for all the launchers.
for (const {key, value, packet, on} of JSON.parse(readFileSync(
  new URL('../launcher/fixtures/core-parity/wire.json', import.meta.url), 'utf8')).punkbuster) {
  test(`PunkBuster is ${on ? 'on' : 'off'} for ${key} ${JSON.stringify(value)}`, () => {
    const {servers} = fixture(true);
    const [, info] = Buffer.from(packet, 'base64').toString('latin1').split('\n');
    const fields = servers.fields(info);
    const row = servers.row(address, key === 'pb' ? {info:fields} : {status:fields}, false);
    assert.equal(row.punkbuster, on);
  });
}
// export-end

test('cold refresh checks a requested saved row first without sending to an unlisted address', async () => {
  const {servers,sent,run,reply,transport,timers} = fixture(true);
  const peers = Array.from({length:430}, (_,i) => Uint8Array.of(192,0,2,1,(28960+i)>>8,28960+i));
  transport.refreshServers = async ready => {
    transport.directoryReply = Uint8Array.from(peers.flatMap(p => [...p]));
    ready();
  };
  const last = '192.0.2.1:29389';
  await servers.refresh('/route', null, ['192.0.2.2:30000',last,last,address]);
  assert.equal(sent.length,2);
  assert.deepEqual(sent[0].to,peers.at(-1));
  assert.equal(servers.servers.size,0);
  reply(peers.at(-1),sent[0].id,'\\protocol\\118\\hostname\\Maple');
  reply(peers.at(-1),sent[1].id,'\\shortversion\\1.4.6.8','statusResponse');
  assert.equal(servers.servers.get(last).extended,true);
  assert.equal(servers.servers.get(last).pending,false);
  run(75);
  assert.deepEqual(sent[2].to,peer);
  servers.preferList([last,'192.0.2.1:29388']);
  run(75);
  assert.deepEqual(sent[4].to,peers.at(-2));
  for (let i=3;i<peers.length;i++) run(75);
  assert.equal(sent.length,860);
  assert.deepEqual(sent.filter(q=>q.command==='getinfo').map(q=>q.to),
    [peers.at(-1),peer,peers.at(-2),...peers.slice(1,-2)]);
  servers.stop();
  assert.equal(timers.size,0);
  await servers.refresh('/route',{address,join:()=>{}},[last]);
  assert.deepEqual(sent.slice(-2).map(q=>q.to),[peer,peer]);
  assert.deepEqual([...timers.values()].map(t=>t.delay).sort(),[1000,3000]);
  run(1000);
  assert.deepEqual(sent.slice(860).map(q=>q.to),[peer,peer,peer,peer]);
  servers.stop();
  assert.equal(timers.size,0);
});

test('refresh keeps old rows provisional until the directory and fresh replies arrive', async () => {
  const {servers,transport,sent,reply,run,timers} = fixture();
  const confirm = (from, index, name) => {
    reply(from,sent[index].id,'\\protocol\\118\\hostname\\'+name+'\\mapname\\mp_brecourt\\gametype\\tdm');
    reply(from,sent[index+1].id,'\\clients\\1\n3 47 "Player"', 'statusResponse');
  };
  await servers.refresh('/route');
  confirm(peer,0,'Oak');
  run(75);
  confirm(other,2,'Pine');
  assert.equal(servers.servers.get(address).roster.length,1);
  transport.refreshServers = async ready => {
    transport.directoryReply = peer;
    ready();
  };
  const again = servers.refresh('/route');
  assert.equal(servers.servers.size,2);
  assert.equal(servers.servers.get(address).pending,true);
  assert.equal(servers.servers.get(address).roster,null);
  await again;
  assert.equal(servers.servers.size,1);
  assert.equal(servers.servers.get(address).name,'Oak');
  confirm(peer,0,'Yesterday');
  assert.equal(servers.servers.get(address).pending,true);
  confirm(peer,4,'Maple');
  assert.equal(servers.servers.get(address).pending,false);
  assert.equal(servers.servers.get(address).name,'Maple');
  await servers.refresh('/route');
  run(3000);
  assert.equal(servers.servers.size,0);
  assert.equal(timers.size,0);
  assert.equal(sent.length,8);
});

test('saved servers on no list are asked through the relay and join the list with their own reply', async () => {
  const {servers,transport,sent,reply,advance,messages} = fixture();
  const saved = ['198.51.100.7:28960','198.51.100.8:28960','198.51.100.9:28960', address];
  const asked = [], answers = new Map(saved.map(server => [server, Promise.withResolvers()]));
  transport.findServer = server => { asked.push(server); return answers.get(server).promise; };
  transport.refreshServers = async ready => { transport.directoryReply = peer; ready(); };
  const refresh = servers.refresh('/route', null, [], [...saved, saved[0]]);
  await new Promise(resolve => setImmediate(resolve));
  // The listed one needs no question of its own.
  assert.deepEqual(asked, saved.slice(0,3));
  assert.deepEqual([...servers.unresolved.keys()], [address, ...saved.slice(0,3)]);
  reply(peer,sent[0].id,'\\protocol\\118\\hostname\\Oak');
  reply(peer,sent[1].id,'','statusResponse');
  assert(!messages.at(-1)?.startsWith('Updated'));
  advance(500);
  const from = Uint8Array.of(198,51,100,7,113,32);
  answers.get(saved[0]).resolve({result:'answered', address:saved[0], peer:from});
  answers.get(saved[1]).resolve({result:'silent'});
  answers.get(saved[2]).reject(Error('offline'));
  await refresh;
  assert.deepEqual(sent.slice(2).map(query => query.to), [from, from]);
  assert.equal(known(servers, saved[1]), 'unavailable');
  assert.equal(known(servers, saved[2]), 'missing');
  reply(from,sent[2].id,'\\protocol\\118\\hostname\\Pine');
  reply(from,sent[3].id,'','statusResponse');
  assert.equal(servers.servers.get(saved[0]).name,'Pine');
  assert.match(messages.at(-1), /^Updated/);
  servers.stop();
});

test('a stopped refresh keeps what answered and hears nothing more', async () => {
  const {servers,transport,sent,reply,advance,timers,messages} = fixture();
  const other = Uint8Array.of(192,0,2,2,113,32);
  const second = '192.0.2.2:28960';
  transport.findServer = async () => ({result:'answered', address:second, peer:other});
  transport.refreshServers = async ready => { transport.directoryReply = peer; ready(); };
  await servers.refresh('/route', null, [], [second]);
  reply(peer,sent[0].id,'\\protocol\\118\\hostname\\Oak');
  reply(peer,sent[1].id,'','statusResponse');
  advance(500);
  const late = sent.find(query => query.to[3] === 2);
  assert(late);
  servers.halt('Refresh stopped');
  assert.equal(messages.at(-1), 'Refresh stopped');
  assert.equal(timers.size, 0);
  reply(other,late.id,'\\protocol\\118\\hostname\\Late');
  assert.deepEqual([...servers.servers.keys()], [address]);
  assert.equal(servers.servers.get(address).pending, false);
  assert.equal(servers.unresolved.size, 0);
});

test('one server can be asked again beside the list, and silence takes nothing away', async () => {
  const {servers,transport,sent,reply,advance} = fixture();
  transport.refreshServers = async ready => { transport.directoryReply = peer; ready(); };
  await servers.refresh('/route');
  reply(peer,sent[0].id,'\\protocol\\118\\hostname\\Oak\\clients\\1');
  reply(peer,sent[1].id,'','statusResponse');
  let answer = servers.ask('/route', address, true);
  await new Promise(resolve => setImmediate(resolve));
  assert.equal(servers.servers.get(address).pending, false);
  reply(peer,sent[2].id,'\\protocol\\118\\hostname\\Oak\\clients\\7');
  reply(peer,sent[3].id,'','statusResponse');
  assert.equal((await answer).server.players, 7);
  assert.equal(servers.servers.get(address).players, 7);
  // One lost pair is repeated within the deadline.
  answer = servers.ask('/route', address, true);
  await new Promise(resolve => setImmediate(resolve));
  advance(1000);
  assert.equal(sent.length, 8);
  advance(2000);
  assert.deepEqual({...await answer}, {result:'silent', address, server:null});
  assert.equal(servers.servers.get(address).players, 7);
  // Leaving the page answers whoever still waits.
  answer = servers.ask('/route', address);
  await new Promise(resolve => setImmediate(resolve));
  servers.stop();
  assert.equal((await answer).result, 'silent');
});

test('protocol 118 alone leaves a first visit unresolved and cannot overwrite a confirmed Original server', async () => {
  const {servers,transport,sent,reply,advance,timers} = fixture(true);
  transport.refreshServers = async ready => { transport.directoryReply = peer; ready(); };
  const info = '\\protocol\\118\\hostname\\Maple\\gametype\\tdm\\mapname\\mp_autumn\\game\\league';
  for (const [version, extended, lastKnown] of [
    [null, null, false],
    ['1.3', false, false],
    [null, false, true],
    ['1.4.6.8', true, false],
  ]) {
    await servers.refresh('/route');
    const id = sent.at(-1).id;
    reply(peer,id,info);
    if (version) reply(peer,id,'\\shortversion\\'+version,'statusResponse');
    advance(3000);
    const row=servers.servers.get(address);
    assert.equal(row.extended,extended);
    assert.equal(row.lastKnownEdition,lastKnown);
    assert.equal(row.pending,false);
    assert.equal(row.mod,'league');
    assert.equal(row.map,'mp_autumn');
    assert.equal(timers.size,0);
  }
  assert.equal(sent.length,10);
});

test('a live 118 refresh without a version can reuse only a recent CoD2x confirmation for the same server', async () => {
  for (const change of ['none','new name','explicit stock','expired','no reply','preview only']) {
    const {servers,transport,sent,reply,advance,timers} = fixture(true);
    transport.refreshServers = async ready => { transport.directoryReply = peer; ready(); };
    const info = '\\protocol\\118\\hostname\\Maple\\gametype\\tdm\\mapname\\mp_brecourt\\clients\\1';
    if (change==='preview only') {
      transport.directoryDetails = Uint8Array.of(0,0,42,0,...Buffer.from(info.replace('118','120')+'\0'));
    } else {
      await servers.refresh('/route');
      reply(peer,sent[0].id,info);
      reply(peer,sent[1].id,'\\shortversion\\1.4.6.8\\fs_game\\oldmod\n5 44 "Guest"', 'statusResponse');
      assert(servers.servers.get(address).extended);
    }

    if (change==='expired') advance(60001);
    await servers.refresh('/route');
    assert(servers.servers.get(address).pending);
    assert.equal(known(servers,address),'checking');
    const fresh = info.replace('mp_brecourt','mp_autumn').replace('clients\\1','clients\\6')+'\\game\\league';
    if (change!=='no reply') reply(peer,sent.at(-1).id,change==='new name'?fresh.replace('Maple','Birch'):fresh);
    if (change==='explicit stock') reply(peer,sent.at(-1).id,'\\shortversion\\1.3','statusResponse');
    advance(3000);
    const row=servers.servers.get(address);
    assert.equal(timers.size,0);
    if (change==='no reply') {
      assert(!row);
      assert.equal(known(servers,address),'unavailable');
      continue;
    }
    assert.equal(row.extended,change==='none' ? true : change==='explicit stock' ? false : null,change);
    assert.equal(row.lastKnownEdition,change==='none',change);
    assert.equal(row.players,6);
    assert.equal(row.map,'mp_autumn');
    assert.equal(row.mod,'league');
    assert.equal(row.roster?.length??0,0);
    assert.equal(known(servers,address),'ready');
    if (change==='none') {
      // A partial refresh cannot renew its own edition evidence.
      advance(57500);
      await servers.refresh('/route');
      reply(peer,sent.at(-1).id,fresh);
      advance(3000);
      assert.equal(servers.servers.get(address).extended,null);
    }
    servers.stop();
  }
});

test('a partial directory preview cannot demote a confirmed CoD2x row during refresh', async () => {
  const {servers,transport,sent,reply} = fixture(true);
  transport.refreshServers = async ready => {
    transport.directoryReply = peer;
    ready();
  };
  const info = '\\protocol\\118\\hostname\\Maple\\mapname\\mp_brecourt\\gametype\\tdm';
  const status = '\\shortversion\\1.4.6.8\\fs_game\\league\n3 47 "Player"';
  await servers.refresh('/route');
  reply(peer,sent[0].id,info);
  reply(peer,sent[1].id,status,'statusResponse');
  assert.equal(servers.servers.get(address).extended,true);

  transport.directoryDetails = Uint8Array.of(0,0,42,0,...Buffer.from(info+'\0'));
  await servers.refresh('/route');
  const preview = servers.servers.get(address);
  assert.equal(preview.extended,true);
  assert.equal(preview.mod,'league');
  assert.equal(preview.pending,true);
  assert.equal(preview.roster,null);
  reply(peer,sent[2].id,info);
  assert.equal(known(servers,address),'checking');
  reply(peer,sent[3].id,status,'statusResponse');
  assert.equal(servers.servers.get(address).extended,true);
  assert.equal(known(servers,address),'ready');

  await servers.refresh('/route');
  reply(peer,sent[4].id,info);
  reply(peer,sent[5].id,'\\shortversion\\1.3','statusResponse');
  assert.equal(servers.servers.get(address).extended,false);
  assert.equal(servers.servers.get(address).mod,'');
  assert.equal(sent.length,6);

  // Some servers call the game's own folder a mod.
  await servers.refresh('/route');
  reply(peer,sent[6].id,info);
  reply(peer,sent[7].id,'\\shortversion\\1.3\\fs_game\\main','statusResponse');
  assert.equal(servers.servers.get(address).mod,'');
  servers.stop();
});

test('cold directory rows can be selected before any details arrive', async () => {
  const {servers,transport,sent,reply,run} = fixture(true);
  const target = Uint8Array.of(192,0,2,3,113,32);
  const last = '192.0.2.3:28960';
  transport.refreshServers = async ready => {
    transport.directoryReply = Uint8Array.of(...peer,...peer,...other,...target);
    ready();
  };
  await servers.refresh('/route');
  assert.deepEqual([...servers.unresolved.keys()], [address,'192.0.2.2:28960',last]);
  assert.equal(servers.servers.size,0);
  servers.prioritize(last);
  assert.equal(sent.length,2);
  run(75);
  assert.deepEqual(sent[2].to,target);
  reply(target,sent[2].id,'\\protocol\\118\\hostname\\Oak');
  assert(servers.unresolved.has(last));
  assert(!servers.servers.has(last));
  reply(target,sent[3].id,'\\protocol\\120','statusResponse');
  assert(!servers.unresolved.has(last));
  assert(servers.servers.get(last).extended);
  assert.equal(servers.servers.get(last).pending,false);
  run(75);
  assert.deepEqual(sent[4].to,other);
  run(3000);
  assert(!servers.unresolved.has(address));
  assert.equal(servers.unresolved.size,1);
  servers.stop();
  assert.equal(servers.unresolved.size,0);
  await servers.refresh('/route', {address:last});
  assert.equal(servers.unresolved.size,0);
  assert.deepEqual(sent[6].to,target);
  servers.stop();
});

test('cold server details appear while the roster is pending without assuming the edition', async () => {
  const info = '\\protocol\\118\\hostname\\Maple\\mapname\\mp_brecourt\\gametype\\tdm\\clients\\3\\sv_maxclients\\16';
  const {servers,sent,reply,run,timers} = fixture(true);
  await servers.refresh('/route');
  reply(peer,sent[0].id,info);
  const preview = servers.servers.get(address);
  assert(preview?.pending);
  assert.equal(servers.unresolved.has(address),false);
  assert.equal(preview.name,'Maple');
  assert.equal(preview.players,3);
  assert.equal(preview.capacity,16);
  assert.equal(preview.mode,'tdm');
  assert.equal(preview.map,'mp_brecourt');
  assert.equal(preview.roster,null);
  assert.equal(preview.checkingEdition,true);
  assert.equal(known(servers,address),'checking');
  reply(peer,sent[1].id,'\\shortversion\\1.4.6.8\\fs_game\\league','statusResponse');
  assert.equal(known(servers,address),'ready');
  assert.equal(servers.servers.get(address).extended,true);
  assert.equal(servers.servers.get(address).checkingEdition,false);
  assert.equal(servers.servers.get(address).mod,'league');
  run(75);
  reply(other,sent[2].id,info);
  run(3000);
  assert.equal(servers.servers.size,2);
  assert.equal(timers.size,0);
  assert.equal(sent.length,4);
  servers.stop();

  let joins = 0;
  await servers.refresh('/route',{address,join:()=>joins++});
  reply(peer,sent[4].id,info);
  assert.equal(servers.servers.size,0);
  assert.equal(joins,0);
  reply(peer,sent[5].id,'\\shortversion\\1.3','statusResponse');
  assert.equal(joins,1);
  servers.stop();
});

test('one missed status reply does not route a CoD2x invitation to Original', async () => {
  const {servers,sent,reply,run,timers} = fixture(true);
  const joined = [];
  await servers.refresh('/route', {address, join:() => joined.push(servers.servers.get(address).extended)});
  reply(peer,sent[0].id,'\\protocol\\118\\hostname\\Maple');
  run(1000);
  assert.deepEqual(sent[2],sent[1]);
  assert.deepEqual(joined,[]);
  reply(peer,'old','\\protocol\\120','statusResponse');
  assert.deepEqual(joined,[]);
  reply(peer,sent[2].id,'\\protocol\\120\\shortversion\\1.4.6.8\\fs_game\\league','statusResponse');
  assert.deepEqual(joined,[true]);
  assert.equal(servers.servers.get(address).mod,'league');
  assert.equal(timers.size,0);
});

test('a busy list retries each missing version before its own deadline within the relay limit', async () => {
  const {servers,sent,reply,transport,timers,advance} = fixture(true);
  const peers = Array.from({length:48}, (_,i) => Uint8Array.of(192,0,2,1,(28960+i)>>8,28960+i));
  transport.refreshServers = async () => { transport.directoryReply = Uint8Array.from(peers.flatMap(p => [...p])); };
  await servers.refresh('/route');
  const times = [], first = new Map();
  for (let ms=0; ms<9000; ms++) {
    advance(1);
    while (times.length < sent.length) {
      const {to,id,command} = sent[times.length];
      times.push(ms);
      if (command==='getinfo') {
        reply(to,id,'\\protocol\\118\\hostname\\Maple');
      } else if (!first.has(id)) {
        first.set(id,ms);
      } else {
        assert(ms-first.get(id)<3000);
        reply(to,id,'\\protocol\\120\\fs_game\\league','statusResponse');
      }
    }
  }
  assert.equal(first.size,48);
  assert.equal(servers.servers.size,48);
  assert.equal([...servers.servers.values()].filter(row => row.extended && !row.pending).length,48);
  assert.equal(times.length,3*48);
  assert(times.every((ms,i) => i<32 || ms-times[i-32]>=1000));
  assert.equal(timers.size,0);
});

test('queued status retries stop on a late answer, refresh cancellation or the original deadline', async () => {
  for (const reason of ['answer','stop','deadline']) {
    const {servers,sent,reply,timers,advance} = fixture(true);
    await servers.refresh('/route');
    advance(75);
    for (const i of [0,2]) reply(sent[i].to,sent[i].id,'\\protocol\\118\\hostname\\Maple');
    advance(1000);
    assert.deepEqual(sent.slice(4),[sent[1]]);
    if (reason==='answer') reply(other,sent[3].id,'\\protocol\\120','statusResponse');
    if (reason==='stop') servers.stop();
    advance(2000);
    assert.equal(sent.length,reason==='deadline'?6:5);
    assert.equal(timers.size,0);
    if (reason!=='stop') assert.equal(servers.servers.get(address).pending,false);
  }
});

const fullStatus = '\\protocol\\120\\shortversion\\1.4.6.8\\sv_hostname\\Maple\\mapname\\mp_brecourt' +
  '\\g_gametype\\tdm\\sv_maxclients\\16\\sv_privateClients\\0\\sv_punkbuster\\0\\pswrd\\1\\mod\\1\\fs_game\\league\n5 42 "Guest"\n';

test('a complete priority status finishes a saved row or invitation even if info is lost', async () => {
  for (const link of [false,true]) {
    const {servers,sent,reply,advance,timers} = fixture(true);
    const target = '192.0.2.2:28960';
    const joined = [];
    const invite = link ? {address:target,join:() => joined.push(servers.servers.get(target).extended)} : null;
    await servers.refresh('/route',invite,[target]);
    assert.deepEqual(sent[1].to,other);
    advance(18);
    reply(other,sent[1].id,fullStatus.replace('120','118'),'statusResponse');
    assert.equal(known(servers,target),'ready');
    const row = servers.servers.get(target);
    assert.equal(row.ping,18);
    assert(row.extended && row.locked && !row.pending);
    assert.equal(row.players,1);
    assert.equal(row.capacity,16);
    assert.equal(row.roster[0].name,'Guest');
    // No second launch or overwrite when the paired info reaches us late.
    reply(other,sent[0].id,'\\protocol\\118\\hostname\\Old');
    advance(3100);
    assert.equal(servers.servers.get(target),row);
    assert.deepEqual(joined,link ? [true] : []);
    if (link) assert.equal(sent.length,2);
    assert.equal(timers.size,0);
  }
});

async function statusList() {
  const f = fixture(true);
  await f.servers.refresh('/route');
  f.reply(peer,f.sent[0].id,'\\protocol\\118\\hostname\\First');
  f.reply(peer,f.sent[1].id,fullStatus,'statusResponse');
  f.advance(75);
  return f;
}

test('complete status supplies a background row without a second request', async () => {
  const {servers,sent,reply,timers} = await statusList();
  assert.deepEqual(sent.map(q=>q.command),['getinfo','getstatus','getstatus']);
  reply(other,sent[2].id,fullStatus,'statusResponse');
  const row=servers.servers.get('192.0.2.2:28960');
  assert.equal(row.name,'Maple');
  assert.equal(row.map,'mp_brecourt');
  assert.equal(row.mode,'tdm');
  assert.equal(row.players,1);
  assert.equal(row.capacity,16);
  assert.equal(row.roster[0].name,'Guest');
  assert(row.locked && row.extended && !row.pending);
  assert.equal(row.mod,'league');
  assert.equal(timers.size,0);
});

test('private slots, incomplete fields and broken rosters still need public info', async () => {
  for (const status of [fullStatus.replace('Clients\\0','Clients\\2'),
                        fullStatus.replace('\\sv_privateClients\\0',''),
                        fullStatus.replace('\\pswrd\\1',''),fullStatus.replace('"Guest"','Guest')]) {
    const {servers,sent,reply,advance,timers} = await statusList();
    reply(other,sent[2].id,status,'statusResponse');
    advance(300);
    assert.deepEqual(sent.slice(2).map(q=>q.command),['getstatus','getinfo']);
    assert.equal(known(servers,'192.0.2.2:28960'),'checking');
    reply(other,sent[3].id,'\\protocol\\118\\hostname\\Maple\\clients\\1\\sv_maxclients\\14');
    const row=servers.servers.get('192.0.2.2:28960');
    assert.equal(row.capacity,14);
    assert(row.extended && !row.pending);
    assert.equal(timers.size,0);
  }
});

test('missing status falls back to timed info and one version retry without inflating ping', async () => {
  const {servers,sent,reply,advance,timers} = await statusList();
  advance(250);
  assert.equal(sent[3].command,'getinfo');
  advance(30);
  reply(other,sent[3].id,'\\protocol\\118\\hostname\\Maple\\gametype\\tdm\\mapname\\mp_brecourt');
  advance(1000);
  assert.deepEqual(sent[4],sent[2]);
  reply(other,sent[4].id,fullStatus,'statusResponse');
  const row=servers.servers.get('192.0.2.2:28960');
  assert(row.extended && !row.pending);
  assert.equal(row.ping,30);
  assert.equal(timers.size,0);
});

test('an empty Original roster supplies zero players and no mod, with no delayed query', async () => {
  const {servers,sent,reply,advance,timers} = await statusList();
  const stock=fullStatus.split('\n')[0].replace('120','118').replace('1.4.6.8','1.3')
    .replace('\\mod\\1\\fs_game\\league','\\mod\\0')+'\n';
  reply(other,sent[2].id,stock,'statusResponse');
  advance(3000);
  const row=servers.servers.get('192.0.2.2:28960');
  assert.equal(row.players,0);
  assert.equal(row.mod,'');
  assert(!row.extended && !row.pending);
  assert.equal(sent.length,3);
  assert.equal(timers.size,0);
});

test('one lost public count is retried for reserved slots, including join links', async () => {
  const reserved = fullStatus.replace('Clients\\0','Clients\\2');
  for (const link of [false,true]) {
    const f = link ? fixture(true) : await statusList();
    let joined = 0;
    if (link) await f.servers.refresh('/route',{address,join:() => ++joined});
    const from = link ? peer : other;
    const target = link ? address : '192.0.2.2:28960';
    const id = f.sent.at(-1).id;
    f.advance(10);
    f.reply(from,id,reserved,'statusResponse');
    f.advance(500);
    const info = () => f.sent.filter(q => q.command==='getinfo' && q.id===id);
    assert.equal(info().length,1);
    f.advance(700);
    assert.deepEqual(info(),[info()[0],info()[0]]);
    assert.equal(joined,0);
    // One of the two private slots is occupied. Total minus reserved is wrong.
    f.reply(from,id,'\\protocol\\118\\hostname\\Maple\\clients\\1\\sv_maxclients\\15');
    const row = f.servers.servers.get(target);
    assert.equal(row.capacity,15);
    assert.equal(row.ping,10);
    assert.equal(row.roster.length,1);
    assert(row.extended && !row.pending);
    assert.equal(joined,Number(link));
    assert.equal(f.timers.size,0);
  }
});

test('lost public counts never turn reserved slots into public capacity', async () => {
  const {servers,sent,reply,advance,timers} = await statusList();
  reply(other,sent[2].id,fullStatus.replace('Clients\\0','Clients\\2'),'statusResponse');
  advance(4000);
  const row=servers.servers.get('192.0.2.2:28960');
  assert.equal(row.capacity,null);
  assert.equal(row.players,1);
  assert(!row.pending && row.extended);
  assert.deepEqual(sent.slice(2).map(s=>s.command),['getstatus','getinfo','getinfo']);
  assert.equal(timers.size,0);
});

test('a silent invitation gets one more pair within the same three-second deadline', async () => {
  for (const outcome of ['reply','stop','silent','partial']) {
    const {servers,sent,reply,advance,timers,messages} = fixture(true);
    let joined = 0;
    await servers.refresh('/route',{address,join:() => ++joined});
    advance(900);
    assert.equal(sent.length,2);
    if (outcome==='stop') {
      servers.stop();
      advance(3000);
      assert.equal(sent.length,2);
      assert.equal(timers.size,0);
      continue;
    }
    advance(100);
    assert.deepEqual(sent.slice(2),sent.slice(0,2));
    advance(20);
    const id = sent[2].id;
    if (outcome==='reply') {
      reply(peer,id,fullStatus,'statusResponse');
      reply(peer,id,'\\protocol\\118\\hostname\\Maple');
      reply(peer,id,fullStatus,'statusResponse');
      assert.equal(joined,1);
      const row = servers.servers.get(address);
      assert(row.extended);
      assert.equal(row.ping,20);
    } else {
      if (outcome==='partial') reply(peer,id,'\\protocol\\118\\hostname\\Maple');
      advance(1979);
      assert.equal(joined,0);
      assert.equal(servers.waiting.size,1);
      advance(1);
      assert.equal(joined,Number(outcome==='partial'));
      if (outcome==='silent') assert.match(messages.at(-1),/linked server did not send/);
    }
    assert.equal(sent.length,outcome==='partial'?5:4);
    assert.equal(timers.size,0);
  }
});

test('a late invitation can identify its edition after only the repeated info arrives', async () => {
  for (const version of ['1.3','1.4.6.8','1.4.7.1-test.3','cancel','known','late status']) {
    const {servers,sent,reply,advance,timers} = fixture(true);
    const joined=[];
    await servers.refresh('/route',{address,join:()=>joined.push(servers.servers.get(address).extended)});
    advance(1020);
    const id=sent[2].id;
    const info='\\protocol\\118\\hostname\\Maple'+(version==='known'?'\\shortversion\\1.3':'');
    reply(peer,id,info);
    reply(peer,id,info);
    if (version==='cancel') servers.stop();
    if (version==='late status') reply(peer,id,'\\shortversion\\1.3','statusResponse');
    advance(1000);
    if (version.startsWith('1.')) {
      assert.deepEqual(sent[4],sent[1]);
      assert.deepEqual(joined,[]);
      reply(peer,id,'\\shortversion\\'+version,'statusResponse');
      assert.deepEqual(joined,[version!=='1.3']);
    }
    advance(3000);
    assert.deepEqual(joined,version==='cancel'?[]:[version.startsWith('1.4.')]);
    assert.equal(sent.length,version.startsWith('1.')?5:4);
    assert.equal(timers.size,0);
  }
});

test('slow complete status replies avoid redundant background requests without delaying a selection', async () => {
  const {servers,sent,reply,transport,timers,advance} = fixture(true);
  const peers = Array.from({length:50}, (_,i) => Uint8Array.of(192,0,2,i+1,113,32));
  transport.refreshServers = async () => { transport.directoryReply = Uint8Array.from(peers.flatMap(p => [...p])); };
  await servers.refresh('/route');
  const times = [], arrivals = new Map();
  for (let ms=0;ms<5000;ms++) {
    if (ms===620) servers.prioritize('192.0.2.50:28960');
    advance(1);
    for (const {to,id} of arrivals.get(ms) || []) reply(to,id,fullStatus,'statusResponse');
    while (times.length<sent.length) {
      const q = sent[times.length];
      times.push(ms);
      if (q.command==='getstatus') arrivals.set(ms+320,[q]);
    }
  }
  assert.equal(servers.servers.size,50);
  assert([...servers.servers.values()].every(row => !row.pending && row.extended));
  assert.equal(sent.filter(q=>q.command==='getstatus').length,50);
  assert.deepEqual(sent.filter(q=>q.command==='getinfo').map(q=>q.to[3]),[1,2,3,4,5,50]);
  assert(times.every((ms,i) => i<32 || ms-times[i-32]>=1000));
  assert.equal(timers.size,0);
});

test('a late reply leaves time for fallback and a version retry, and refresh resets the wait', async () => {
  const {servers,sent,reply,transport,advance,timers} = fixture(true);
  const peers = Array.from({length:10}, (_,i) => Uint8Array.of(192,0,2,i+1,113,32));
  transport.refreshServers = async () => { transport.directoryReply = Uint8Array.from(peers.flatMap(p => [...p])); };
  await servers.refresh('/route');
  advance(650);
  reply(peer,sent[1].id,fullStatus,'statusResponse');
  advance(25);
  const last = sent.at(-1);
  assert.equal(last.to[3],10);
  assert.equal(last.command,'getstatus');
  advance(499);
  assert.equal(sent.at(-1),last);
  advance(1);
  assert.deepEqual(sent.at(-1),{...last,command:'getinfo'});
  advance(400);
  reply(last.to,last.id,'\\protocol\\118\\hostname\\Maple');
  advance(1000);
  assert.deepEqual(sent.at(-1),last);
  advance(400);
  reply(last.to,last.id,fullStatus,'statusResponse');
  assert.equal(servers.servers.get('192.0.2.10:28960').pending,false);
  await servers.refresh('/route');
  reply(peer,sent.at(-1).id,fullStatus,'statusResponse');
  advance(75);
  const next = sent.at(-1);
  advance(250 + 38);
  assert(sent.some(q=>q.id===next.id && q.command==='getinfo'));
  servers.stop();
  assert.equal(timers.size,0);
});

test('a row keeps what the server said, and marks what its two replies disagree on', () => {
  const {servers} = fixture();
  const status = new Map([['sv_hostname','Old Guard'],['g_competitive','1'],['mapname','mp_toujane']]);
  const info = new Map([['g_competitive','0'],['mapname','mp_toujane'],['protocol','118']]);
  const {fields, conflicts, observedAt} = servers.claims({info, status});
  assert.deepEqual({...fields}, {sv_hostname:'Old Guard', g_competitive:'0', mapname:'mp_toujane', protocol:'118'});
  assert.deepEqual([...conflicts], ['g_competitive']);
  assert.equal(typeof observedAt, 'number');
  assert.deepEqual([...servers.claims({status}).conflicts], []);
  const both = (full, short) => { const {fields, conflicts} = servers.claims({status:new Map([['protocol',full]]), info:new Map([['protocol',short]])}); return [fields.protocol, ...conflicts]; };
  assert.deepEqual(both('120', '118'), ['120'], 'a CoD2x server');
  assert.deepEqual(both('118', '120'), ['120', 'protocol']);
});

// A relay that asks the servers for everybody. `answers` are what its list requests give, one after the other.
function sharing(page, answers) {
  const asked = [];
  Object.assign(page.transport, {ensured:0, async ensureRoute() { ++this.ensured; }, async refreshServers(ready, options) {
    const {rows = [], left} = answers[Math.min(asked.length, answers.length - 1)];
    asked.push({...options});
    this.directoryReply = left === null ? null : Uint8Array.from(rows.flatMap(([ip]) => [192,0,2,ip,113,32]));
    this.directoryDetails = Uint8Array.from(rows.flatMap(([, text], index) =>
      text ? [index, 0, 40, 0, ...Buffer.from('\\protocol\\118' + text, 'latin1'), 0] : []));
    this.directoryLeft = left ? {missing:left[0], unfinished:left[1]} : undefined;
    this.directoryMark = left ? asked.length * 10 : undefined;
  }});
  return asked;
}
const settled = () => new Promise(resolve => setImmediate(resolve));
const oak = '\\shortversion\\1.3\\hostname\\Oak\\mapname\\mp_toujane\\gametype\\sd\\clients\\3\\sv_maxclients\\16';
const elm = oak.replace('Oak', 'Elm').replace('1.3', '1.4.6');

test('the relay\'s rows fill the list, and the page asks none of those servers', async () => {
  const page = fixture(true), {servers, sent, messages, advance, timers} = page;
  const asked = sharing(page, [
    {rows:[[1, oak], [2], [3], [4]], left:[3, 0]}, {rows:[[2, elm.replace('\\sv_maxclients\\16', '')]], left:[2, 1]},
    {rows:[], left:[1, 1]}, {rows:[[3, oak]], left:[0, 1]}, {rows:[[2, elm]], left:[0, 0]}]);
  await servers.refresh('/route');
  assert.deepEqual([...servers.servers.keys()], [address]);
  const row = servers.servers.get(address);
  assert.deepEqual([row.pending, row.relayed, row.extended, row.players, row.capacity, row.ping, row.roster], [false, true, false, 3, 16, 40, null]);
  assert.equal(servers.unresolved.size, 3);
  assert(!messages.some(message => message?.startsWith('Updated')));
  advance(300); await settled();
  assert.equal(servers.servers.get('192.0.2.2:28960').extended, true);
  assert(!servers.servers.get('192.0.2.2:28960').capacity);
  advance(750); await settled();
  assert.equal(servers.unresolved.size, 2);
  advance(750); await settled();
  // Every server was asked. One never answered.
  assert.match(messages.at(-1), /^Updated at/);
  assert.deepEqual([[...servers.unresolved.keys()], [...servers.unanswered]], [[], ['192.0.2.4:28960']]);
  // The public places of one come after that.
  advance(750); await settled();
  assert.equal(servers.servers.get('192.0.2.2:28960').capacity, 16);
  assert.equal(timers.size, 0);
  assert.deepEqual(asked.map(({since}) => since), [undefined, 10, 20, 30, 40]);
  assert.deepEqual(sent, []);
  assert.equal(servers.saved().length, 3);
  // The next refresh starts with older rows, as always.
  asked.length = 0;
  sharing(page, [{rows:[[1]], left:[1, 0]}]);
  await servers.refresh('/route');
  assert.deepEqual([servers.servers.get(address).kept, servers.servers.get(address).relayed], [true, false]);
  servers.stop();
});

test('somebody who looks after another person has the whole list at once', async () => {
  const page = fixture(true), {servers, messages, timers} = page;
  sharing(page, [{rows:[[1, oak], [2, elm], [3]], left:[0, 0]}]);
  await servers.refresh('/route');
  await settled();
  assert.match(messages.at(-1), /^Updated at/);
  assert.equal(servers.servers.size, 2);
  assert.equal(timers.size, 0);
});

test('saved servers and the selected one are asked from the page as well, with their players', async () => {
  const page = fixture(true), {servers, sent, reply, advance, messages} = page;
  sharing(page, [{rows:[[1, oak], [2, elm], [3]], left:[1, 0]}, {rows:[[1, oak], [2, elm]], left:[0, 0]}]);
  await servers.refresh('/route', null, ['192.0.2.2:28960', '192.0.2.9:28960']);
  assert.deepEqual(sent.map(({command, to}) => [command, to[3]]), [['getinfo', 2], ['getstatus', 2]]);
  reply(other, sent[1].id, '\\protocol\\118\\shortversion\\1.4.6\\sv_hostname\\Elm\\mapname\\mp_toujane\\g_gametype\\sd\\sv_maxclients\\16' +
    '\\sv_privateclients\\0\\pswrd\\0\\sv_punkbuster\\0\\mod\\0\n5 40 "Alder"\n', 'statusResponse');
  assert.equal(servers.servers.get('192.0.2.2:28960').roster.length, 1);
  servers.prioritize(address, true);
  servers.prioritize(address, true);
  await settled();
  assert(servers.asks(address));
  assert.deepEqual(sent.slice(2).map(({command, to}) => [command, to[3]]), [['getinfo', 1], ['getstatus', 1]]);
  advance(300); await settled();
  assert(!messages.some(message => message?.startsWith('Updated')), 'its own question is still open');
  advance(3000); await settled();
  assert.match(messages.at(-1), /^Updated at/);
  // It didn't answer this page. The relay's row stays.
  assert.deepEqual([servers.servers.get(address).relayed, servers.servers.get(address).name], [true, 'Oak']);
  // Later relay rows never replace the page's own reply.
  assert.equal(servers.servers.get('192.0.2.2:28960').relayed, undefined);
  assert.equal(servers.asks(address), false);
});

test('a relay that falls silent leaves the rest of the servers to the page', async () => {
  const page = fixture(true), {servers, sent, advance} = page;
  sharing(page, [{rows:[[1, oak], [2], [3]], left:[2, 0]}, {left:null}]);
  await servers.refresh('/route');
  assert.deepEqual(sent, []);
  advance(300); await settled();
  advance(100);
  assert.deepEqual(sent.map(({command, to}) => [command, to[3]]), [['getinfo', 2], ['getstatus', 2], ['getinfo', 3], ['getstatus', 3]]);
  servers.stop();
});

test('a page in the background asks for no list, and one that left asks no more', async () => {
  const page = fixture(true), {servers, advance, timers, messages} = page;
  const asked = sharing(page, [{rows:[[1]], left:[1, 0]}]);
  page.document.hidden = true;
  servers.refresh('/route');
  await settled();
  assert.equal(asked.length, 0);
  page.document.hidden = false;
  page.document.dispatchEvent(new Event('visibilitychange'));
  await settled();
  assert.equal(asked.length, 1);
  page.document.hidden = true;
  advance(5000); await settled();
  assert.equal(asked.length, 1);
  page.document.hidden = false;
  page.document.dispatchEvent(new Event('visibilitychange'));
  await settled();
  assert.equal(asked.length, 2);
  servers.halt('Refresh stopped.');
  advance(5000); await settled();
  assert.equal(asked.length, 2);
  assert.equal(timers.size, 0);
  // Left while hidden, between two questions or before the first: coming back wakes nothing.
  await servers.refresh('/route');
  assert.equal(asked.length, 3);
  page.document.hidden = true;
  advance(5000); await settled();
  servers.halt();
  page.document.hidden = false;
  page.document.dispatchEvent(new Event('visibilitychange'));
  await settled();
  assert.equal(asked.length, 3);
  page.document.hidden = true;
  servers.refresh('/route');
  await settled();
  servers.halt();
  page.document.hidden = false;
  page.document.dispatchEvent(new Event('visibilitychange'));
  await settled();
  assert.equal(asked.length, 3);
  assert(!messages.some(message => message?.startsWith('Updated')));
});

// export-begin: app
test('Join on a row of the relay asks that server first', async () => {
  const page = fixture(true), {servers, sent, reply} = page;
  const view = await browser(servers);
  const started = [];
  view.env.GameLaunch.invitation = () => null;
  view.launchGame = address => started.push(address);
  view.env.location.hash = '#servers';
  view.navigate();
  sharing(page, [{rows:[[1, oak], [2, elm]], left:[0, 0]}]);
  await servers.refresh('/route');
  await settled();
  const chosen = '192.0.2.2:28960';
  view.choose(chosen);
  assert.equal(view.state.details.canJoin, true);
  assert.equal(view.state.details.rosterNote, 'Waiting for roster…');
  view.join();
  await settled();
  assert.deepEqual(started, []);
  assert.equal(view.state.details.canJoin, false);
  const mine = sent.filter(({to}) => to[3] === 2);
  assert.deepEqual(mine.map(({command}) => command), ['getinfo', 'getstatus'], 'one question for the players and for the join');
  reply(other, mine[1].id, '\\protocol\\118\\shortversion\\1.4.6\\sv_hostname\\Elm\\mapname\\mp_toujane\\g_gametype\\sd\\sv_maxclients\\16' +
    '\\sv_privateclients\\0\\pswrd\\0\\sv_punkbuster\\0\\mod\\0\n5 40 "Alder"\n', 'statusResponse');
  await settled();
  assert.deepEqual(started, [chosen]);
  assert.equal(view.state.details.roster[0].name, 'Alder');
  view.stop();
});
// export-end

test('a relay that opens late takes nothing from a server\'s time to answer', async () => {
  for (const kind of ['link','typed','list']) {
    const {servers,sent,reply,transport,timers,advance} = fixture(true);
    let open;
    transport.ensureRoute = () => new Promise(resolve => { open = resolve; });
    const joined = [];
    const asked = kind === 'typed' ? servers.ask('/route',address) :
      servers.refresh('/route',kind === 'link' ? {address,join:to => joined.push(to)} : null);
    while (!open) await new Promise(resolve => setImmediate(resolve));
    advance(5000);
    assert.equal(sent.length,0,kind);
    assert.equal(timers.size,0,kind);
    open();
    await new Promise(resolve => setImmediate(resolve));
    advance(2500);
    reply(peer,sent[0].id,fullStatus,'statusResponse');
    if (kind === 'typed') assert.equal((await asked).result,'ready');
    else {
      await asked;
      assert.equal(known(servers,address),'ready',kind);
    }
    assert.deepEqual(joined,kind === 'link' ? [address] : []);
  }
});

test('a relay that never opens ends a link and a typed address with its own answer', async () => {
  const {servers,sent,transport,messages} = fixture(true);
  transport.ensureRoute = async () => { throw Error('Could not reach the game relay.'); };
  assert.equal((await servers.ask('/route',address)).result,'offline');
  await servers.refresh('/route',{address,join:() => assert.fail('joined')});
  assert.match(messages.at(-1),/^Server list unavailable/);
  assert.equal(sent.length,0);
});
