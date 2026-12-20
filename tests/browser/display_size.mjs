// Exercise the page-side sizing code used by R_GetBrowserRenderSize for Native.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const source = readFileSync(new URL('../../src/web/seams/r_init/01.inc', import.meta.url), 'utf8');
const code = source.match(/MAIN_THREAD_EM_ASM\(\{([\s\S]+?)\}, width, height/)[1];

function nativeSize({fullscreen = true, enabled = true, granted = false,
    screen = {width:3008, height:1692}, scale = 2} = {}) {
  const size = new Int32Array(2);
  runInNewContext(code, {
    window:{innerWidth:1280, innerHeight:748, devicePixelRatio:scale, screen},
    document:{fullscreenEnabled:enabled, fullscreenElement:granted ? {} : null},
    HEAP32:size, $0:0, $1:4, $2:Number(fullscreen),
  });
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
