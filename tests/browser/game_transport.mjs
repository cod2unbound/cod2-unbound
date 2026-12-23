// Hold the relay's opening event until the engine has handed off its datagrams.
import assert from 'node:assert/strict';
import {randomUUID} from 'node:crypto';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const source = readFileSync(new URL('../../src/web/game_transport.js', import.meta.url), 'utf8');
const server = [127,0,0,1,113,32];
const other = [127,0,0,1,113,33];
function query(text) {
  return Uint8Array.of(255,255,255,255,...new TextEncoder().encode(text));
}

function fixture(location = new URL('http://127.0.0.1/')) {
  const sent = [];
  class WebSocket {
    static OPEN = 1;
    static CLOSING = 2;
    static CLOSED = 3;
    readyState = 0;
    bufferedAmount = 0;
    constructor(url) { this.url = url; }
    open(protocol = 'cod2.route.v1') {
      this.protocol = protocol;
      this.readyState = 1;
      this.onopen();
    }
    send(packet) { sent.push([...packet]); }
    close(code) { this.closeCode = code; this.readyState = 3; queueMicrotask(() => this.onclose?.({code: 1005})); }
    // The relay ends the connection.
    drop(code) { this.readyState = 3; this.onclose?.({code}); }
  }
  const transport = runInNewContext(source + '\nnew CoD2GameTransport()', {
    WebSocket, URL, URLSearchParams, location, setTimeout, clearTimeout, Uint8Array, ArrayBuffer, performance,
    fetch: async () => ({ok:true, json:async () => [['127.0.0.1',28960]]}), AbortSignal,
  });
  if (location.protocol !== 'blob:') transport.configure('/route');
  let drops = 0;
  transport.onDisconnect = () => ++drops;
  return {transport, sent, drops:() => drops};
}

test('authorization gives back its relay slot between requests without dropping the game', t => {
  t.mock.timers.enable({apis:['setTimeout']});
  const {transport, sent, drops} = fixture(new URL('https://game.example/'));
  const route = transport.delegateRoute(() => {});
  transport.routeState(route, 1);
  const request = query('getKeyAuthorize TEST-ONLY');
  transport.send(request, true);
  const first = transport.authSocket;
  first.open('cod2.auth.v1');
  t.mock.timers.tick(12000);
  assert.equal(transport.send(request, true), true);
  t.mock.timers.tick(14999);
  assert.equal(first.readyState, 1);
  t.mock.timers.tick(1);
  assert.equal(first.readyState, 3);
  assert.equal(transport.authSocket, null);
  assert.equal(transport.workerRoute.ready, true);
  assert.equal(drops(), 0);

  // The engine refreshes authorization during a long match.
  t.mock.timers.tick(300000);
  transport.send(request, true);
  const next = transport.authSocket;
  assert.notEqual(next, first);
  next.open('cod2.auth.v1');
  first.onmessage({data:new ArrayBuffer(1)});
  assert.equal(transport.incoming.length, 0);
  next.onmessage({data:new ArrayBuffer(1)});
  assert.equal(transport.incoming.length, 1);
  assert.deepEqual(sent, [[...request], [...request], [...request]]);
  transport.close();
  assert.equal(next.readyState, 3);
  t.mock.timers.tick(15000);
  assert.equal(drops(), 0);
});

test('the first datagram owns its address and payload until the route opens', async () => {
  const {transport, sent} = fixture();
  const address = Uint8Array.from(server);
  const bytes = query('getchallenge');
  assert(transport.sendAddressed(bytes, address));
  bytes.fill(0);
  address.fill(0);
  assert.deepEqual(sent, []);
  transport.socket.open();
  await transport.ensureRoute();
  assert.deepEqual(sent, [[...server, ...query('getchallenge')]]);
});

test('server list queries leave room for the first challenge within the relay budget', async () => {
  const {transport, sent} = fixture();
  const info = query('getinfo xxx');
  for (let i=0; i<32; ++i) transport.sendAddressed(info, other);
  const challenge = query('getchallenge 0');
  const accepted = transport.sendAddressed(challenge, server);
  const extra = transport.sendAddressed(info, other);
  transport.socket.open();
  await transport.ensureRoute();
  assert.equal(accepted, true);
  assert.equal(extra, false);
  assert.equal(sent.length, 32);
  assert.deepEqual(sent.filter(packet => packet[5] === server[5]), [[...server,...challenge]]);
});

test('a relay without an addressed protocol reports failure once and allows a clean retry', async () => {
  const {transport, sent, drops} = fixture();
  let callbacks = 0;
  const refresh = transport.refreshServers(() => ++callbacks);
  transport.sendAddressed(query('getchallenge'), other);
  transport.socket.open('');
  await refresh;
  assert.equal(drops(), 1);
  assert.equal(callbacks, 1);
  assert.equal(transport.directoryReply, null);
  assert.equal(transport.sendAddressed(query('getchallenge'), server), true);
  transport.socket.open();
  await transport.ensureRoute();
  assert.deepEqual(sent, [[...server,...query('getchallenge')]]);
  assert.equal(drops(), 1);
});

