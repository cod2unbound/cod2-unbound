// Exercise the directory picker and two starts with one isolated browser profile.
import { parseArgs } from 'node:util';
import { resolve } from 'node:path';
import { setTimeout as sleep } from 'node:timers/promises';
import assert from 'node:assert/strict';

const {values} = parseArgs({options: {
  site: {type: 'string'}, port: {type: 'string'}, install: {type: 'string'},
  renderer: {type: 'string', default: 'dx7'},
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
let next = 0, sessionId, contextId, failure, activeRenderer;
socket.onmessage = ({data}) => {
  const m = JSON.parse(data);
  if (m.id) {
    pending.get(m.id)?.(m);
    pending.delete(m.id);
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
async function evaluate(expression, userGesture = false) {
  const reply = await call('Runtime.evaluate', {expression, awaitPromise: true, returnByValue: true, userGesture});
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
try {
  ({browserContextId: contextId} = await call('Target.createBrowserContext', {disposeOnDetach: true}));
  const {targetId} = await call('Target.createTarget', {url:'about:blank', browserContextId: contextId});
  ({sessionId} = await call('Target.attachToTarget', {targetId, flatten:true}));
  await call('Runtime.enable');
  await call('Page.enable');
  await call('Page.addScriptToEvaluateOnNewDocument', {source: `
    const originalBlit = WebGL2RenderingContext.prototype.blitFramebuffer;
    WebGL2RenderingContext.prototype.blitFramebuffer = function (...args) {
      if (window.resolveError !== undefined) return originalBlit.apply(this, args);
      this.getError();
      originalBlit.apply(this, args);
      window.resolveError = this.getError();
    };`});
  await call('Emulation.setDeviceMetricsOverride', {width:1280, height:720, deviceScaleFactor:2, mobile:false});
  for (const first of [true, false]) {
    const testConfig = first ? [
      'seta r_mode 1024x768', 'seta r_rendererPreference ' + values.renderer,
      'seta r_aaSamples 4', 'seta r_fullscreen 1', 'seta r_picmip_manual 1', 'seta r_picmip 2', 'seta r_gamma 1.5',
      'writeconfig players/default/config_mp.cfg',
    ] : ['writeconfig settingsprobe.cfg', 'wait 180', 'seta r_mode 1280x720', 'seta r_aaSamples 1', 'vid_restart'];
    await call('Page.navigate', {url:site.href});
    await until('folder selection', () => evaluate("document.querySelector('#pickBtn')?.disabled===false"));
    await evaluate(`{ const launchEngine = Module.callMain; Module.callMain = args => {
      Module.FS.writeFile('/cod2/main/settingstest.cfg', ${JSON.stringify(testConfig.join('\n') + '\n')});
      return launchEngine([...args, '+exec', 'settingstest.cfg']);
    }; }`);
    const {root} = await call('DOM.getDocument');
    const {nodeId} = await call('DOM.querySelector', {nodeId:root.nodeId, selector:'#folderInput'});
    await call('DOM.setFileInputFiles', {nodeId, files:[install]});
    if (first) {
      await until('profile flush', () => evaluate(`new Promise(resolve => {
        if (!Module.FS.analyzePath('/cod2home/main/players/default/config_mp.cfg').exists) return resolve(false);
        const request = indexedDB.open('/cod2home');
        request.onsuccess = () => {
          const db = request.result;
          const file = db.transaction('FILE_DATA').objectStore('FILE_DATA').get('/cod2home/main/players/default/config_mp.cfg');
          file.onsuccess = () => {
            db.close();
            resolve(new TextDecoder().decode(file.result?.contents).includes('seta r_mode "1024x768"'));
          };
        };
      })`));
      assert.deepEqual(await evaluate('[canvas.width,canvas.height]'), [2560,1440]);
    } else {
      await until('profile config', () => evaluate("Module.FS.analyzePath('/cod2home/main/settingsprobe.cfg').exists"));
      assert.deepEqual(await evaluate('[canvas.width,canvas.height,canvas.clientWidth,canvas.clientHeight]'), [1024,768,960,720]);
      assert.equal(activeRenderer, values.renderer);
      await until('first multisample resolve', () => evaluate('window.resolveError !== undefined'));
      assert.equal(await evaluate('window.resolveError'), 0);
      assert.equal(await evaluate("canvas.getContext('webgl2').getParameter(WebGL2RenderingContext.SAMPLES)"), 4);
      const programs = await evaluate("document.querySelector('#gpuPrograms').textContent");
      assert(programs.includes('surface linked') && programs.includes('sky linked'));
      assert(await evaluate(`Module.FS.readFile('/cod2home/main/settingsprobe.cfg',{encoding:'utf8'}).includes('seta r_picmip "2"')`));
      assert((await evaluate('canvas.style.filter')).includes('displayGamma'));
      assert(await evaluate("!document.querySelector('#enterFullscreen').hidden"));
      await evaluate("document.querySelector('#enterFullscreen').click()", true);
      await until('browser fullscreen', () => evaluate('!!document.fullscreenElement'));
      await evaluate('document.exitFullscreen()');
      await until('video restart', () => evaluate('canvas.width===1280 && canvas.height===720'));
      assert.equal(await evaluate("canvas.getContext('webgl2').getParameter(WebGL2RenderingContext.SAMPLES)"), 0);
    }
  }
  console.log('Passed native high-DPI resolution, profile reload, renderer, textures, brightness, aspect ratio and video restart.');
} finally {
  if (contextId) await call('Target.disposeBrowserContext', {browserContextId:contextId}, null).catch(() => {});
  socket.close();
}
