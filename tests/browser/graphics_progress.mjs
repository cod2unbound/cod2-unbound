import {test} from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {runInNewContext} from 'node:vm';
import {checkGraphicsPrograms} from '../../tools/web/check_graphics_programs.mjs';

test('loading reports the renderer total, including retries and failures', async () => {
  const html = readFileSync(new URL('../../src/web/shell.html', import.meta.url), 'utf8');
  const start = html.indexOf('const gpuResults =');
  const end = html.indexOf('\n    }', html.indexOf('function gpuProgramResult', start));
  assert(start > 0 && end > start);
  const elements = {gpuStatus:{}, gpuProgress:{max:1}};
  const scope = {document:{getElementById:id => elements[id]}};
  const notify = runInNewContext(html.slice(start, end+6)+'\ngpuProgramResult', scope);
  const evaluate = expression => runInNewContext(expression, scope);
  notify('surface', true, 16);
  notify('surface', true, 16);
  assert.equal(elements.gpuProgress.max, 16);
  assert.equal(elements.gpuProgress.value, 1);
  assert.equal(elements.gpuStatus.textContent, '1/16 linked · surface');
  for (const name of ['sky', 'eye-offset effects', 'Gaussian filter', 'glow setup', 'bloom',
                      'sky bleed', 'scene depth', 'soft particles', 'debug normals', 'shadow caster',
                      'shadow receiver', 'shadow blur', 'alpha clear', 'point light']) notify(name, true, 16);
  notify('shadow display', false, 16);
  assert.equal(elements.gpuProgress.value, 15);
  assert.match(elements.gpuStatus.textContent, /shadow display failed/);
  await assert.rejects(checkGraphicsPrograms(evaluate));
  notify('shadow display', true, 16);
  await checkGraphicsPrograms(evaluate);
});