test('an opening error and the following close produce one disconnect', async () => {
  const {transport, sent, drops} = fixture();
  transport.sendAddressed(query('getchallenge'), server);
  const opening = transport.ensureRoute();
  transport.socket.onerror();
  transport.socket.close();
  await assert.rejects(opening);
  assert.equal(drops(), 1);
  assert.deepEqual(sent, []);
});

test('cancelling an opening drops stale datagrams without disconnecting the next route', async () => {
  const {transport, sent, drops} = fixture();
  transport.sendAddressed(query('getchallenge'), other);
  transport.close();
  transport.sendAddressed(query('getchallenge'), server);
  transport.socket.open();
  await transport.ensureRoute();
  assert.equal(drops(), 0);
  assert.deepEqual(sent, [[...server,...query('getchallenge')]]);
});

test('a stalled route drops excess input and sends only fresh input when it drains', async () => {
  const {transport, sent} = fixture();
  const opening = transport.ensureRoute();
  const socket = transport.socket;
  socket.open();
  await opening;
  socket.bufferedAmount = 8192;
  assert(transport.sendAddressed(Uint8Array.of(1), server));
  socket.bufferedAmount = 8193;
  assert.equal(transport.sendAddressed(Uint8Array.of(2), server), false);
  socket.bufferedAmount = 0;
  assert(transport.sendAddressed(Uint8Array.of(3), server));
  assert.deepEqual(sent, [[...server, 1], [...server, 3]]);
  transport.close();
});

test('only the newest 128 replies survive a stall and none carry over to another route', async () => {
  const {transport, drops} = fixture();
  const opening = transport.ensureRoute();
  const old = transport.socket;
  old.open();
  await opening;
  const deliver = (socket, peer, n) => socket.onmessage({data: Uint8Array.of(...peer, n).buffer});
  const heap = new Uint8Array(32);
  const read = () => transport.readDatagram(heap, 16, 1, 0, 4);
  for (let n = 0; n < 140; ++n) deliver(old, server, n);
  for (let n = 12; n < 140; ++n) {
    assert.equal(read(), 1);
    assert.equal(heap[16], n);
  }
  assert.equal(read(), 0);

  deliver(old, server, 140);
  transport.close();
  const next = transport.ensureRoute();
  transport.socket.open();
  await next;
  deliver(old, server, 141);
  deliver(transport.socket, other, 1);
  assert.equal(read(), 1);
  assert.deepEqual([...heap.slice(0, 6)], other);
  assert.equal(heap[16], 1);
  assert.equal(read(), 0);
  assert.equal(drops(), 0);
  transport.close();
});

test('all 32 queries can open together when the player only browses', async () => {
  const {transport, sent} = fixture();
  const info = query('getinfo xxx');
  for (let i=0; i<32; ++i) transport.sendAddressed(info, other);
  const lookalike = transport.sendAddressed(query('getchallengex'), server);
  transport.socket.open();
  await transport.ensureRoute();
  assert.equal(lookalike, false);
  assert.deepEqual(sent, Array(32).fill([...other,...info]));
});

test('a challenge never evicts game data or another challenge', async () => {
  const {transport, sent} = fixture();
  const data = Uint8Array.of(1,2,3,4);
  const challenge = query('getchallenge');
  transport.sendAddressed(challenge, other);
  for (let i=0; i<31; ++i) transport.sendAddressed(data, other);
  const accepted = transport.sendAddressed(challenge, server);
  transport.socket.open();
  await transport.ensureRoute();
  assert.equal(accepted, false);
  assert.deepEqual(sent, [[...other,...challenge], ...Array(31).fill([...other,...data])]);
});

test('only the last discovery query yields its place, preserving the order of game data', async () => {
  const {transport, sent} = fixture();
  const first = query('getinfo xxx');
  const data = Uint8Array.of(1,2,3,4);
  const challenge = query('getchallenge');
  transport.sendAddressed(first, other);
  transport.sendAddressed(query('getstatus'), other);
  for (let i=0; i<30; ++i) transport.sendAddressed(data, server);
  const accepted = transport.sendAddressed(challenge, server);
  transport.socket.open();
  await transport.ensureRoute();
  assert.equal(accepted, true);
  assert.deepEqual(sent, [[...other,...first], ...Array(30).fill([...server,...data]), [...server,...challenge]]);
});

