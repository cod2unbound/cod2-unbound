// Exercise the page-side sizing code used by R_GetBrowserRenderSize for Native.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const source = readFileSync(new URL('../../src/web/seams/r_init/01.inc', import.meta.url), 'utf8');
const code = source.match(/MAIN_THREAD_EM_ASM\(\{([\s\S]+?)\}, width, height/)[1];

function nativeSize({fullscreen = true, enabled = true, granted = false, touchViewport = false,
    screen = {width:3008, height:1692}, scale = 2} = {}) {
  const size = new Int32Array(2), Module = {touchViewport};
  runInNewContext(code, {
    window:{innerWidth:1280, innerHeight:748, devicePixelRatio:scale, screen},
    document:{fullscreenEnabled:enabled, fullscreenElement:granted ? {} : null},
    HEAP32:size, Module, $0:0, $1:4, $2:Number(fullscreen),
  });
  // Only the screen's own word is handed to the page, which checks it once full screen is real.
  assert.deepEqual([Module.toldWidth, Module.toldHeight], fullscreen && !touchViewport && enabled && !granted && screen?.width && screen.height ? [...size] : [0, 0]);
  return [...size];
}

test('Native targets the full display before the browser grants fullscreen', () => {
  assert.deepEqual(nativeSize(), [6016,3384]);
  assert.deepEqual(nativeSize({screen:{width:1536,height:864},scale:1.25}), [1920,1080]);
});

test('a touch game follows the tab even while fullscreen is pending', () => {
  // A phone can keep reporting an upright screen after the page turns sideways.
  const options = {touchViewport:true, screen:{width:440,height:956}, scale:3};
  assert.deepEqual(nativeSize(options), [3840,2244]);
  assert.deepEqual(nativeSize({...options,granted:true}), [3840,2244]);
});

test('Native uses the viewport in a tab, without usable screen metrics, or once fullscreen', () => {
  for (const options of [{fullscreen:false}, {enabled:false}, {screen:null},
    {screen:{width:1920,height:0}}, {screen:{width:0,height:1080}}, {granted:true}])
    assert.deepEqual(nativeSize(options), [2560,1496]);
});

const largestCode = source.match(/largest = EM_ASM_INT\(\{([\s\S]+?)\n    \}\);/)[1];

function largest(limits, {started = false, offscreen = true} = {}) {
  let lost = 0;
  const names = {MAX_TEXTURE_SIZE:1, MAX_RENDERBUFFER_SIZE:2, MAX_VIEWPORT_DIMS:3};
  const gl = {...names, getParameter:name => [0, limits.texture, limits.buffer, new Int32Array(limits.viewport)][name],
    getExtension:() => ({loseContext:() => { lost++; }})};
  const scope = {GLctx:started ? gl : undefined, Math};
  if (offscreen) scope.OffscreenCanvas = class { getContext(kind) { return kind === 'webgl2' && offscreen !== 'none' ? gl : null; } };
  return [runInNewContext('(() => {' + largestCode + '})()', scope), lost];
}

test('the largest picture is the least of WebGL’s limits, and the context made to ask is given back', () => {
  const limits = {texture:16384, buffer:8192, viewport:[16384,16384]};
  assert.deepEqual(largest(limits), [8192, 1]);
  assert.deepEqual(largest(limits, {started:true}), [8192, 0]);
  assert.deepEqual(largest({...limits, viewport:[16384,4096]}), [4096, 1]);
  assert.deepEqual(largest({...limits, texture:2048}), [2048, 1]);
  // Nothing to ask: the size stays as it is.
  assert.deepEqual(largest(limits, {offscreen:false}), [0, 0]);
  assert.deepEqual(largest(limits, {offscreen:'none'}), [0, 0]);
});

test('the browser brightness table gives the same 8-bit levels for engines that truncate or round', () => {
  const seam = readFileSync(new URL('../../src/web/seams/r_init/04.inc', import.meta.url), 'utf8');
  const body = seam.match(/MAIN_THREAD_EM_ASM\(\{([\s\S]+?)\}, gammaRamp,/)[1];
  const heap = new Uint16Array(260), tables = [];
  const channels = [0, 1, 2].map(i => ({
    setAttribute(name, text) {
      assert.equal(name, 'tableValues');
      tables[i] = text;
    },
  }));
  const style = {removeProperty(name) { delete this[name]; }};
  const context = {
    HEAPU16:heap, Module:{canvas:{style}}, $0:8, $1:0,
    document:{querySelectorAll(selector) {
      assert.equal(selector, '#displayGamma feComponentTransfer > *');
      return channels;
    }},
  };
  // Exercise all 16-bit values in batches of one display ramp, including
  // either side of every half step. Use a nonzero heap offset.
  for (let lo = 0; lo < 65536; lo += 256) {
    for (let i = 0; i < 256; i++) heap[i + 4] = lo + i;
    runInNewContext(`(() => {${body}})()`, context);
    assert.equal(style.filter, 'url(#displayGamma)');
    assert.deepEqual(tables, Array(3).fill(tables[0]));
    const values = tables[0].split(' ').map(Number);
    assert.equal(values.length, 256);
    for (const [i, value] of values.entries()) {
      const expected = Math.floor((lo + i + 128) / 257);
      const scaled = Math.fround(value) * 255;
      assert.ok(value >= 0 && value <= 1);
      assert.equal(Math.floor(scaled), expected);
      assert.equal(Math.round(scaled), expected);
    }
  }
  runInNewContext(`(() => {${body}})()`, {...context, $1:1});
  assert.equal(style.filter, undefined);
});
