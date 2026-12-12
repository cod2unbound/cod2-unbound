// Hold the relay's opening event until the engine has handed off its datagrams.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const source = readFileSync(new URL('../../src/web/game_transport.js', import.meta.url), 'utf8');
const server = [127,0,0,1,113,32];
const other = [127,0,0,1,113,33];
function query(text) {
  return Uint8Array.of(255,255,255,255,...new TextEncoder().encode(text));
}

function fixture() {
  const sent = [];
  class WebSocket {
    static OPEN = 1;
    readyState = 0;
    bufferedAmount = 0;
    open(protocol = 'cod2.route.v1') {
      this.protocol = protocol;
      this.readyState = 1;
      this.onopen();
    }
    send(packet) { sent.push([...packet]); }
    close() { this.readyState = 3; queueMicrotask(() => this.onclose()); }
  }
  const location = new URL('http://127.0.0.1/');
  const transport = runInNewContext(source + '\nnew CoD2GameTransport()', {
    WebSocket, URL, location, setTimeout, clearTimeout, Uint8Array,
    fetch: async () => ({ok:true, json:async () => [['127.0.0.1',28960]]}), AbortSignal,
  });
  transport.configure('/route');
  let drops = 0;
  transport.onDisconnect = () => ++drops;
  return {transport, sent, drops:() => drops};
}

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
  assert.equal(transport.socket,null);
});

test('recent directory replies preserve the original bytes and leave cold addresses ready for ping', async () => {
  const info = '\\protocol\\118\\hostname\\München\\gametype\\dm';
  let now = 100;
  const transport = runInNewContext(source + '\nnew CoD2GameTransport()', {
    URL, AbortSignal, Date:{now:()=>now}, location:new URL('http://127.0.0.1/'),
    fetch:async url => {
      assert.equal(url.searchParams.get('details'),'1');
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
  transport.close();
  assert.equal(transport.directoryDetails,undefined);
});