test('Join checks the selected relay before starting and explains refusals', async () => {
  let reply;
  const transport = runInNewContext(source + '\nnew CoD2GameTransport()', {
    URL, AbortSignal, location:new URL('https://game.test/'),
    async fetch(url, options) {
      assert.equal(url.origin,'https://game.test:8081');
      assert.equal(url.pathname,'/servers');
      assert.equal(url.searchParams.get('check'),'192.0.2.1:28960');
      assert.equal(options.cache,'no-store');
      return {ok:true, json:async () => reply};
    },
  });
  const check = () => transport.checkJoin('192.0.2.1:28960');
  await assert.rejects(check(), /no multiplayer relay/);
  transport.configure('wss://game.test:8081/route');
  for (reply of [{result:'listed'}, [['192.0.2.1',28960]]]) await check();
  for (reply of [{result:'port'}, [['192.0.2.1',28961]]]) await assert.rejects(check(), /port/);
  for (reply of [{result:'address'}, []]) await assert.rejects(check(), /not on the list/);
  reply = {result:'broken'};
  await assert.rejects(check(), /Could not check/);
  // An in-game connection may already have a working socket. A directory
  // outage or a legacy list must never disconnect it.
  const denied = [];
  for (reply of [{result:'listed'}, [], {result:'broken'}, null, {result:'port'}, {result:'address'}])
    await transport.checkJoin('192.0.2.1:28960', reason => denied.push(reason));
  assert.deepEqual(denied, ['port', 'address']);
  assert.equal(transport.socket,null);
});

test('cached pings include the relay trip once and exclude directory preparation', async () => {
  const info = '\\protocol\\118\\hostname\\Juniper\\mapname\\mp_toujane\\gametype\\tdm';
  let now = 0, requests = 0, preparation;
  const transport = runInNewContext(source + '\nnew CoD2GameTransport()', {
    URL, AbortSignal, Date:{now:()=>now}, performance:{now:()=>now}, location:new URL('http://127.0.0.1/'),
    fetch:async url => {
      ++requests;
      assert.equal(url.pathname, '/servers');
      now += 2010;
      return {ok:true, headers:new Headers(preparation == null ? {} : {'X-CoD2-Directory-Ms':preparation}),
        json:async () => [['127.0.0.1',28960,15,info],['127.0.0.1',28961,35,info]]};
    },
  });
  transport.configure('/route');
  transport.ensureRoute = async () => {};
  for (const [header, leg] of [['2000',10], [null,2010], ['-1',2010], ['bogus',2010], ['8000',2010]]) {
    preparation = header;
    await transport.refreshServers(() => {});
    const heap = new Uint8Array(256);
    assert.equal(transport.readDirectory(heap,0,12,240),12);
    const view = new DataView(heap.buffer);
    assert.equal(view.getUint16(18,true),leg+15);
    assert.equal(view.getUint16(18+info.length+5,true),leg+35);
  }
  assert.equal(requests,5);
});

test('recent directory replies preserve the original bytes and leave cold addresses ready for ping', async () => {
  const info = '\\protocol\\118\\hostname\\München\\gametype\\dm';
  let now = 100;
  const modes = [];
  const transport = runInNewContext(source + '\nnew CoD2GameTransport()', {
    URL, AbortSignal, Date:{now:()=>now}, location:new URL('http://127.0.0.1/'),
    fetch:async url => {
      assert.equal(url.searchParams.get('details'),'1');
      modes.push(url.searchParams.get('launcher'));
      now += 10;
      return {ok:true, json:async () => [['127.0.0.1',28960], ['127.0.0.1',28961,15,info],
        ['127.0.0.1',28962,2,info+'\0junk']]};
    },
  });
  transport.configure('/route');
  transport.ensureRoute = async () => {};
  await transport.refreshServers(() => {});
  assert.deepEqual([...transport.directoryReply],[...server,...other,127,0,0,1,113,34]);
  assert.deepEqual([...transport.directoryDetails],[1,0,25,0,...Buffer.from(info,'latin1'),0]);
  await transport.refreshServers(() => {}, {launcher:true});
  await transport.refreshServers(() => {});
  assert.deepEqual(modes,[null,'1',null]);
  transport.close();
  assert.equal(transport.directoryDetails,undefined);
});

// Exercise the page callbacks with the actual transport and a deferred game thread.
function lifecycle(hidden = false, schedule = setTimeout, overrides = {}) {
  const {transport, sent} = fixture();
  const events = {}, requests = [], frames = [];
  const shell = readFileSync(new URL('../../src/web/shell.html', import.meta.url), 'utf8');
  const notice = {hidden:true};
  const stopped = [];
  const handlers = shell.slice(shell.indexOf('let localServerRunning ='), shell.indexOf('let gameWantsMouse'));
  const complete = shell.slice(shell.indexOf('connectionEventComplete:'), shell.indexOf('      renderFrame: frameMeter()'));
  const client = shell.slice(shell.indexOf('clientState: function'), shell.indexOf('onAbort: startupError'));
  const Module = runInNewContext(handlers + `
    const Module = {
      _cod2_web_connection_event(n) { requests.push(n); },
      _cod2_web_stop_host(id) { stopped.push(id); },
      _Sys_WebFrame() { frames.push(1); },
      ${complete}
      ${client}
    };
    Module`, {
    window:{addEventListener(key, fn) { events[key] = fn; }},
    document:{hidden, getElementById(id) { assert.equal(id,'hostError'); return notice; }},
    location:new URL('http://127.0.0.1/'), URL, hostedHostRelay:'ws://127.0.0.1/host', crypto:{randomUUID},
    Worker:class { postMessage() {} terminate() {} },
    transport, WebSocket:{OPEN:1}, requests, frames, stopped, failed:false,
    voiceInput:{reset() {}}, canvas:{focus() {}}, overlay:{style:{display:'none'}}, gameLaunch:null,
    setTimeout:schedule, clearTimeout, ...overrides
  });
  return {transport, sent, events, Module, requests, frames, notice, stopped};
}

