// The renderer reports each shared program once it links. Check names as
// well as totals so a duplicate, a failure or a missing shadow pass is visible.
import assert from 'node:assert/strict';

export async function checkGraphicsPrograms(evaluate) {
  const names = [
    'surface', 'sky', 'eye-offset effects', 'Gaussian filter', 'glow setup',
    'bloom', 'sky bleed', 'scene depth', 'soft particles', 'debug normals',
    'shadow caster', 'shadow receiver', 'shadow blur', 'shadow display', 'alpha clear', 'point light', 'opaque lightmap',
    'flag', 'shell shock', 'point light on a flag', 'snow', 'objective', 'water', 'DX7 water',
  ];
  const [linked, total, status] = await evaluate(`(() => {
    const progress = document.getElementById('gpuProgress');
    return [progress.value, progress.max, document.getElementById('gpuStatus').textContent];
  })()`);
  assert.equal(total, names.length, 'Graphics program progress maximum');
  assert.equal(linked, total, 'Graphics programs linked');
  const [count, list] = status.split(' · ');
  assert.equal(count, total + '/' + total + ' linked');
  assert.deepEqual(list.split(', ').sort(), names.sort());
  return status;
}
