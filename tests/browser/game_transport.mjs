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
    static made = [];
    constructor(url) { this.url = url; WebSocket.made.push(this); }
    open(protocol = 'cod2.route.v1') {
      this.protocol = protocol;
      this.readyState = 1;
      this.onopen?.();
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

for (const owner of ['worker', 'page']) test(`a key shown before the relay's connection follows once it opens, owned by the ${owner}`, async () => {
  const {transport, sent} = fixture(new URL('https://game.example/'));
  const request = query('getKeyAuthorize TEST-ONLY');
  const shown = request.slice();
  assert.equal(transport.send(shown, true), true);
  shown.fill(0);
  assert.equal(transport.authSocket ?? null, null);
  if (owner === 'worker') transport.routeState(transport.delegateRoute(() => {}), 1);
  else {
    transport.sendAddressed(query('getchallenge'), Uint8Array.from(server));
    transport.socket.open();
    await transport.ensureRoute();
  }
  transport.authSocket.open('cod2.auth.v1');
  assert.deepEqual(sent.at(-1), [...request]);
  // It goes once.
  const all = sent.length;
  if (owner === 'worker') transport.routeState(transport.workerRoute.id, 1);
  assert.equal(sent.length, all);
  assert.equal(transport.earlyAuthorization, null);
});

test('no copy of the key stays behind', () => {
  const {transport} = fixture(new URL('https://game.example/'));
  const request = query('getKeyAuthorize TEST-ONLY');
  transport.send(request, true);
  const replaced = transport.earlyAuthorization;
  transport.send(request, true);
  assert(replaced.every(value => value === 0));
  assert.deepEqual([...transport.earlyAuthorization], [...request]);

  // Every copy that waits for the key's own connection.
  const copies = [];
  const watched = bytes => { bytes.slice = () => { const copy = Uint8Array.from(bytes); copies.push(copy); return copy; }; return bytes; };
  transport.routeState(transport.delegateRoute(() => {}), 1);
  transport.closeAuthorization();
  transport.sendAuthorization(watched(query('getKeyAuthorize TEST-ONLY')));
  transport.authSocket.open('cod2.auth.v1');
  transport.closeAuthorization();
  transport.sendAuthorization(watched(query('getKeyAuthorize TEST-ONLY')));
  transport.authSocket.drop(1006);
  assert.equal(copies.length, 2);
  assert(copies.every(copy => copy.every(value => value === 0)));
});

test('a key shown for a join that never connected is not kept', async () => {
  const {transport} = fixture(new URL('https://game.example/'));
  transport.send(query('getKeyAuthorize TEST-ONLY'), true);
  const refused = transport.ensureRoute();
  transport.socket.drop(1006);
  await assert.rejects(refused);
  assert.equal(transport.earlyAuthorization, null);
  for (const end of [() => transport.close(), () => transport.routeState(transport.delegateRoute(() => {}), 0)]) {
    transport.send(query('getKeyAuthorize TEST-ONLY'), true);
    const kept = transport.earlyAuthorization;
    end();
    assert.equal(transport.earlyAuthorization, null);
    assert(kept.every(value => value === 0));
    assert.equal(transport.authSocket ?? null, null);
    transport.close();
  }
  transport.suspended = true;
  transport.send(query('getKeyAuthorize TEST-ONLY'), true);
  assert.equal(transport.earlyAuthorization, null);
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
      assert.equal(options.cache,'no-store');
      // Relays without the question for one server still know their directory.
      if (options.method === 'POST') return {ok:false, status:405};
      assert.equal(url.searchParams.get('check'),'192.0.2.1:28960');
      return {ok:true, json:async () => reply};
    },
  });
  const check = () => transport.checkJoin('192.0.2.1:28960');
  await assert.rejects(check(), /no multiplayer relay/);
  transport.configure('wss://game.test:8081/route');
  for (reply of [{result:'listed'}, [['192.0.2.1',28960]]]) await check();
  for (reply of [{result:'port'}, [['192.0.2.1',28961]]]) await assert.rejects(check(), /port/);
  for (reply of [{result:'address'}, []]) await assert.rejects(check(), /does not reach that server/);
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

