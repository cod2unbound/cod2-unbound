// Exercise the page half of the worker transport without contacting any service.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {setImmediate as tick} from 'node:timers/promises';
import {runInNewContext} from 'node:vm';

const library = readFileSync(new URL('../../src/web/cod2x_script_http.js', import.meta.url), 'utf8');
const origin = 'https://match.example';
const service = origin + '/round';

function transport() {
  const calls = [];
  const buffer = new SharedArrayBuffer(4096);
  const bytes = new Uint8Array(buffer), words = new Int32Array(buffer);
  const scope = {
    URL, Headers, AbortController, TextEncoder, setTimeout, clearTimeout,
    HEAP32:words, HEAPU32:new Uint32Array(buffer), HEAPU8:bytes, UTF8ToString:x=>x,
    document:{querySelectorAll:()=>[{content:origin}]},
    fetch:(url, options) => new Promise(resolve => calls.push({url, options, resolve})),
    addToLibrary(lib) { scope.modHttp=lib.$modHttp; scope.lib=lib; }
  };
  runInNewContext(library, scope);
  const start = (address=service, limit=1024, timeout=0) =>
    scope.lib.Web_HttpStart(4, 8, address, 'POST', 24, 3, 'X-Test: stop\r\n', timeout, limit);
  return {calls, start, words, bytes, take:()=>scope.lib.Web_HttpTake(4, 64),
          cancel:()=>scope.lib.Web_HttpCancel(4)};
}

test('only the configured service receives the copied request', async () => {
  const t = transport();
  for (const address of ['https://other.example/', origin + '.invalid/', origin + ':444/'])
    assert.equal(t.start(address), 0);
  assert.equal(t.calls.length, 0);
  t.bytes.set([65,0,66],24);
  assert.equal(t.start(),1);
  t.bytes.fill(0,24,27);
  const {options,resolve} = t.calls[0];
  assert.equal(options.credentials,'omit');
  assert.equal(options.redirect,'error');
  assert.equal(options.referrerPolicy,'no-referrer');
  assert.deepEqual([...options.body],[65,0,66]);
  assert.equal(options.headers.get('x-test'),'stop');
  resolve(new Response('saved',{status:207}));
  await tick();
  assert(t.words[1]);
  assert.equal(t.take(),207);
  const end = 64+t.words[2];
  assert.equal(t.bytes[end],0);
  assert.equal(t.words[3],5);
  assert.equal(Buffer.from(t.bytes.slice(end+1,end+7)).toString(),'saved\0');
});

test('late completion after shutdown cannot overwrite a reused slot', async () => {
  const t = transport();
  t.start();
  t.cancel();
  assert(t.calls[0].options.signal.aborted);
  assert.equal(t.take(),-3);
  t.words[1]=0;
  t.start();
  t.calls[0].resolve(new Response('old game'));
  await tick();
  assert.equal(t.words[1],0);
  t.calls[1].resolve(new Response('new'));
  await tick();
  assert.equal(t.take(),200);
  assert.equal(t.words[3],3);
});

test('the receive limit covers the exposed headers and the streamed body', async () => {
  const t = transport();
  t.start(service,100);
  t.calls[0].resolve(new Response('a'.repeat(100)));
  await tick();
  assert(t.calls[0].options.signal.aborted);
  assert.equal(t.take(),-2);
});
