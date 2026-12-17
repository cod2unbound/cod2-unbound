// Feed the actual page clock deterministic timestamps, independently of Com_Frame.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const html = readFileSync(new URL('../../src/web/shell.html', import.meta.url), 'utf8');
const start = html.indexOf('function watchDisplayRate(');
const end = html.indexOf('async function startGame(', start);
assert(start > 0 && end > start, 'The shell must measure the display rate');

function clock() {
  let next, now = 0;
  const rates = [];
  const page = {
    failed:false, document:{hidden:false},
    requestAnimationFrame(fn) { assert(!next); next = fn; },
    Module:{_Sys_WebSetDisplayRate(hz) { rates.push(hz); }},
  };
  runInNewContext(html.slice(start, end)+'\nwatchDisplayRate()', page);
  function frame(dt, quantize = false) {
    now += dt;
    const fn = next;
    next = null;
    fn(quantize ? Math.round(now) : now);
  }
  function display(hz, seconds = 3, quantize = false) {
    for (let i=0; i<hz*seconds; ++i) frame(1000/hz, quantize);
  }
  return {rates, frame, display, page, pending:() => !!next};
}

test('detects animation cadence and monitor changes without a list of preset modes', () => {
  const c = clock();
  for (const hz of [59.94, 75, 120, 143.86, 165, 240, 60]) c.display(hz);
  assert.deepEqual(c.rates,[60,75,120,144,165,240,60]);
});

test('coarse timestamps, a lost callback and a background pause do not create new modes', () => {
  const c = clock();
  c.display(120,3,true);
  c.frame(2000/120,true);
  c.display(120,3,true);
  c.page.document.hidden = true;
  c.display(30);
  c.page.document.hidden = false;
  c.frame(30000);
  c.display(120);
  assert.deepEqual(c.rates,[120]);
  c.page.failed = true;
  c.frame(16);
  assert(!c.pending());
});

test('does not present an arbitrary average of variable intervals as a fixed mode', () => {
  const c = clock();
  c.display(60);
  for (let i=0; i<500; ++i) c.frame(i%2 ? 9 : 14);
  c.display(90);
  assert.deepEqual(c.rates,[60,0,90]);
});

test('nearby variable rates do not produce a fictional fixed refresh rate', () => {
  const c = clock();
  c.display(120);
  for (let i=0; i<900; ++i) c.frame(1000/(i%2 ? 165 : 144));
  c.display(144);
  assert.deepEqual(c.rates,[120,0,144]);
});

test('repeated long gaps clear a stale rate while a single gap does not', () => {
  const c = clock();
  c.display(144);
  c.frame(250);
  c.display(144);
  assert.deepEqual(c.rates,[144]);
  for (let i=0; i<120; ++i) c.frame(i%3 === 2 ? 118 : 1000/60);
  c.display(60);
  assert.deepEqual(c.rates,[144,0,60]);
});
