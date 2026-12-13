// Page transport, with a controllable peer and clock. No external service.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const library = readFileSync(new URL('../../src/web/cod2x_script_websocket.js', import.meta.url), 'utf8');
const endpoint = 'wss://match.example/round';
function page(allowed = [endpoint]) {
  const lifetime = new AbortController(), window = new EventTarget();
  const timers = new Map(), peers = [];
  const buffer = new SharedArrayBuffer(4096);
  const bytes = new Uint8Array(buffer), words = new Int32Array(buffer);
  class Peer {
    constructor(url) { this.url = url; this.readyState = 0; peers.push(this); }
    open() { this.readyState = 1; this.onopen(); }
    send(text) { this.sent = text; }
    close() { this.readyState = 2; }
  }
  const scope = {
    Module:{gameLifetime:lifetime.signal}, window,
    URL, TextEncoder, WebSocket:Peer, HEAP32:words, HEAPU8:bytes, UTF8ToString:x=>x,
    setTimeout(fn, ms) { timers.set(fn, ms); return fn; },
    clearTimeout(id) { timers.delete(id); },
    document:{querySelectorAll(selector) {
      assert.equal(selector, 'meta[name="cod2x-mod-socket"]');
      return allowed.map(content => ({content}));
    }},
    addToLibrary(lib) { scope.modSockets=lib.$modSockets; scope.lib=lib; }
  };
  runInNewContext(library, scope);
  return {
    lifetime, window,
    peers, timers, ready:()=>words[1],
    start(url=endpoint,headers='',delay=200) {
      Atomics.store(words,1,0); // Cod2x_WebSocketConnect initializes each new slot.
      return scope.lib.Web_ModSocketStart(4,url,headers,delay);
    },
    send:text=>scope.lib.Web_ModSocketSend(4,text),
    close:()=>scope.lib.Web_ModSocketClose(4),
    free:()=>scope.lib.Web_ModSocketFree(4),
    next() {
      const n = words[1];
      assert(n > 0 && n < 4000);
      const flags = scope.lib.Web_ModSocketTake(4,64);
      assert.equal(bytes[64+n-1],0);
      return [flags,Buffer.from(bytes.slice(64,64+n-1)).toString()];
    },
    fire(ms) {
      assert.equal(timers.size,1);
      const [[fn,delay]]=timers;
      assert.equal(delay,ms);
      timers.delete(fn);
      fn();
    }
  };
}

test('mod sockets need an exact, dedicated endpoint and a supported handshake', () => {
  assert.equal(page([]).start(),0);
  const t = page();
  for (const url of [endpoint+'2',endpoint+'?extra=1','https://other.example/round'])
    assert.equal(t.start(url),0);
  assert.equal(t.start(endpoint,'X-Test: value\r\n'),0);
  assert.equal(t.peers.length,0);
  assert.equal(t.start('https://match.example/round'),1);
  assert.equal(t.peers[0].url,endpoint);
  assert.equal(t.send('waiting'),0);
  t.close();
  assert.equal(t.ready(),-1);
  assert.equal(t.timers.size,0);
  t.free();
});

test('a stalled worker bounds text by encoded bytes, then receives the error and close', () => {
  const t = page();
  t.start();
  const [peer] = t.peers;
  peer.open();
  peer.onmessage({data:'日'.repeat(1024 * 1024 + 1)});
  assert.deepEqual(t.next(),[1,'']);
  assert.deepEqual(t.next(),[4,'MG_MAX_RECV_SIZE']);
  assert.deepEqual(t.next(),[3|256,'']);
  assert.equal(t.ready(),0);
  t.free();
  assert.equal(t.timers.size,0);
});

test('page departure or game abort ends retries even when the worker is stopped', () => {
  const t = page();
  t.start();
  t.peers[0].open();
  t.window.dispatchEvent(new Event('pagehide'));
  assert.equal(t.peers[0].readyState,2);
  assert.equal(t.timers.size,0);
  assert.deepEqual(t.next(),[1,'']);
  assert.deepEqual(t.next(),[3|512,'']);
  t.free();
  t.start();
  t.fire(200);
  t.lifetime.abort();
  assert.equal(t.timers.size,0);
  assert.deepEqual(t.next(),[4,'Connect timeout']);
  assert.equal(t.ready(),-1);
  t.free();
  assert.equal(t.start(),0);
});

test('ordered text, local close without peer acknowledgement, no late events on reuse', () => {
  const t = page();
  t.start();
  const [first] = t.peers;
  first.open();
  const late = first.onmessage;
  first.onmessage({data:new ArrayBuffer(4)});
  first.onmessage({data:'Héllo'});
  first.onmessage({data:''});
  assert.equal(t.send('restart'),1);
  assert.equal(first.sent,'restart');
  t.close();
  t.close();
  assert.equal(t.send('after'),0);
  assert.deepEqual(t.next(),[1,'']);
  assert.deepEqual(t.next(),[2,'Héllo']);
  assert.deepEqual(t.next(),[2,'']);
  assert.deepEqual(t.next(),[3|512,'']);
  assert.equal(t.ready(),-1);
  t.free();
  t.start();
  late({data:'stale'});
  assert.equal(t.ready(),0);
  t.peers[1].open();
  assert.deepEqual(t.next(),[1,'']);
  assert.equal(t.ready(),0);
  t.free();
  assert.equal(t.timers.size,0);
});

test('timeout, retry, abrupt loss and peer close preserve the native close flags', () => {
  const t = page();
  t.start();
  t.fire(200);
  assert.deepEqual(t.next(),[4,'Connect timeout']);
  t.fire(200);
  t.peers[1].open();
  t.peers[1].onclose({code:1006,wasClean:false});
  assert.deepEqual(t.next(),[1,'']);
  assert.deepEqual(t.next(),[3|256,'']);
  assert.equal(t.send('disconnected'),0);
  t.fire(200);
  t.peers[2].open();
  t.peers[2].onclose({code:1000,wasClean:true});
  assert.deepEqual(t.next(),[1,'']);
  assert.deepEqual(t.next(),[3,'']);
  t.close();
  assert.equal(t.ready(),-1);
  assert.equal(t.timers.size,0);
  t.free();
});
