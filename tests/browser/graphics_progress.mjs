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
  notify('surface', true, 14);
  notify('surface', true, 14);
  assert.equal(elements.gpuProgress.max, 14);
  assert.equal(elements.gpuProgress.value, 1);
  assert.equal(elements.gpuStatus.textContent, '1/14 linked · surface');
  for (const name of ['sky', 'eye-offset effects', 'Gaussian filter', 'glow setup', 'bloom',
                      'sky bleed', 'scene depth', 'soft particles', 'debug normals', 'shadow caster',
                      'shadow receiver', 'shadow blur']) notify(name, true, 14);
  notify('shadow display', false, 14);
  assert.equal(elements.gpuProgress.value, 13);
  assert.match(elements.gpuStatus.textContent, /shadow display failed/);
  await assert.rejects(checkGraphicsPrograms(evaluate));
  notify('shadow display', true, 14);
  await checkGraphicsPrograms(evaluate);
});
