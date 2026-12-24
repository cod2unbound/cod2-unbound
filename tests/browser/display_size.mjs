// Exercise the page-side sizing code used by R_GetBrowserRenderSize for Native.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const source = readFileSync(new URL('../../src/web/seams/r_init/01.inc', import.meta.url), 'utf8');
const code = source.match(/MAIN_THREAD_EM_ASM\(\{([\s\S]+?)\}, width, height/)[1];

function nativeSize({fullscreen = true, enabled = true, granted = false,
    screen = {width:3008, height:1692}, scale = 2} = {}) {
  const size = new Int32Array(2), Module = {};
  runInNewContext(code, {
    window:{innerWidth:1280, innerHeight:748, devicePixelRatio:scale, screen},
    document:{fullscreenEnabled:enabled, fullscreenElement:granted ? {} : null},
    HEAP32:size, Module, $0:0, $1:4, $2:Number(fullscreen),
  });
  // Only the screen's own word is handed to the page, which checks it once full screen is real.
  assert.deepEqual([Module.toldWidth, Module.toldHeight], fullscreen && enabled && !granted && screen?.width && screen.height ? [...size] : [0, 0]);
  return [...size];
}

test('Native targets the full display before the browser grants fullscreen', () => {
  assert.deepEqual(nativeSize(), [6016,3384]);
  assert.deepEqual(nativeSize({screen:{width:1536,height:864},scale:1.25}), [1920,1080]);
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