test('page exit keeps the same socket through the disconnect frame and forbids a replacement', async () => {
  const {transport, sent, events, Module, requests, frames} = lifecycle();
  const opened = transport.ensureRoute();
  const original = transport.socket;
  original.open();
  await opened;
  Module.clientState(8);
  events.pagehide();
  events.pagehide();
  assert.deepEqual(requests,[1]);
  assert.equal(transport.socket,original);
  // A background frame may already have passed the event check.
  Module.backgroundFrameComplete();
  assert.equal(frames.length,2);
  assert.equal(original.readyState,1);
  for (let i=0; i<3; ++i) assert(transport.sendAddressed(Uint8Array.of(i),server));
  assert.deepEqual(sent,[0,1,2].map(n => [...server,n]));
  Module.clientState(0);
  Module.connectionEventComplete();
  Module.backgroundFrameComplete();
  assert.equal(original.readyState,3);
  assert.equal(transport.sendAddressed(Uint8Array.of(4),server),false);
  assert.equal(transport.socket,null);
  events.pageshow();
  const next = transport.ensureRoute();
  transport.socket.open();
  await next;
  assert.notEqual(transport.socket,original);
  assert.deepEqual(requests,[1]);
  transport.close();
});

test('socket loss wakes a hidden client and late datagrams are dropped during recovery', async () => {
  const {transport, events, Module, requests, frames} = lifecycle(true);
  const opened = transport.ensureRoute();
  transport.socket.open();
  await opened;
  Module.clientState(8);
  transport.socket.close();
  await Promise.resolve();
  assert.deepEqual(requests,[0]);
  assert.equal(frames.length,1);
  assert.equal(transport.sendAddressed(Uint8Array.of(5),server),false);
  events.pagehide();
  events.pageshow();
  assert.equal(transport.sendAddressed(Uint8Array.of(6),server),false);
  Module.clientState(0);
  Module.connectionEventComplete();
  const retry = transport.ensureRoute();
  transport.socket.open();
  await retry;
  assert.deepEqual(requests,[0]);
  transport.close();
});

test('a late disconnect after page restore cannot start a second route', async () => {
  let timeout;
  const {transport, events, Module} = lifecycle(false, fn => { timeout = fn; });
  const opened = transport.ensureRoute();
  transport.socket.open();
  await opened;
  Module.clientState(8);
  events.pagehide();
  timeout();
  events.pageshow();
  assert.equal(transport.socket,null);
  assert.equal(transport.sendAddressed(Uint8Array.of(7),server),false);
  await assert.rejects(transport.ensureRoute(), /closing/);
  Module.clientState(0);
  Module.connectionEventComplete();
  const next = transport.ensureRoute();
  transport.socket.open();
  await next;
  transport.close();
});

test('cancelling a direct connection during negotiation suppresses the bare socket retry', async () => {
  const {transport, events} = lifecycle();
  const connecting = transport.connect(new URL('ws://127.0.0.1/'));
  events.pagehide();
  events.pageshow();
  await assert.rejects(connecting, /disconnected/);
  assert.equal(transport.socket,null);
});

test('addressed traffic survives worker delivery with exact port, payload and queue order', async () => {
  const {transport, sent} = fixture(new URL('blob:http://127.0.0.1:8080/game-worker'));
  let wakes = 0;
  transport.onPacket = () => ++wakes;
  const opened = transport.host(new URL('ws://127.0.0.1:18745/host'));
  const socket = transport.socket;
  socket.open('cod2.host.v1');
  await opened;
  assert(transport.hosting && transport.connected);
  const heap = new Uint8Array(new SharedArrayBuffer(70000));
  const packet = Uint8Array.from({length: 65507}, (_, i) => i & 255);
  const deliver = (peer, data) => socket.onmessage({data: Uint8Array.of(...peer, ...data).buffer});
  const large = new Uint8Array(6 + packet.length);
  large.set(server);
  large.set(packet, 6);
  socket.onmessage({data:large.buffer});
  deliver(other,[0, 0xff, 0x80, 5]);
  assert.equal(wakes, 2);
  assert.equal(transport.readDatagram(heap, 16, packet.length, 2, 8), packet.length);
  assert.equal(wakes, 3);
  assert.deepEqual(heap.slice(16, 16+packet.length), packet);
  assert(transport.sendDatagram(heap,16,packet.length,2,8));
  assert.deepEqual(sent[0], [...large]);
  assert.equal(transport.readDatagram(heap, 16, 4, 2, 8), 4);
  assert(transport.sendDatagram(heap,16,4,2,8));
  assert.deepEqual(sent[1], [...other,0,255,128,5]);
  assert.equal(transport.readDatagram(heap,16,4,2,8), 0);
  deliver(server,[1]);
  transport.close();
  deliver(server,[2]);
  assert.equal(transport.readDatagram(heap,16,4,2,8), 0);
  assert(!transport.connected);
});

