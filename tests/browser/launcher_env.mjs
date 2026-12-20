import assert from 'node:assert/strict';
import {test} from 'node:test';

test('a late launch script and blocked storage still allow first-run setup', async t => {
  // Exercise the real default environment. Most controller tests inject one.
  const replace = (name, descriptor) => {
    const original = Object.getOwnPropertyDescriptor(globalThis, name);
    t.after(() => {
      if (original) Object.defineProperty(globalThis, name, original);
      else Reflect.deleteProperty(globalThis, name);
    });
    Object.defineProperty(globalThis, name, {configurable: true, ...descriptor});
  };
  let reads = 0;
  const blocked = () => {
    reads++;
    throw new DOMException('Storage unavailable', 'SecurityError');
  };
  replace('localStorage', {get: blocked});
  replace('sessionStorage', {get: blocked});
  replace('location', {value: {hash: '#home'}});
  replace('matchMedia', {value(query) {
    assert.equal(this, globalThis);
    return {matches: query === '(prefers-color-scheme: light)'};
  }});

  const {firstVisit} = await import('../../src/web/launcher/src/lib/setup.ts');
  const {LauncherSettings} = await import('../../src/web/launcher/src/lib/settings.ts');
  assert.equal(reads, 0);
  replace('GameLaunch', {value: {scope: 'later:', settings: () => ({name: ''})}});
  assert.equal(firstVisit(), true);
  assert.equal(reads, 2);
  const settings = new LauncherSettings();
  assert.equal(settings.key, 'later:preferences');
  assert.match(settings.problem, /Saved settings are unavailable/);
  assert.equal(settings.theme('system'), 'light');
});
