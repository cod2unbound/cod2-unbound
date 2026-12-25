// Exercise the directory picker and two starts with one isolated browser profile.
import {checkGraphicsPrograms} from './check_graphics_programs.mjs';
import { parseArgs } from 'node:util';
import { resolve } from 'node:path';
import { setTimeout as sleep } from 'node:timers/promises';
import assert from 'node:assert/strict';

const {values} = parseArgs({options: {
  site: {type: 'string'}, port: {type: 'string'}, install: {type: 'string'},
  renderer: {type: 'string', default: 'dx7'},
  'large-cod2x-profile': {type: 'boolean', default: false},
  'profile-contention': {type: 'boolean', default: false},
  'use-test-profile': {type: 'boolean', default: false},
}});
const site = new URL(values.site);
assert(['localhost', '127.0.0.1', '[::1]'].includes(site.hostname));
assert(['dx7', 'dx9'].includes(values.renderer));
const install = resolve(values.install);
const debug = new URL('http://127.0.0.1');
debug.port = values.port;
const version = await (await fetch(new URL('/json/version', debug))).json();
const socket = new WebSocket(version.webSocketDebuggerUrl);
await new Promise((ok, fail) => { socket.onopen = ok; socket.onerror = fail; });
const pending = new Map();
let next = 0, sessionId, contextId, targetId, failure, activeRenderer;
let graphicsSession;
const workerSessions = new Set();
const probeResolve = `(() => {
  if (typeof WebGL2RenderingContext === 'undefined') return;
  const surface = typeof document === 'undefined' ? OffscreenCanvas.prototype : HTMLCanvasElement.prototype;
  const getContext = surface.getContext;
  surface.getContext = function (...args) {
    const gl = getContext.apply(this, args);
    if (args[0] === 'webgl2' && gl) {
      globalThis.settingsGL = gl;
      globalThis.settingsContextCreated('');
    }
    return gl;
  };
  const prototype = WebGL2RenderingContext.prototype;
  const original = prototype.blitFramebuffer;
  prototype.blitFramebuffer = function (...args) {
    if (globalThis.settingsResolve) return original.apply(this, args);
    this.getError();
    original.apply(this, args);
    globalThis.settingsResolve = {error:this.getError()};
  };
})()`;
socket.onmessage = ({data}) => {
  const m = JSON.parse(data);
  if (m.id) {
    pending.get(m.id)?.(m);
    pending.delete(m.id);
  } else if (m.method === 'Target.attachedToTarget' && m.sessionId === sessionId &&
             m.params.targetInfo.type === 'worker') {
    const worker = m.params.sessionId;
    workerSessions.add(worker);
    call('Runtime.enable', {}, worker)
      .then(() => call('Runtime.addBinding', {name:'settingsContextCreated'}, worker))
      .then(() => call('Runtime.evaluate', {expression:probeResolve}, worker))
      .then(() => call('Runtime.runIfWaitingForDebugger', {}, worker))
      .catch(error => { if (workerSessions.has(worker)) failure = error; });
  } else if (m.method === 'Target.detachedFromTarget') {
    workerSessions.delete(m.params.sessionId);
  } else if (m.method === 'Runtime.bindingCalled' && m.params.name === 'settingsContextCreated' &&
             (m.sessionId === sessionId || workerSessions.has(m.sessionId))) {
    graphicsSession = m.sessionId;
  } else if (m.sessionId === sessionId) {
    if (m.method === 'Runtime.exceptionThrown') failure = Error('Game raised a browser exception');
    if (m.method === 'Runtime.consoleAPICalled') {
      const match = String(m.params.args[0]?.value).match(/Using Direct3D (7|9) code path/);
      if (match) activeRenderer = 'dx' + match[1];
    }
  }
};
function call(method, params = {}, session = sessionId) {
  const id = ++next;
  return new Promise((ok, fail) => {
    const timer = setTimeout(() => { pending.delete(id); fail(Error(method + ' timed out')); }, 90000);
    pending.set(id, m => { clearTimeout(timer); m.error ? fail(Error(m.error.message)) : ok(m.result); });
    socket.send(JSON.stringify({id, method, params, sessionId: session ?? undefined}));
  });
}
async function evaluate(expression, userGesture = false, session = sessionId) {
  const reply = await call('Runtime.evaluate', {expression, awaitPromise: true, returnByValue: true, userGesture}, session);
  if (reply.exceptionDetails) throw Error(reply.exceptionDetails.exception?.description ?? 'Evaluation failed');
  return reply.result.value;
}
async function until(description, predicate) {
  const end = Date.now() + 180000;
  do {
    if (failure) throw failure;
    if (await predicate()) return;
    await sleep(100);
  } while (Date.now() < end);
  throw Error('Timed out waiting for ' + description);
}
const profileSettings = new Map();
if (values['large-cod2x-profile']) {
  for (let i = 0; i < 1350; ++i) profileSettings.set('qa_profile_' + i, String(7000 + i));
}
async function checkArchivedSettings(file, expected = profileSettings) {
  if (!profileSettings.size) return;
  // Read only the generated QA variables. Other archived settings can be private.
  const entries = await evaluate(`Module.FS.readFile(settingsHome + '/main/' + ${JSON.stringify(file)},
    {encoding:'utf8'}).split('\\n').flatMap(line => {
      const match = /^seta (qa_profile_[0-9]+) "([0-9]+)"$/.exec(line.trimEnd());
      return match ? [[match[1], match[2]]] : [];
    })`);
  assert.equal(entries.length, expected.size);
  assert.deepEqual(new Map(entries), expected);
}
let ownerTab, checkInterruptedSave;
const pendingConfig = 'players/default/config_mp.cfg.tmp.cod2-AbCdEf';
async function createGameTab() {
  ({targetId} = await call('Target.createTarget', {url:'about:blank', browserContextId: contextId}, null));
  ({sessionId} = await call('Target.attachToTarget', {targetId, flatten:true}, null));
  await call('Runtime.enable');
  await call('Page.enable');
  await call('Runtime.addBinding', {name:'settingsContextCreated'});
  await call('Page.addScriptToEvaluateOnNewDocument', {source:probeResolve});
  await call('Target.setAutoAttach', {autoAttach:true, waitForDebuggerOnStart:true, flatten:true,
    filter:[{type:'worker'}, {exclude:true}]});
  await call('Emulation.setDeviceMetricsOverride', {width:1280, height:720, deviceScaleFactor:2, mobile:false});
}
try {
  if (!values['use-test-profile']) {
    ({browserContextId: contextId} = await call('Target.createBrowserContext', {disposeOnDetach: true}));
  }
  await createGameTab();
  for (const first of [true, false]) {
    const testConfig = first ? [
      'seta r_mode 1024x768', 'seta r_rendererPreference ' + values.renderer,
      'seta r_aaSamples 4', 'seta r_fullscreen 1', 'seta r_picmip_manual 1', 'seta r_picmip 2', 'seta r_gamma 1.5',
      'set r_zFeather 0', // Ordinary set must retain the renderer's archive flag.
      ...Array.from(profileSettings, ([name, value]) => 'seta ' + name + ' ' + value),
      'writeconfig players/default/config_mp.cfg',
      ...(profileSettings.size ? ['wait 8', 'set com_writeConfig 0', 'wait 8',
        'seta qa_profile_0 9999', 'wait 8', 'writeconfig manualprobe.cfg'] : []),
    ] : ['writeconfig settingsprobe.cfg', 'wait 180', 'seta r_mode 1280x720', 'seta r_aaSamples 1', 'vid_restart'];
    if (!first && values['profile-contention']) {
      testConfig.unshift('seta snd_volume 0.375');
      checkInterruptedSave = await evaluate('!!Module._cod2_mount_opfs');
      if (checkInterruptedSave) {
        await evaluate(`Module.FS.writeFile(settingsHome + '/main/${pendingConfig}', 'unfinished')`);
      }
      ownerTab = targetId;
      await createGameTab();
    }
    graphicsSession = undefined;
    await call('Page.navigate', {url:site.href});
    await until('folder selection', () => evaluate("document.querySelector('#pickBtn')?.disabled===false"));
    await evaluate(`{ const launchEngine = Module.callMain; Module.callMain = args => {
      const gamePath = name => args[args.indexOf(name) + 1];
      window.settingsHome = gamePath('fs_homepath');
      window.hasSettingsFile = name => {
        try { Module.FS.stat(settingsHome + '/main/' + name); return true; }
        catch (error) { if (error.name === 'ErrnoError') return false; throw error; }
      };
      Module.FS.writeFile(gamePath('fs_basepath') + '/main/settingstest.cfg', ${JSON.stringify(testConfig.join('\n') + '\n')});
      return launchEngine([...args, '+exec', 'settingstest.cfg']);
    }; }`);
    const {root} = await call('DOM.getDocument');
    const {nodeId} = await call('DOM.querySelector', {nodeId:root.nodeId, selector:'#folderInput'});
    await call('DOM.setFileInputFiles', {nodeId, files:[install]});
    if (ownerTab) {
      await until('shared profile ownership', () => evaluate(`navigator.locks.query().then(({held, pending}) =>
        held.some(lock => lock.name === 'cod2-player-home') &&
        pending.some(lock => lock.name === 'cod2-player-home'))`));
      assert.equal(await evaluate('typeof settingsHome'), 'undefined');
      if (checkInterruptedSave) {
        assert(await evaluate(`(async () => {
          let dir = await navigator.storage.getDirectory();
          for (const part of ['home','main','players','default']) dir = await dir.getDirectoryHandle(part);
          const file = await dir.getFileHandle('${pendingConfig.split('/').at(-1)}');
          return await (await file.getFile()).text() === 'unfinished';
        })()`));
      }
      await call('Target.closeTarget', {targetId:ownerTab}, null);
      ownerTab = undefined;
    }
    await until('renderer context', () => graphicsSession !== undefined);
    const dimensions = () => evaluate('[settingsGL.drawingBufferWidth, settingsGL.drawingBufferHeight]', false, graphicsSession);
    const samples = () => evaluate('settingsGL.getParameter(settingsGL.SAMPLES)', false, graphicsSession);
    if (first) {
      await until('profile flush', () => evaluate(`new Promise(resolve => {
        if (!window.hasSettingsFile?.('players/default/config_mp.cfg')) return resolve(false);
        const filename = settingsHome + '/main/players/default/config_mp.cfg';
        if (Module._cod2_mount_opfs) {
          return resolve(Module.FS.readFile(filename, {encoding:'utf8'}).includes('seta r_mode "1024x768"'));
        }
        const request = indexedDB.open(settingsHome);
        request.onsuccess = () => {
          const db = request.result;
          const file = db.transaction('FILE_DATA').objectStore('FILE_DATA').get(filename);
          file.onsuccess = () => {
            db.close();
            resolve(new TextDecoder().decode(file.result?.contents).includes('seta r_mode "1024x768"'));
          };
        };
      })`));
      if (profileSettings.size) {
        await until('explicit save with autosave disabled', () => evaluate("window.hasSettingsFile?.('manualprobe.cfg')"));
        const manualSettings = new Map(profileSettings);
        manualSettings.set('qa_profile_0', '9999');
        await checkArchivedSettings('manualprobe.cfg', manualSettings);
      }
      await checkArchivedSettings('players/default/config_mp.cfg');
      assert.deepEqual(await dimensions(), [2560,1440]);
    } else {
      await until('profile config', () => evaluate("window.hasSettingsFile?.('settingsprobe.cfg')"));
      if (checkInterruptedSave) assert.equal(await evaluate(`hasSettingsFile('${pendingConfig}')`), false);
      await checkArchivedSettings('settingsprobe.cfg');
      assert.deepEqual(await dimensions(), [1024,768]);
      assert.deepEqual(await evaluate('[canvas.clientWidth, canvas.clientHeight]'), [960,720]);
      assert.equal(activeRenderer, values.renderer);
      await until('first multisample resolve', () => evaluate('!!globalThis.settingsResolve', false, graphicsSession));
      assert.equal(await evaluate('settingsResolve.error', false, graphicsSession), 0);
      assert.equal(await samples(), 4);
      await checkGraphicsPrograms(evaluate);
      assert(await evaluate(`Module.FS.readFile(settingsHome + '/main/settingsprobe.cfg',{encoding:'utf8'}).includes('seta r_picmip "2"')`));
      assert(await evaluate(`Module.FS.readFile(settingsHome + '/main/settingsprobe.cfg',{encoding:'utf8'}).includes('seta r_zFeather "0"')`));
      if (values['profile-contention']) {
        assert(await evaluate(`Module.FS.readFile(settingsHome + '/main/settingsprobe.cfg',{encoding:'utf8'}).includes('seta snd_volume "0.375"')`));
        console.log('Second tab acquired the shared profile after the first closed and saved its own volume setting.');
      }
      assert((await evaluate('canvas.style.filter')).includes('displayGamma'));
      assert(await evaluate("document.querySelector('#enterFullscreen').hidden"));
      for (const type of ['keyDown', 'keyUp'])
        await call('Input.dispatchKeyEvent', {type, key:'j', code:'KeyJ', windowsVirtualKeyCode:74});
      await until('browser fullscreen', () => evaluate('!!document.fullscreenElement'));
      await evaluate('document.exitFullscreen()');
      await until('video restart', async () => (await dimensions()).join('x') === '1280x720');
      assert.equal(await samples(), 0);
      for (const [width, height, deviceScaleFactor] of [[900, 1200, 1.5], [1440, 800, 1]]) {
        await call('Emulation.setDeviceMetricsOverride', {width, height, deviceScaleFactor, mobile:false});
        await until('display metrics change', () => evaluate(
          `innerWidth === ${width} && innerHeight === ${height} && devicePixelRatio === ${deviceScaleFactor}`));
        assert.deepEqual(await dimensions(), [1280,720]);
        const scale = Math.min(width / 1280, height / 720);
        assert.deepEqual(await evaluate('[canvas.clientWidth, canvas.clientHeight]'),
          [Math.round(1280 * scale), Math.round(720 * scale)]);
      }
    }
  }
  if (profileSettings.size) console.log('Verified all 1350 archived settings before and after the game restarted.');
  console.log('Passed native high-DPI resolution, profile reload, renderer, textures, brightness, aspect ratio and video restart.');
} finally {
  if (contextId) await call('Target.disposeBrowserContext', {browserContextId:contextId}, null).catch(() => {});
  else {
    for (const id of [ownerTab, targetId].filter(Boolean)) {
      await call('Target.closeTarget', {targetId:id}, null).catch(() => {});
    }
  }
  socket.close();
}