test('hosting from a worker still requires a local page and relay', async () => {
  for (const [page, relay] of [['example.com','127.0.0.1'], ['127.0.0.1','example.com']]) {
    const {transport} = fixture(new URL('blob:https://' + page + '/game-worker'));
    await assert.rejects(transport.host(new URL('wss://' + relay + '/host')), /on this computer/);
    assert.equal(transport.socket, null);
  }
});

test('a lost hosting relay leaves local play active and cannot close the next match', async () => {
  const {transport, Module, requests, notice, stopped} = lifecycle();
  async function host() {
    let generation;
    await Module.localServerState(true, (_url, id) => {
      generation = id;
      return true;
    });
    assert(generation > 0);
    Module.hostRelayState(generation, 1);
    Module.clientState(8);
    assert(transport.hosting && transport.connected && notice.hidden);
    return generation;
  }
  const first = await host();
  Module.hostRelayState(first, 0);
  assert(!transport.connected && !transport.hosting && !notice.hidden);
  assert.equal(notice.textContent, 'The hosting relay disconnected.');
  assert.deepEqual(requests, []);
  assert(!transport.suspended);
  await Module.localServerState(false);
  Module.clientState(0);
  assert(notice.hidden);
  assert.deepEqual(stopped, [first]);

  const second = await host();
  assert.notEqual(second, first);
  Module.hostRelayState(first, 0);
  assert(transport.hosting && transport.connected && notice.hidden);
  assert.deepEqual(requests, []);
  await Module.localServerState(false);
  assert.deepEqual(stopped, [first, second]);
});

test('a cached page arms the relay deadline once and keeps the host through the disconnect frame', () => {
  const {transport, events, Module, requests} = lifecycle();
  let stopped = 0, deadlines = 0;
  transport.workerHost = {ready:true, stop() { ++stopped; }, leave() { ++deadlines; }};
  Module.clientState(8);
  events.pagehide({persisted:true});
  events.pagehide({persisted:true});
  assert.equal(deadlines,1);
  assert.deepEqual(requests,[1]);
  assert.equal(stopped,0);
  Module.connectionEventComplete();
  assert.equal(stopped,1);
  assert(!transport.hosting && !transport.connected);
  transport.close();
  assert.equal(stopped,1);
});

test('the game worker imports the directory with its address table and cached details', async () => {
  const {transport} = fixture(new URL('blob:https://example.org/game-worker'));
  assert.throws(() => transport.configureRuntime('wss://another.example/route', {}), /Invalid/);
  transport.configureRuntime('wss://example.org/route', {});
  let ready = 0;
  const refresh = transport.refreshServers(() => ++ready);
  transport.socket.open();
  await refresh;
  assert.equal(ready, 1);
  const heap = new Uint8Array(20);
  transport.directoryDetails = Uint8Array.of(1,2,3);
  assert.equal(transport.readDirectory(heap, 4, 6, 3), 6);
  assert.deepEqual([...heap.slice(4,17)], [3,0,0,0,...server,1,2,3]);
  assert.equal(transport.readDirectory(heap, 4, 6, 3), -2);
  transport.directoryReply = new Uint8Array(12);
  assert.equal(transport.readDirectory(heap, 4, 6, 3), -1);
  transport.close();
});

test('a configured HTTPS site serves only the two direct mod archive families', () => {
  const launch = readFileSync(new URL('../../src/web/game_launch.js', import.meta.url), 'utf8');
  const root = 'https://cod2x.me/zpam/main/';
  function setup(enabled, extended = true, protocol = 'https:') {
    const location = new URL(protocol + '//play.example/edition/cod2.html');
    const config = launch.replace('@WEB_ZPAM_PROXY@', enabled ? '1' : '0');
    const t = runInNewContext(config + '\n' + source + '\nnew CoD2GameTransport()', {location, URL, URLSearchParams});
    t.configureRuntime('/route', extended ? {_cod2_set_local_identity() {}} : {});
    const route = t.delegateRoute(() => {});
    t.routeState(route, 1);
    return t;
  }
  const enabled = setup(true);
  for (const name of ['zpam334.iwd','zpam_maps_v17.iwd','ZPAM408.IWD']) {
    const url = root + name;
    assert.equal(enabled.archiveURL(url), 'https://play.example/zpam/main/' + name);
    for (const other of [setup(false), setup(true,false), setup(true,true,'http:')])
      assert.equal(other.archiveURL(url), url);
  }
  for (const url of [root+'mod.iwd',root+'zpam.iwd',root+'zpam334.iwd?test=1',
                     root+'zpam334.iwd#frag',root+'sub/zpam334.iwd',
                     'https://mirror.example/zpam/main/zpam334.iwd'])
    assert.equal(enabled.archiveURL(url), url);
  enabled.routeState(enabled.workerRoute.id, 2);
  const local = new URL(enabled.archiveURL(root+'zpam334.iwd'));
  assert.equal(local.pathname, '/archive');
  assert.equal(local.searchParams.get('url'), root+'zpam334.iwd');
});