test('the relay says whether the key server answers a match, and anything unclear is no answer', async () => {
  let reply;
  const asked = [];
  const transport = runInNewContext(source + '\nnew CoD2GameTransport()', {
    URL, AbortSignal, location:new URL('https://game.test/'),
    async fetch(url, options) {
      asked.push([url.href, options.method, options.body]);
      if (reply instanceof Error) throw reply;
      return reply;
    },
  });
  const match = '198.51.100.7:28961', ask = () => transport.keyServer(match);
  // A page without a relay has nobody to ask.
  assert.equal(await ask(), undefined);
  assert.equal(asked.length, 0);
  transport.configure('wss://game.test:8081/route');
  const body = json => ({ok:true, status:200, json:async () => json});
  for (const [answer, known] of [[body({keyServer:'silent'}), 'silent'], [body({keyServer:'answers'}), 'answers'],
      // A CoD2x match or another server. A relay that is older than this page, or only for the home network.
      [body({}), null], [body({keyServer:'maybe'}), null], [body({result:'listed', address:match}), null],
      [{ok:false, status:404}, null], [{ok:false, status:502}, undefined], [Error('offline'), undefined]]) {
    reply = answer;
    assert.equal(await ask(), known);
  }
  assert.deepEqual(asked[0], ['https://game.test:8081/servers?keys', 'POST', match]);
  // A host's match is on the site's own relay.
  transport.room = true;
  reply = body({keyServer:'silent'});
  assert.equal(await ask(), 'silent');
  assert.equal(asked.at(-1)[0], 'https://game.test/servers?keys');
});

