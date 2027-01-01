import {test} from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {runInNewContext} from 'node:vm';
import {checkGraphicsPrograms} from '../../tools/web/check_graphics_programs.mjs';

const source = readFileSync(new URL('../../src/web/game_start.js', import.meta.url), 'utf8') + '\nGameStart';

test('loading reports the renderer total, including retries and failures', async () => {
  const elements = {gpuStatus:{}, gpuProgress:{max:1}};
  const scope = {document:{getElementById:id => elements[id]}};
  const {graphicsProgress} = runInNewContext(source, scope);
  const {gpuProgramResult:notify} = graphicsProgress({progress:elements.gpuProgress, status:elements.gpuStatus, advance() {}});
  const evaluate = expression => runInNewContext(expression, scope);
  notify('surface', true, 24);
  notify('surface', true, 24);
  assert.equal(elements.gpuProgress.max, 24);
  assert.equal(elements.gpuProgress.value, 1);
  assert.equal(elements.gpuStatus.textContent, '1/24 linked · surface');
  for (const name of ['sky', 'eye-offset effects', 'Gaussian filter', 'glow setup', 'bloom',
                      'sky bleed', 'scene depth', 'soft particles', 'debug normals', 'shadow caster',
                      'shadow receiver', 'shadow blur', 'alpha clear', 'point light', 'opaque lightmap',
                      'flag', 'shell shock', 'point light on a flag', 'snow', 'objective', 'water', 'DX7 water']) notify(name, true, 24);
  notify('shadow display', false, 24);
  assert.equal(elements.gpuProgress.value, 23);
  assert.match(elements.gpuStatus.textContent, /shadow display failed/);
  await assert.rejects(checkGraphicsPrograms(evaluate));
  notify('shadow display', true, 24);
  await checkGraphicsPrograms(evaluate);
});

test('launcher joins keep graphics details hidden when the loading panel returns after a download', async () => {
  const html = readFileSync(new URL('../../src/web/shell.html', import.meta.url), 'utf8');
  const start = html.slice(html.indexOf('async function startGame()'), html.indexOf('async function afterRuntime()'));
  for (const launched of [true, false]) {
    const shaderLine = {hidden:true};
    const gpuPrograms = {hidden:true};
    const frames = [];
    const scope = {
      started:false, gameLaunch:launched ? {args:[], commit() {}} : null,
      requestAnimationFrame:cb => frames.push(cb),
      document:{getElementById:id => id === 'gpuPrograms' ? gpuPrograms : {}},
      canvas:{style:{}}, showLoading() {}, watchCanvasSize() {}, showBar() {}, setMsg() {},
      GameConfig:{pending:() => null}, opfsHome:null, hasActiveProfile:async () => true, placeCod2xFiles:async () => {}, watchDisplayRate() {},
      GAME_ARGS:[], FS:{chdir() {}}, FS_BASEPATH:'/cod2', transport:{},
      playerKeys:{load:async () => null}, Module:{callMain() {}},
    };
    const {graphicsProgress} = runInNewContext(source,scope);
    const game = graphicsProgress({shaderLine,fromHome:()=>!!scope.gameLaunch});
    game.startGame = runInNewContext(start+'\nstartGame',scope);
    const ready = game.startGame();
    while (frames.length) frames.shift()();
    await ready;
    game.shaderResult('surface', 'dx9', true);
    frames.shift()();
    assert.match(shaderLine.textContent, /1 loaded · 0 failed · surface/);
    assert.equal(shaderLine.hidden, launched);
    assert.equal(gpuPrograms.hidden, launched);
  }
});