test('hosted HTTP mirrors handle plain IWD files in both editions', () => {
  const launch = readFileSync(new URL('../../src/web/game_launch.js', import.meta.url), 'utf8');
  function setup(extended, enabled = true, protocol = 'https:') {
    const location = new URL(protocol + '//play.example/edition/cod2.html');
    const config = launch.replace('@WEB_HTTP_MIRRORS@', enabled ? '1' : '0');
    const t = runInNewContext(config + '\n' + source + '\nnew CoD2GameTransport()', {location, URL, URLSearchParams});
    t.configureRuntime('/route', extended ? {_cod2_set_local_identity() {}} : {});
    t.routeState(t.delegateRoute(() => {}), 1);
    return t;
  }
  for (const extended of [false,true]) {
    const t = setup(extended);
    const file = 'http://files.example:8080/cod2//maps/[tag]map.iwd';
    assert.equal(t.archiveURL(file), 'https://play.example/iwd/files.example:8080/cod2//maps/[tag]map.iwd');
    const ip = 'http://192.0.2.1:8080/www/mod/MAP.IWD';
    assert.equal(t.archiveURL(ip), 'https://play.example/iwd/192.0.2.1:8080/www/mod/MAP.IWD');
    assert.equal(setup(extended,false).archiveURL(file),file);
    assert.equal(setup(extended,true,'http:').archiveURL(file),file);
    for (const other of [file+'?sig=example', file+'#fragment', file+'.txt',
                         'http://user@files.example/main/file.iwd', 'https://files.example/map.iwd',
                         'http://127.0.0.1:18782/archive/test.iwd', 'http://localhost/main/test.iwd'])
      assert.equal(t.archiveURL(other),other);
    t.routeState(t.workerRoute.id, 2);
    assert.equal(new URL(t.archiveURL(file)).pathname, '/archive');
  }
});

test('archive relay distinguishes CoD2x HTTPS from ordinary game downloads', () => {
  for (const extended of [false,true]) {
    const {transport} = fixture();
    transport.configureRuntime('/route', extended ? {_cod2_set_local_identity() {}} : {});
    const route = transport.delegateRoute(() => {});
    transport.routeState(route,2);
    for (const scheme of ['http','https','HTTPS']) {
      const file = scheme + '://files.example/mods/tag.iwd';
      const endpoint = new URL(transport.archiveURL(file));
      assert.equal(endpoint.searchParams.get('url'),file);
      assert.equal(endpoint.searchParams.get('edition'),extended && scheme !== 'http' ? 'cod2x' : null);
    }
    transport.close();
  }
});

test('one worker route owns the match through page exit and ignores stale notifications', async () => {
  const {transport, events, Module, requests} = lifecycle();
  const commands = [];
  const control = (id, command) => commands.push([id,command]);
  const first = transport.delegateRoute(control);
  assert(first > 0);
  assert.equal(transport.delegateRoute(control),0);
  assert.equal(transport.sendAddressed(query('getinfo'),server),false);
  await assert.rejects(transport.ensureRoute());
  assert.equal(transport.socket,null);
  assert(!transport.connected);
  const file = 'https://example.org/map.iwd';
  assert.equal(transport.archiveURL(file),file);
  transport.routeState(first,2);
  assert(transport.connected && !transport.hosting);
  assert.equal(new URL(transport.archiveURL(file)).pathname,'/archive');
  Module.clientState(8);
  events.pagehide();
  assert.deepEqual(requests,[1]);
  assert.deepEqual(commands,[[first,1]]);
  Module.clientState(0);
  Module.connectionEventComplete();
  assert.deepEqual(commands,[[first,1],[first,-1]]);
  assert.equal(transport.delegateRoute(control),0);
  events.pageshow();
  const second = transport.delegateRoute(control);
  assert(second > first);
  transport.routeState(second,1);
  Module.clientState(8);
  transport.routeState(first,0);
  assert(transport.connected);
  assert.equal(transport.archiveURL(file),file);
  transport.routeState(second,0);
  assert(!transport.connected);
  assert.deepEqual(requests,[1,0]);
  Module.connectionEventComplete();
});

test('the local CoD2x identity is ready before startup and the worker can take the route', async () => {
  const shell = readFileSync(new URL('../../src/web/shell.html', import.meta.url), 'utf8');
  const start = shell.indexOf('if (transport.acceptIdentity');
  const end = shell.indexOf('Module.callMain(GAME_ARGS);');
  assert(start > 0 && start < end);
  const boot = shell.slice(start, end + 'Module.callMain(GAME_ARGS);'.length);
  for (const localIdentity of [false, true]) {
    const {transport,drops} = fixture();
    const events = [];
    const Module = {callMain() { events.push('main'); }};
    if (localIdentity) {
      Module._cod2_set_local_identity = true;
      Module.ccall = name => { events.push(name); return 1; };
    }
    transport.configureRuntime('/route', Module);
    const ready = runInNewContext('(async () => {' + boot + '})()', {
      transport, Module, GAME_ARGS:[], gameLaunch:null, watchDisplayRate() {},
    });
    if (localIdentity) {
      const socket = transport.socket;
      socket.open('cod2x.local.route.v1');
      assert.deepEqual(events, []);
      socket.onmessage({data:'a'.repeat(32)});
    }
    await ready;
    assert.deepEqual(events, localIdentity ? ['cod2_set_local_identity','main'] : ['main']);
    assert.equal(drops(),0);
    assert(transport.delegateRoute(() => {}));
  }
});

