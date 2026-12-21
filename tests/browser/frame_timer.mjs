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