test('one server is asked for in the body, by address or name, and only a clear refusal stops a join', async () => {
  let reply;
  const asked = [];
  const transport = runInNewContext(source + '\nnew CoD2GameTransport()', {
    URL, AbortSignal, Uint8Array, location:new URL('https://game.test/'),
    async fetch(url, options) {
      asked.push([url.href, options.method, options.body]);
      return {ok:true, json:async () => reply};
    },
  });
  transport.configure('wss://game.test:8081/route');
  reply = {result:'answered', address:'198.51.100.7:28961'};
  const found = await transport.findServer('play.example.com:28961');
  assert.deepEqual([found.result, found.address, [...found.peer]], ['answered', '198.51.100.7:28961', [198,51,100,7,113,33]]);
  assert.deepEqual(asked, [['https://game.test:8081/servers', 'POST', 'play.example.com:28961']]);
  // An answer without a usable address is no answer.
  for (const address of [undefined, 'play.example.com:28961', '198.51.100.7:0', '198.51.100.300:1']) {
    reply = {result:'answered', address};
    await assert.rejects(transport.findServer('play.example.com:28961'), /unavailable/);
  }
  const join = refused => transport.checkJoin('198.51.100.7:28961', refused);
  for (const result of ['answered', 'listed']) {
    reply = {result, address:'198.51.100.7:28961'};
    await join();
  }
  const denied = [];
  // The game's own tries can still reach a slow server.
  for (const result of ['silent', 'busy']) {
    reply = {result};
    await join();
    await join(reason => denied.push(reason));
  }
  // A full site is said before the game loads. A game that already runs goes on.
  reply = {result:'full'};
  await assert.rejects(join(), /places for players/);
  await join(reason => denied.push(reason));
  assert.deepEqual(denied, []);
  for (const [result, reason] of [['network', 'address'], ['address', 'address'], ['port', 'port']]) {
    reply = {result};
    await assert.rejects(join(), reason === 'port' ? /that port/ : /that server/);
    await join(word => denied.push(word));
    assert.equal(denied.pop(), reason);
  }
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
  const handlers = readFileSync(new URL('../../src/web/game_start.js', import.meta.url), 'utf8') + '\n' + shell.slice(shell.indexOf('const hosting = GameStart.installHosting'), shell.indexOf('let touchCapture;'));
  const complete = shell.slice(shell.indexOf('connectionEventComplete:'), shell.indexOf('      renderFrame: GameStart.frameMeter(overlay)'));
  const Module = runInNewContext(handlers + `
    if (openMatch) Object.defineProperty(hosting,'control',{value:openMatch});
    const Module = {
      _cod2_web_connection_event(n) { requests.push(n); },
      _cod2_web_stop_host(id) { stopped.push(id); },
      _Sys_WebFrame() { frames.push(1); },
      ${complete}
    };
    Module.clientState = GameStart.clientState({
      ...globalThis, Module, enableBackgroundHost,
      set connectionState(n) { connectionState = n; },
      get joinedServer() { return joinedServer; },
      set joinedServer(s) { joinedServer = s; },
      set endedServer(s) { endedServer = s; },
    });
    Module`, {
    window:{addEventListener(key, fn) { events[key] = fn; }},
    document:{hidden, getElementById(id) { assert.equal(id,'hostError'); return notice; }},
    location:new URL('http://127.0.0.1/'), URL, hostedHostRelay:'ws://127.0.0.1/host', crypto:{randomUUID},
    Worker:class { postMessage() {} terminate() {} },
    transport, WebSocket:{OPEN:1}, requests, frames, stopped, failed:false, openMatch:undefined, serverStuck() {}, acceptsGameInput:()=>true,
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

test('a page that is left gives its place back, also for a game on its own thread', () => {
  const word = 'a1'.repeat(16), asked = [];
  const transport = runInNewContext(source + '\nnew CoD2GameTransport()', {URL, location:new URL('https://play.example.org/'),
    fetch:async (url, {method, body, keepalive}) => { asked.push([url.href, method, body, keepalive]); }});
  transport.configure('/route');
  // Whoever is on no server has nothing to give back.
  transport.leavePlace();
  transport.heard(JSON.stringify({place:word}));
  transport.leavePlace();
  transport.leavePlace('b2'.repeat(16));
  assert.deepEqual(asked, [word, 'b2'.repeat(16)].map(word => ['https://play.example.org/route', 'POST', 'leave ' + word, true]));
  let kept;
  transport.onPlace = word => { kept = word; };
  transport.heard(JSON.stringify({place:word}));
  assert.equal(kept, word);
  transport.close();
  assert.equal(kept, '');

  for (const [place, given] of [[undefined, undefined], [() => '', undefined], [() => word, word]]) {
    const left = [], page = lifecycle(false, setTimeout, {UTF8ToString:text => text});
    page.transport.leavePlace = word => left.push(word);
    page.Module._cod2_web_route_place = place;
    page.events.pagehide({persisted:true});
    assert.deepEqual(left, [given]);
    page.transport.close();
  }
});

test('a hosted server saves its log before anything else when the page goes', () => {
  for (const persisted of [false, true]) {
    const steps = [];
    // Firefox can stop the page's code in any call after the first.
    const {transport, events} = lifecycle(false, setTimeout, {
      cod2HostedServer:{leave() { steps.push('saved'); }},
      voiceInput:{reset() { steps.push('stopped'); throw Error('stopped'); }},
    });
    transport.workerHost = {stop() {}, leave() { steps.push('relay'); }};
    assert.throws(() => events.pagehide({persisted}), /stopped/);
    assert.deepEqual(steps, persisted ? ['saved', 'relay', 'stopped'] : ['saved', 'stopped']);
    events.pagehide({persisted});
    assert.equal(steps.filter(step => step === 'saved').length, 1);
    transport.close();
  }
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

test('a page that is left takes its match from the relay at once, before the browser can keep it', async () => {
  let closed = 0;
  const {events, Module, requests} = lifecycle(false, setTimeout, {hostedHostRelay:null, openMatch:{serverRunning() {}, leave() { ++closed; }}});
  await Module.localServerState(true);
  Module.clientState(8);
  events.pagehide({persisted:true});
  assert.deepEqual([closed, requests], [1, []]);
});

test('a player learns why a match ended, also when the game heard of the end first', async () => {
  const cards = [], link = 'https://game.example/index.html#join=198.51.100.1:28961';
  let now = 0;
  const join = async () => {
    const page = lifecycle(false, setTimeout, {gameLaunch:{home:'https://game.example/index.html#home'}, GameLaunch:{remember() {}},
      performance:{now:() => now}, cod2HostPanel:{prepare() {}, show() {}, serverEnded:(...card) => cards.push(card)}});
    const opened = page.transport.ensureRoute();
    page.transport.socket.open();
    await opened;
    page.Module.clientState(8, '198.51.100.1:28961');
    return page;
  };
  for (const [first, later, code, expected] of [[false, 0, 4000, [['stopped', link]]], [true, 300, 4001, [['match', link]]], [true, 300, 4002, [['host', link]]],
    // A connection of this player that ends in the menu, and a match that ends long after it was left.
    [true, 300, 1006, []], [true, 6000, 4001, []]]) {
    const {transport, Module} = await join();
    if (first) Module.clientState(0);
    now += later;
    transport.socket.onclose({code});
    await Promise.resolve();
    assert.deepEqual(cards.splice(0), expected, String(code));
  }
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

// export-begin: codx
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
  // A relay passes on only what a server named, and the game asks for these itself.
  enabled.routeState(enabled.workerRoute.id, 2);
  assert.equal(enabled.archiveURL(root+'zpam334.iwd'), 'https://play.example/zpam/main/zpam334.iwd');
  const other = setup(false);
  other.routeState(other.workerRoute.id, 2);
  const local = new URL(other.archiveURL(root+'zpam334.iwd'));
  assert.equal(local.pathname, '/archive');
  assert.equal(local.searchParams.get('url'), root+'zpam334.iwd');
});
// export-end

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

// export-begin: codx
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
// export-end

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

// export-begin: codx
test('the local CoD2x identity is ready before startup and the worker can take the route', async () => {
  const shell = readFileSync(new URL('../../src/web/shell.html', import.meta.url), 'utf8');
  const start = shell.indexOf('await globalThis.GameEdition?.localRoute(');
  const end = shell.indexOf('Module.callMain(GAME_ARGS);');
  assert(start > 0 && start < end);
  const program = readFileSync(new URL('../../src/web/game_start.js', import.meta.url),'utf8');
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
    const ready = runInNewContext(program + '\n(async () => {' + boot + '})()', {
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
// export-end

test('a host receives its public address only after the same-origin handshake', async () => {
  const {transport:t} = fixture(new URL('https://game.example/'));
  const ready = t.hostRoom({edition:'stock', listed:true});
  const socket = t.socket;
  assert.equal(String(socket.url), 'wss://game.example/match?edition=stock&listed=1');
  socket.open('cod2.host.v1');
  const reply = {address:'198.51.100.1:28963', listed:true};
  socket.onmessage({data:JSON.stringify(reply)});
  // This relay passes on no files, or names an address elsewhere.
  assert.deepEqual({...await ready}, {...reply, files:''});
  assert(t.hosting && t.connected);
  assert.equal(t.delegateRoute(()=>{}),0);
  t.close();
  assert(!t.hosting && !t.connected);
});

test('a match gives its files piece by piece, as the relay asks for them', async () => {
  const {transport:t, sent} = fixture(new URL('https://game.example/cod2.html'));
  const ready = t.hostRoom(), room = t.socket;
  room.open('cod2.host.v1');
  room.onmessage({data:JSON.stringify({address:'198.51.100.1:28961', listed:false, files:'https://game.example/match/files/abc'})});
  assert.equal((await ready).files, 'https://game.example/match/files/abc');
  const bytes = Uint8Array.from({length:3000}, (_, i) => i & 255), reads = [];
  const file = {size:3000, slice:(from, to) => { reads.push([from, to]); return new Blob([bytes.subarray(from, to)]); }};
  const texts = [];
  room.send = text => texts.push(text);
  const offered = t.offerFiles(new Map([['main/a.iwd', file], ['main/iw_01.iwd', {size:9}]]));
  assert.deepEqual(JSON.parse(texts[0]), {files:{'main/a.iwd':3000, 'main/iw_01.iwd':9}});
  room.onmessage({data:JSON.stringify({offered:['main/a.iwd']})});
  assert.deepEqual([...await offered], ['main/a.iwd']);
  const {constructor} = room;
  t.constructor.ahead = 2000;
  const send = async (words, ask) => {
    const before = constructor.made.length;
    room.onmessage({data:JSON.stringify(words)});
    const [socket] = constructor.made.slice(before);
    if (!socket) return null;
    socket.open('cod2.send.v1');
    for (const size of ask) socket.onmessage({data:String(size)});
    for (let i = 0; i < 20; ++i) await new Promise(setImmediate);
    return socket;
  };
  // Nothing that this page did not name.
  assert.equal(await send({send:'t', file:'main/b.iwd'}, []), null);
  const upload = await send({send:'t', file:'main/a.iwd'}, [1000, 900, 1000, 100]);
  assert.equal(String(upload.url), 'wss://game.example/match/send?ticket=t');
  assert.deepEqual(sent.map(piece => piece.length), [1000, 900, 1000, 100]);
  assert.deepEqual(sent.flat(), [...bytes]);
  // The disk is read in large parts, and not for each piece.
  assert.deepEqual(reads, [[0, 2000], [1900, 3900]]);
  file.slice = () => ({arrayBuffer:async () => { throw Error('gone'); }});
  assert.equal((await send({send:'u', file:'main/a.iwd'}, [1000])).readyState, 3);
  t.close();
});

test('opening a match refuses odd replies and insecure origins, and says why the relay refused', async () => {
  const open = () => {
    const {transport:t} = fixture(new URL('https://game.example/'));
    const opening = t.hostRoom();
    t.socket.open('cod2.host.v1');
    return {t, opening};
  };
  for (const data of ['{}', 'null', '198.51.100.1:28960', '{"address":"198.51.100.1:70000"}', '{"address":"198.51.100.1:28960 +quit"}',
                      '{"address":"198.51.100.300:28960"}']) {
    const {t, opening} = open();
    t.socket.onmessage({data});
    await assert.rejects(opening, /match/);
    assert.equal(t.socket, null);
    assert.equal(t.room, false);
  }
  for (const [code, problem] of [[1008,'limit'], [1013,'busy'], [1011,'offline'], [1006,'offline']]) {
    const {t, opening} = open();
    t.socket.drop(code);
    await assert.rejects(opening);
    assert.equal(t.roomProblem, problem);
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

const opened = JSON.stringify({address:'198.51.100.1:28963', listed:false});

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
  const answer = async reply => {
    const result = transport.askServer();
    const length = transport.readDatagram(heap, 6, 190, 0, 4);
    assert.equal(String.fromCharCode(...heap.slice(6, 6 + length)), '\xff\xff\xff\xffgetstatus');
    assert.deepEqual([...heap.slice(0, 6)], [192,0,2,3,0,1]);
    if (reply) {
      const bytes = query(reply);
      heap.set(bytes, 6);
      assert(transport.sendDatagram(heap, 6, bytes.length, 0, 4));
    } else t.mock.timers.tick(1000);
    return result;
  };
  assert.equal(await answer('statusResponse\n\\mapname\\mp_toujane\n'), 'statusResponse\n\\mapname\\mp_toujane\n');
  assert.equal(await answer(), null);
  // A closing page leaves no question open.
  const last = transport.askServer();
  transport.close();
  assert.equal(await last, null);
  assert.equal(woken, 3);
  assert.equal(sent.length, 0);
});

test('a host\'s key checks stay on the hosting socket and retain the engine address', async () => {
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

test('a player learns why the server is gone, on the page and from the game thread', () => {
  for (const [code, why, state] of [[4000,'stopped',-1], [4001,'match',-2], [4002,'host',-3], [1001,'offline',0], [1006,'offline',0], [1000,'offline',0]]) {
    const {transport:worker} = fixture(new URL('https://game.example/'));
    let told;
    worker.onDisconnect = () => { told = worker.ending; };
    worker.ensureRoute().catch(() => {});
    worker.socket.open();
    worker.socket.drop(code);
    assert.equal(told, why);
    assert.equal(worker.endState + 0, state);
    const {transport:page} = fixture(new URL('https://game.example/'));
    page.onDisconnect = () => { told = page.ending; };
    const route = page.delegateRoute(() => {});
    page.routeState(route, 1);
    told = undefined;
    page.routeState(route, worker.endState);
    assert.equal(told, why);
  }
  const engine = readFileSync(new URL('../../src/web/host_main_loop.c', import.meta.url), 'utf8');
  assert.match(engine, /route\.onDisconnect = \(\) => Module\._cod2_web_route_event\(id, route\.endState\);/);
});

test('a player whose line broke comes back to the same place, and the game only waits', async t => {
  t.mock.timers.enable({apis:['setTimeout']});
  let now = 0;
  const word = 'ab'.repeat(16), sockets = [], sent = [];
  const settle = async () => { for (let turn = 0; turn < 12; turn++) await null; };
  const pass = async ms => { for (let part = 0; part < ms; part += 100) { now += 100; t.mock.timers.tick(100); await settle(); } };
  class WebSocket {
    static OPEN = 1;
    static CLOSING = 2;
    static CLOSED = 3;
    readyState = 0;
    bufferedAmount = 0;
    constructor() { sockets.push(this); }
    open() { this.protocol = 'cod2.route.v1'; this.readyState = 1; this.onopen(); }
    send(packet) { sent.push([sockets.indexOf(this), typeof packet === 'string' ? packet : 'packet']); }
    say(words) { this.onmessage({data:typeof words === 'string' ? words : JSON.stringify(words)}); }
    packet() { this.onmessage({data:Uint8Array.of(...server, 1, 2, 3).buffer}); }
    close() { this.closed = true; if (this.readyState < 2) { this.readyState = 2; queueMicrotask(() => this.drop(1005)); } }
    drop(code) { this.readyState = 3; this.onclose?.({code}); }
  }
  const start = async () => {
    sockets.length = sent.length = 0;
    const transport = runInNewContext(source + '\nnew CoD2GameTransport()', {
      WebSocket, URL, URLSearchParams, location:new URL('https://game.example/'), setTimeout, clearTimeout, Uint8Array, ArrayBuffer, performance:{now:() => now}});
    transport.configure('/route');
    const drops = [];
    transport.onDisconnect = () => drops.push(transport.ending);
    const send = () => transport.sendAddressed(Uint8Array.of(9), server);
    send();
    sockets[0].open();
    await settle();
    return {transport, drops, send};
  };

  // Nobody has let this player in, so there is nothing to come back to.
  const early = await start();
  sockets[0].drop(1006);
  assert.deepEqual([early.drops, sockets.length], [['offline'], 1]);

  // The browser says that the line is gone. The second try gets through.
  const {transport, drops, send} = await start();
  sockets[0].say({place:word});
  sockets[0].drop(1006);
  assert.equal(send(), false);
  sockets[1].drop(1006);
  await pass(1000);
  sockets[2].open();
  await settle();
  assert.deepEqual(sent.at(-1), [2, 'return ' + word]);
  assert.equal(send(), false, 'nothing goes out before the relay has answered');
  sockets[2].say({place:word});
  await settle();
  assert.deepEqual([send(), sent.at(-1), drops, sockets.length], [true, [2, 'packet'], [], 3]);

  // It is silent, and the relay answers: a server that loads its next map.
  for (let time = 0; time < 9000; time += 100) {
    await pass(100);
    send();
    if (sent.at(-2)?.[1] === 'here') sockets[2].say({here:true});
  }
  assert.equal(sockets.length, 3);
  // The game itself loads a map, and nothing is read meanwhile.
  await pass(10000);
  send();
  assert.equal(sockets.length, 3);
  // Nobody answers. The old connection must not say farewell before the new one has the place.
  for (let time = 0; time < 6000 && sockets.length < 4; time += 100) { await pass(100); send(); }
  assert.deepEqual([sockets.length, sockets[2].closed], [4, undefined]);
  sockets[2].packet();
  assert.equal(transport.incoming.length, 0);
  sockets[3].open();
  await settle();
  sockets[3].say({place:word});
  await settle();
  assert.deepEqual([sockets[2].closed, send(), drops], [true, true, []]);

  // The match ended meanwhile, or the place is gone.
  for (const [code, why] of [[4001, 'match'], [4003, 'offline']]) {
    const late = await start();
    sockets[0].say({place:word});
    sockets[0].drop(1006);
    sockets[1].open();
    await settle();
    sockets[1].drop(code);
    await settle();
    assert.deepEqual([late.drops, late.transport.place, late.transport.returning, sockets.length], [[why], null, null, 2]);
  }
  // The line stays away: the game hears it once, after the relay has given the place up.
  const lost = await start();
  sockets[0].say({place:word});
  sockets[0].drop(1006);
  for (let time = 0; time < 40; time++) { await pass(1000); if (sockets.at(-1).readyState < 2) sockets.at(-1).drop(1006); }
  assert.deepEqual([lost.drops, lost.transport.returning], [['offline'], null]);
  // The player leaves while the line is down.
  const left = await start();
  sockets[0].say({place:word});
  sockets[0].drop(1006);
  left.transport.close();
  const tries = sockets.length;
  await pass(5000);
  assert.deepEqual([left.drops, sockets.length], [[], tries]);
});

test('a refused clock worker leaves a background match connected and can be tried again', async () => {
  let tries=0;
  const {transport,Module,events,frames} = lifecycle(true,setTimeout,{Worker:class {
    constructor() { if (++tries === 1) throw Error('worker blocked'); }
    postMessage() {}
    terminate() {}
  }});
  const opened=transport.ensureRoute();
  transport.socket.open();
  await opened;
  Module.clientState(8);
  assert(transport.connected);
  assert.equal(tries,1);
  events.pageshow();
  assert.equal(tries,2);
  assert.deepEqual(frames,[]);
  transport.close();
});