test('a host receives its invitation and public address only after the same-origin handshake', async () => {
  const {transport:t} = fixture(new URL('https://game.example/'));
  const ready = t.hostRoom({edition:'cod2x', listed:true});
  const socket = t.socket;
  assert.equal(String(socket.url), 'wss://game.example/match?edition=cod2x&listed=1');
  socket.open('cod2.host.v1');
  const reply = {invite:'7'.repeat(32), address:'198.51.100.1:28963', listed:true};
  socket.onmessage({data:JSON.stringify(reply)});
  assert.deepEqual({...await ready}, reply);
  assert(t.hosting && t.connected);
  assert.equal(t.delegateRoute(()=>{}),0);
  t.close();
  assert(!t.hosting && !t.connected);
});

test('a guest sends its room code as the first frame and waits for the endpoint', async () => {
  const {transport:t,sent} = fixture(new URL('https://game.example/'));
  const id = '2'.repeat(32);
  const ready = t.joinRoom(id);
  const socket = t.socket;
  socket.open();
  assert.equal(sent[0].join(''),id);
  socket.onmessage({data:'198.51.100.1:28963'});
  assert.equal(await ready,'198.51.100.1:28963');
  assert.equal(t.delegateRoute(()=>{}),0);
  assert.equal(t.sendAddressed(query('getinfo trial'),[198,51,100,1,113,35]),true);
  assert.equal(sent.length,2);
  assert.deepEqual(sent[1].slice(0,6),[198,51,100,1,113,35]);
  t.close();
});

test('room setup rejects invalid invitations, destinations, and insecure origins', async () => {
  const {transport:t} = fixture(new URL('https://game.example/'));
  await assert.rejects(t.joinRoom('x'.repeat(32)),/invitation/);
  assert.equal(t.socket,null);
  const ready=t.joinRoom('a'.repeat(32));
  const socket=t.socket;
  socket.open();
  socket.onmessage({data:'198.51.100.1:28960 +quit'});
  await assert.rejects(ready,/room/);
  assert.equal(socket.readyState,3);
  for (const data of ['7'.repeat(32), '{}', 'null', JSON.stringify({invite:'7'.repeat(32), address:'198.51.100.1:70000'}),
                      JSON.stringify({invite:'<b>', address:'198.51.100.1:28960'})]) {
    const {transport:host} = fixture(new URL('https://game.example/'));
    const opening = host.hostRoom();
    host.socket.open('cod2.host.v1');
    host.socket.onmessage({data});
    await assert.rejects(opening, /room/);
    assert.equal(host.socket, null);
  }
  const {transport:u}=fixture(new URL('http://game.example/'));
  await assert.rejects(u.hostRoom(),/HTTPS/);
  assert.equal(u.socket,null);
});

test('a relay URL alone never opens a browser room, even on the same origin', async () => {
  const {transport:t} = fixture(new URL('https://game.example:444/'));
  for(const endpoint of ['wss://foreign.example:444/match','wss://game.example/match',
                         'wss://game.example:444/match?room=abc','ws://game.example:444/match',
                         'wss://game.example:444/match']) {
    await assert.rejects(t.host(new URL(endpoint)), /on this computer/);
    assert.equal(t.socket,null);
  }
});

test('the private guest sees only its invitation and cannot fall back to the public directory', async () => {
  const {transport:t} = fixture(new URL('https://game.example/'));
  const ready=t.joinRoom('c'.repeat(32));
  const ws=t.socket;
  ws.open();
  ws.onmessage({data:'198.51.100.1:28960'});
  const address=await ready;
  await t.checkJoin(address);
  await assert.rejects(t.checkJoin('127.0.0.1:28960'),/room/);
  let reason;
  await t.checkJoin('127.0.0.1:28960', v => { reason=v; });
  assert.equal(reason,'address');
  let refreshed=0;
  await t.refreshServers(()=>refreshed++);
  const heap=new Uint8Array(64);
  assert.equal(t.readDirectory(heap,0,60,0),6);
  assert.deepEqual([...heap.slice(4,10)],[198,51,100,1,113,32]);
  ws.close();await Promise.resolve();
  await t.refreshServers(()=>refreshed++);
  assert.equal(refreshed,2);
  assert.equal(t.readDirectory(heap,0,60,0),-1);
  assert.equal(t.socket,ws);
  assert(!t.sendAddressed(query('getinfo trial'),server));
  assert.equal(t.socket,ws);
  await assert.rejects(t.checkJoin(address),/room/);
  t.close();
});

const opened = JSON.stringify({invite:'1'.repeat(32), address:'198.51.100.1:28963', listed:false});

