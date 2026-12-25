// Exercise the worker's timer adapter without relying on wall-clock timings.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const source = readFileSync(new URL('../../src/web/host_main_loop.c', import.meta.url), 'utf8');
const body = source.match(/EM_JS\(void, Web_DeferFrameTimer, \(\), \{([\s\S]*?)\n\}\);/)?.[1];
assert(body, 'Missing worker frame timer');
const install = (MainLoop, MessageChannel) =>
  runInNewContext('(() => {' + body + '})()', {MainLoop, MessageChannel});

test('each timer starts in a separate task and uses the latest frame period', () => {
  const tasks = [], periods = [];
  let channels = 0;
  class Channel {
    constructor() {
      ++channels;
      this.port1 = {};
      this.port2 = {postMessage: () => tasks.push(this.port1.onmessage)};
    }
  }
  const loop = {};
  for (const delay of [4, 3, 5, 1]) {
    loop.scheduler = () => periods.push(delay);
    install(loop, Channel);
    loop.scheduler();
    assert.equal(tasks.length, 1);
    assert.notEqual(periods.at(-1), delay);
    tasks.shift()();
    assert.equal(periods.at(-1), delay);
  }
  assert.deepEqual(periods, [4, 3, 5, 1]);
  assert.equal(channels, 1);
  loop.scheduler();
  loop.scheduler = null; // Quit cancels the loop before the task runs.
  tasks.shift()();
  assert.equal(periods.length, 4);
});

test('a worker without MessageChannel keeps the original timer', () => {
  const scheduler = () => {};
  const loop = {scheduler};
  install(loop, undefined);
  assert.equal(loop.scheduler, scheduler);
});

function gameFrames() {
  let now = 0, id = 0;
  const live = new Set(), done = new Set();
  const gl = {
    SYNC_GPU_COMMANDS_COMPLETE: 1, TIMEOUT_EXPIRED: 2, CONDITION_SATISFIED: 3,
    isContextLost: () => false,
    fenceSync(condition, flags) {
      assert.equal(condition, 1);
      assert.equal(flags, 0);
      live.add(++id);
      return id;
    },
    clientWaitSync(fence, flags, timeout) {
      assert(live.has(fence));
      assert.equal(flags, 0);
      assert.equal(timeout, 0);
      return done.has(fence) ? this.CONDITION_SATISFIED : this.TIMEOUT_EXPIRED;
    },
    deleteSync(fence) { assert(live.delete(fence)); },
    flush() {},
  };
  function load(name, args) {
    const body = source.split('EM_JS(').find(s => s.startsWith('int, ' + name + ','));
    assert(body, name);
    return runInNewContext('((' + args + ') => ' + body.slice(body.indexOf('{'), body.indexOf('\n});') + 2) + ')',
      {GLctx: gl, performance: {now: () => now}});
  }
  // The frames that the chip still has, plus 16 for each that it has finished since the last look.
  const look = load('Web_LookAtGameFrames', 'active');
  return {gl, live, done, advance: ms => { now += ms; }, look, ready: active => look(active) % 16 < 2, submit: load('Web_TrackGameFrame', '')};
}

test('two outstanding frames yield without blocking until the oldest finishes', () => {
  const q = gameFrames();
  assert(q.ready(1));
  q.submit();
  assert(q.ready(1));
  q.submit();
  assert(!q.ready(1));
  assert(!q.ready(1));
  q.done.add(1);
  assert.equal(q.look(1), 16 + 1);
  assert.equal(q.look(1), 1);
  assert.deepEqual([...q.live], [2]);
  q.submit();
  assert(!q.ready(1));
  assert(q.ready(0));
  assert.equal(q.live.size, 0);
});

test('missing or stalled GPU fences cannot stop play', () => {
  const q = gameFrames();
  q.submit();
  q.submit();
  q.advance(150); // A slow chip: 75 ms for each frame.
  assert(!q.ready(1));
  q.advance(51);
  assert(q.ready(1));
  assert.equal(q.live.size, 0);
  q.gl.fenceSync = () => null;
  assert(!q.submit());
  q.gl.fenceSync = undefined;
  assert(!q.submit());
  assert(q.ready(1));
});
