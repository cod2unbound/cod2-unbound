import {test} from 'node:test';
import {readFileSync} from 'node:fs';
import {runInNewContext} from 'node:vm';
import assert from 'node:assert/strict';

const source = readFileSync(new URL('../../src/web/launcher_servers.js', import.meta.url), 'utf8');
const peer = Uint8Array.of(192,0,2,1,113,32);
const other = Uint8Array.of(192,0,2,2,113,32);
const address = '192.0.2.1:28960';

function fixture(extended = false) {
  const timers = new Map(), sent = [], messages = [];
  let now = 0;
  const Servers = runInNewContext(source + '\nLauncherServers', {
    TextDecoder, TextEncoder, crypto, Uint8Array, performance:{now:() => now},
    setTimeout(fn,ms) { timers.set(fn,ms); return fn; }, clearTimeout(fn) { timers.delete(fn); },
  });
  const transport = {
    incoming:[], close() {}, configure() {},
    async refreshServers(ready) {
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
    const pair = [...timers].find(([,delay]) => delay === ms);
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
  return {servers, timers, messages, sent, transport, run, reply};
}

test('only Refresh sends discovery, once per listed address, at a bounded rate', async () => {
  const {servers,sent,run,reply,timers} = fixture();
  assert.equal(sent.length,0);
  await servers.refresh('/route');
  assert.equal(sent.length,1);
  assert.equal(sent[0].command,'getinfo');
  assert.deepEqual(sent[0].to,peer);
  run(45);
  assert.deepEqual(sent[1].to,other);
  const fields = '\\protocol\\118\\hostname\\^5München\\mapname\\mp_toujane\\gametype\\sd\\sv_maxclients\\16\\pswrd\\1';
  reply(other,sent[0].id,fields);
  reply(peer,'old',fields);
  assert.equal(servers.servers.size,0);
  reply(peer,sent[0].id,fields);
  const row = servers.servers.get(address);
  assert.equal(row.name,'München');
  assert.equal(row.players,0);
  assert.equal(row.capacity,16);
  assert.equal(row.ping,45);
  assert.equal(row.mode,'sd');
  assert.equal(row.locked,true);
  run(3000);
  reply(other,sent[1].id,fields);
  assert.equal(servers.servers.size,1);
  servers.stop();
  assert.equal(timers.size,0);
});

test('protocol selection follows the game edition and stale roster replies are ignored', async () => {
  for (const extended of [false,true]) {
    const {servers,sent,reply,run,timers} = fixture(extended);
    await servers.refresh('/route');
    reply(peer,sent[0].id,'\\protocol\\120\\hostname\\Test');
    assert.equal(servers.servers.has(address), extended);
    if (extended) {
      servers.roster(address);
      run(200);
      assert.equal(sent[1].command,'getstatus');
      reply(peer,'old','\n0 0 "Late"','statusResponse');
      const server = servers.servers.get(address);
      assert.equal(server.roster,undefined);
      reply(peer,sent[1].id,'\n-1 48 "^3Test"\ninvalid\n','statusResponse');
      assert.equal(server.roster.length,1);
      assert.deepEqual({...server.roster[0]}, {name:'Test', score:'-1', ping:'48'});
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
  assert(servers.servers.has(address));
  servers.roster(address);
  transport.onDisconnect();
  assert.equal(servers.servers.size,0);
  assert.equal(timers.size,0);
  assert.match(messages.at(-1), /disconnected/);
});