test('players keep the address they write from, and nobody outside speaks as the page', async () => {
  const {transport:t,sent} = fixture(new URL('https://game.example/'));
  const ready = t.hostRoom();
  const ws = t.socket;
  ws.open('cod2.host.v1');
  ws.onmessage({data:opened});
  await ready;
  const player = [203,0,113,7,113,32], service = [192,0,2,2,80,220];
  for (const peer of [player, service]) {
    ws.onmessage({data:Uint8Array.of(...peer,42).buffer});
    assert.deepEqual([...t.incoming.shift().peer], peer);
    assert(t.sendToPeer(Uint8Array.of(2), Uint8Array.from(peer)));
    assert.deepEqual(sent.shift(), [...peer,2]);
  }
  ws.onmessage({data:Uint8Array.of(192,0,2,3,0,1,...query('rcon x killserver')).buffer});
  assert.equal(t.incoming.length, 0);
  t.close();
});

test('the page questions its own server without sending anything out', async t => {
  t.mock.timers.enable({apis:['setTimeout']});
  const {transport,sent} = fixture(new URL('https://game.example/'));
  let woken = 0;
  transport.onPacket = () => woken++;
  const heap = new Uint8Array(200);
  const answer = async (command, reply) => {
    const result = transport.askServer(command);
    const length = transport.readDatagram(heap, 6, 190, 0, 4);
    assert.equal(String.fromCharCode(...heap.slice(6, 6 + length)), '\xff\xff\xff\xff' + command);
    assert.deepEqual([...heap.slice(0, 6)], [192,0,2,3,0,1]);
    if (reply) {
      const bytes = query(reply);
      heap.set(bytes, 6);
      assert(transport.sendDatagram(heap, 6, bytes.length, 0, 4));
    } else t.mock.timers.tick(1000);
    return result;
  };
  assert.equal(await answer('getstatus', 'statusResponse\n\\mapname\\mp_toujane\n'), 'statusResponse\n\\mapname\\mp_toujane\n');
  assert.equal(await answer('rcon secret map_rotate', 'print\nok'), 'print\nok');
  assert.equal(await answer('getstatus'), null);
  // A closing page leaves no question open.
  const last = transport.askServer('getstatus');
  transport.close();
  assert.equal(await last, null);
  assert.equal(woken, 4);
  assert.equal(sent.length, 0);
});

test('room host service requests stay on the hosting socket and retain the engine address', async () => {
  const {transport:t,sent}=fixture(new URL('https://game.example/'));
  const ready=t.hostRoom();
  const socket=t.socket;
  socket.open('cod2.host.v1');
  socket.onmessage({data:opened});
  await ready;
  const request=query('getIpAuthorize -123 198.51.100.1 "" 0');
  assert.equal(t.send(request,true),true);
  assert.deepEqual(sent[0],[192,0,2,2,80,220,...request]);
  assert(!t.authSocket);
  const bytes=Uint8Array.of(...[192,0,2,2,80,220],...query('ipAuthorize -123 error test-only'));
  socket.onmessage({data:bytes.buffer});
  const heap=new Uint8Array(100);
  assert.equal(t.readDatagram(heap,6,94,0,4),bytes.length-6);
  assert.deepEqual(heap.slice(0,bytes.length),bytes);
  t.close();
});

test('a guest learns why its room closed, and its own close is no reason', async () => {
  const open = async code => {
    const {transport:t} = fixture(new URL('https://game.example/'));
    const ready = t.joinRoom('b'.repeat(32));
    const ws = t.socket;
    ws.open();
    if (code) {
      ws.drop(code);
      await assert.rejects(ready);
      return t;
    }
    ws.onmessage({data:'198.51.100.1:28960'});
    await ready;
    return t;
  };
  for (const [code, reason] of [[1008,'ended'],[1013,'full'],[1006,'offline'],[1001,'offline']]) {
    const t = await open(code);
    assert.equal(t.roomEnd, reason);
    assert(!t.room && !t.socket);
  }
  for (const [code, reason] of [[1000,'stopped'],[4001,'match'],[1001,'host'],[1006,'offline'],[1008,'offline']]) {
    const t = await open();
    let told;
    t.onDisconnect = () => { told = t.roomEnd; };
    t.socket.drop(code);
    assert.equal(told, reason);
    assert(t.room, 'no other server may take over the game of this guest');
    t.close();
    assert.equal(t.roomEnd, reason);
  }
  const left = await open();
  left.close();
  await Promise.resolve();
  assert.equal(left.roomEnd, undefined);
});

test('an idle host notices a dead connection and says why it ends', async () => {
  const {transport:host, sent} = fixture(new URL('https://game.example/'));
  const ready = host.hostRoom();
  const ws = host.socket;
  ws.open('cod2.host.v1');
  ws.onmessage({data:opened});
  await ready;
  host.probeRoom();
  assert.deepEqual(sent, [[0,0,0,0,0,0,0]]);
  host.close(4001);
  assert.equal(ws.closeCode, 4001);
  host.probeRoom();
  assert.equal(sent.length, 1);
});
