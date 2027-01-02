// Click through the retail menu on a provisioned site using an isolated Chrome profile.
import {observeOutput} from './observe_audio.mjs';
import {checkGraphicsPrograms} from './check_graphics_programs.mjs';
import assert from 'node:assert/strict';
import {checkKeyStorage} from './check_key_storage.mjs';
import {createSocket} from 'node:dgram';
import {mkdtemp, readFile, rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {parseArgs} from 'node:util';
import {setTimeout as delay} from 'node:timers/promises';

const {values} = parseArgs({options: {
  'check-sound-restart': {type: 'boolean'},
  'check-recommended': {type: 'boolean'},
  'check-nested-menus': {type: 'boolean'},
  'check-dx9-shadows': {type: 'boolean'},
  'check-demo': {type: 'boolean'},
  'check-rehost': {type: 'boolean'},
  'check-host-failure': {type: 'boolean'},
  'check-background-host': {type: 'boolean'},
  'check-host-packets': {type: 'boolean'},
  'check-context-loss': {type: 'boolean'},
  'check-startup-recovery': {type: 'boolean'},
  'host-port': {type: 'string'},
  'check-loading-stages': {type: 'boolean'},
  'check-game-link': {type: 'boolean'},
  'check-quit-input': {type: 'boolean'},
  'check-key-storage': {type: 'boolean'},
  'check-bindings': {type: 'boolean'},
  'check-latin': {type: 'boolean'},
  'check-fullscreen': {type: 'boolean'},
  'check-wheel': {type: 'boolean'},
  'check-vote-previews': {type: 'boolean'},
  'check-pointer-lock': {type: 'boolean'},
  site: {type: 'string'}, port: {type: 'string'}, edition: {type: 'string', default: 'stock'},
}});
assert(!values['check-dx9-shadows'] || values['check-nested-menus'], 'DX9 Shadows check requires --check-nested-menus');
const checkFailure = values['check-host-failure'];
const checkHost = checkFailure || values['host-port'];
assert(!values['check-demo'] || values['host-port'], 'Recording requires --host-port');
assert(!values['check-rehost'] || values['host-port'], 'Rehosting requires --host-port');
assert(!checkFailure || !values['host-port'], 'Use separate runs for a working and a refused hosting relay');
assert(!values['check-recommended'] || !(checkHost || values['check-quit-input'] || values['check-game-link']),
       'Optimal System Settings changes the video mode. Run it separately from hosting and Quit checks.');
assert(!values['check-game-link'] || !checkHost, 'Game link check needs the Quit flow without hosting');
assert(!values['check-quit-input'] || !checkHost, 'Quit input check requires a run without hosting');
assert(!values['check-loading-stages'] || checkHost, 'Loading check requires a host check');
assert(!values['check-pointer-lock'] || values['host-port'], 'Pointer lock requires --host-port');
assert(!values['check-host-packets'] || values['host-port'], 'Packet timing requires --host-port');
assert(!values['check-background-host'] || values['host-port'], 'Background check requires --host-port');
assert(!values['check-latin'] || values['check-pointer-lock'], 'Latin check requires --check-pointer-lock');
assert(!values['check-fullscreen'] || values['check-pointer-lock'], 'Fullscreen check requires --check-pointer-lock');
assert(!values['check-vote-previews'] || values['check-pointer-lock'], 'Vote previews require --check-pointer-lock');
assert(!values['check-wheel'] || values['check-pointer-lock'], 'Wheel check requires --check-pointer-lock');
assert(['stock','cod2x'].includes(values.edition));
const cod2xVersion = process.env.COD2_CODX_147 === '1' ? '1.4.7.1-test.3' : '1.4.6.8';
const expectedVersion = values.edition === 'cod2x' ? cod2xVersion : '1.3';
const site = new URL(values.site);
if (values['check-sound-restart']) {
  assert(!checkHost && !Object.keys(values).some(key => key.startsWith('check-') && key !== 'check-sound-restart'),
         'Run the sound restart check alone with autoplay blocked and a fresh profile');
}
if (values['check-context-loss']) {
  assert(values['host-port'], 'Context loss requires --host-port');
  assert(!Object.keys(values).some(key => key.startsWith('check-') && key !== 'check-context-loss'),
         'Run the context loss check separately because it reloads the game');
}
if (values['check-background-host'] || values['check-context-loss']) site.searchParams.set('perf', '1');
assert(['127.0.0.1', 'localhost', '[::1]'].includes(site.hostname));
const debug = new URL('http://127.0.0.1');
debug.port = values.port;
const tab = await (await fetch(new URL('/json/new?about:blank', debug), {method:'PUT'})).json();
const socket = new WebSocket(tab.webSocketDebuggerUrl);
let sequence = 0, exception, reportedVersion;
const chatMessage = 'Browser chat &&1 check';
const expectedChat = values.edition === 'cod2x' ? 'Browser chat ^7&^7&^71 check' : chatMessage;
let receivedChat = false;
let serverDisconnected = false, translatedDisconnect = false;
let lastSnapshot, lastDelta;
// Both editions print these values even before applying recommended settings.
const mouseBindings = {MWHEELUP:'shortversion', MWHEELDOWN:'sys_gpu', MOUSE4:'sys_sysMB', MOUSE5:'sys_cpuGHz'};
const mouseCommands = [];
let recommended;
const pending = new Map();
const workers = new Set();
socket.onmessage = ({data}) => {
  const event = JSON.parse(data);
  if (event.method === 'Target.attachedToTarget') workers.add(event.params.sessionId);
  if (event.method === 'Target.detachedFromTarget') workers.delete(event.params.sessionId);
  if (event.method === 'Runtime.exceptionThrown')
    exception = Error(event.params.exceptionDetails.exception?.description || 'Browser exception');
  if (event.method === 'Runtime.consoleAPICalled') {
    const line = String(event.params.args[0]?.value);
    const match = line.match(/"shortversion" is: "([\d.]+)\^7"/);
    if (values['check-demo']) observeDemo(line);
    if (recommended) {
      const row = line.match(/configure_mp\.csv: using CPU configuration (\d+) GHz (\d+) MB/);
      if (row) recommended.row = [Number(row[1]), Number(row[2])];
      if (recommended.row && line.includes('Using Direct3D')) recommended.restarted = true;
      const setting = line.match(/"(sys_cpuGHz|sys_sysMB|fx_sort|ai_corpseCount|g_useGear|mss_khz)" is: "([^"^]+)/i);
      if (setting) recommended.readings.set(setting[1].toLowerCase(), Number(setting[2]));
    }
    if (values['check-background-host'] || values['check-context-loss'] || checkFailure) {
      const renderer = line.match(/Using Direct3D (7|9) code path/);
      if (renderer) console.log(renderer[0]);
      const snapshot = line.match(/^\s*snapshot:(\d+)\s+delta:(-?\d+)/);
      if (snapshot) {
        lastSnapshot = Number(snapshot[1]);
        lastDelta = Number(snapshot[2]);
      }
    }
    if (checkFailure && /Server Disconnected|EXE_SERVER_DISCONNECTED/i.test(line)) serverDisconnected = true;
    if (checkFailure && /Server Disconnected/i.test(line)) translatedDisconnect = true;
    if (match) reportedVersion = match[1];
    if (values['check-wheel']) {
      for (const [button, command] of Object.entries(mouseBindings))
        if (line.includes('"'+command+'" is:')) mouseCommands.push(button);
    }
    if (line.endsWith(': ^7' + expectedChat)) receivedChat = true;
  }
  pending.get(event.id)?.(event);
};
function call(method, params = {}, timeoutMs = 60000, sessionId) {
  if (exception) throw exception;
  const id = ++sequence;
  return new Promise((resolve, reject) => {
    const timeout = setTimeout(() => { pending.delete(id); reject(Error(method + ' timed out')); }, timeoutMs);
    pending.set(id, event => {
      clearTimeout(timeout);
      pending.delete(id);
      event.error ? reject(Error(event.error.message)) : resolve(event.result);
    });
    socket.send(JSON.stringify({id, method, params, sessionId}));
  });
}
async function evaluate(expression, timeoutMs) {
  const reply = await call('Runtime.evaluate', {expression, awaitPromise:true, returnByValue:true}, timeoutMs);
  if (reply.exceptionDetails) throw Error(reply.exceptionDetails.exception?.description);
  return reply.result.value;
}
async function capture(clip) {
  const {data} = await call('Page.captureScreenshot', clip ? {clip} : {});
  const width = clip?.width ?? 256, height = clip?.height ?? 128;
  return evaluate(`(async () => {
    const image = new Image();
    image.src = 'data:image/png;base64,${data}';
    await image.decode();
    const ctx = new OffscreenCanvas(${width},${height}).getContext('2d');
    ctx.drawImage(image,0,0,${width},${height});
    return Array.from(ctx.getImageData(0,0,${width},${height}).data);
  })()`);
}
function difference(a, b) {
  let total = 0;
  for (let i=0; i<a.length; ++i) if (i%4 !== 3) total += Math.abs(a[i]-b[i]);
  return total / (a.length * .75);
}
function click(x,y) {
  // Menu capture coordinates are measured on an 800 x 396 viewport.
  return clickPixel({x:x*1.6, y:y*1.6});
}
async function clickPixel(point) {
  await call('Input.dispatchMouseEvent', {type:'mouseMoved', ...point});
  await delay(80);
  for (const type of ['mousePressed','mouseReleased'])
    await call('Input.dispatchMouseEvent', {type, button:'left', clickCount:1, ...point});
  await delay(180);
}
async function key(key,code,vk,text) {
  const event={key,code,windowsVirtualKeyCode:vk};
  await call('Input.dispatchKeyEvent',{type:'keyDown',...event,text});
  await call('Input.dispatchKeyEvent',{type:'keyUp',...event});
}
// SDL registers on three targets. A hidden canvas alone can make a stale
// listener appear harmless, so check the registrations as well as dispatch.
async function checkInputListeners(active) {
  const reply = await call('Runtime.evaluate', {includeCommandLineAPI:true, returnByValue:true,
    expression:`(() => {
      const counts = {};
      for (const [target, names] of [
        [document.getElementById('canvas'), ['mousemove','mousedown','wheel']],
        [document, ['mouseup']],
        [window, ['keydown','keyup','keypress']]
      ]) {
        const listeners = getEventListeners(target);
        for (const name of names) counts[name] = listeners[name]?.length || 0;
      }
      // Voice capture also listens outside the canvas for a release after focus changes.
      const voice = getEventListeners(window);
      for (const name of ['mousedown','mouseup'])
        counts['window.'+name] = voice[name]?.length || 0;
      return counts;
    })()`});
  if (reply.exceptionDetails) throw Error(reply.exceptionDetails.exception?.description);
  const counts = reply.result.value;
  console.log(active ? 'Input listeners before Quit' : 'Input listeners after Quit', counts);
  for (const [name, count] of Object.entries(counts))
    assert.equal(count > 0, active, name+' listener count '+count);
}

async function verifyQuitInput() {
  await checkInputListeners(false);
  assert.equal(await evaluate('getComputedStyle(document.elementFromPoint(2, 2)).cursor'), 'auto',
               'Quit must restore the system pointer over the launcher');
  await evaluate(`(() => {
    window.testQuitEvents = {};
    for (const type of ['mousemove','mousedown','mouseup','wheel','keydown','keyup']) {
      window.addEventListener(type, event => {
        if (event.isTrusted) window.testQuitEvents[type] = true;
      }, {capture:true, once:true});
    }
  })()`);
  await click(15,15);
  for (let i=0; i<8; ++i) {
    await call('Input.dispatchMouseEvent', {type:'mouseMoved', x:200+i*12, y:300-i});
    await key('w','KeyW',87);
    await call('Input.dispatchMouseEvent', {type:'mouseWheel', x:200, y:300, deltaX:0, deltaY:-25});
    await delay(50);
  }
  await delay(500);
  assert.deepEqual(await evaluate('window.testQuitEvents'),
    {mousemove:true, mousedown:true, mouseup:true, wheel:true, keydown:true, keyup:true});
  assert(await evaluate("document.getElementById('msg').textContent === 'Game closed.' && document.getElementById('retry').getClientRects().length > 0"));
  console.log('Mouse, wheel and keyboard input arrived after Quit with the restart control still available');
}

// These panels leave the background shading in place when dismissed.
function panelTitle(frame) {
  // Upper title strip of the 256 x 128 capture, above the controls and logo.
  return frame.slice(10*256*4, 18*256*4);
}

async function verifyScreen(label, baseline, same, region = frame => frame, {attempts = 10, tolerance = .9} = {}) {
  let diff;
  for (let i=0; i<attempts; ++i) {
    const pixels = await capture();
    const brightness = pixels.reduce((sum,c,i) => sum+(i%4===3 ? 0 : c),0)/(pixels.length*.75);
    diff = difference(region(baseline),region(pixels));
    if (brightness>10 && (same ? diff<tolerance : diff>1)) return pixels;
    await delay(150);
  }
  throw Error(label + ' failed, mean pixel difference ' + diff.toFixed(2));
}
// The browser may rescale pixel deltas for the display. Count actions per
// delivered event, including small motions, direction changes and large jumps.
const wheelCases = [
  [100, 0, null], [0, 0, null],
  [0, -5, 'MWHEELUP'], [0, 5, 'MWHEELDOWN'],
  [0, -100, 'MWHEELUP'], [0, 100, 'MWHEELDOWN'],
  [0, -300, 'MWHEELUP'], [0, 250, 'MWHEELDOWN'],
];
async function sendWheel(deltaX, deltaY, point = {x:552, y:245}) {
  // A dropped event must not pass as ignored horizontal input.
  await evaluate(`(() => {
    window.testWheel = null;
    document.addEventListener('wheel', event => {
      if (event.isTrusted) window.testWheel = [event.deltaX, event.deltaY];
    }, {capture:true, once:true});
  })()`);
  await call('Input.dispatchMouseEvent', {type:'mouseWheel', ...point, deltaX, deltaY});
  await delay(350);
  const event = await evaluate('window.testWheel');
  assert(event, 'Browser did not deliver wheel event '+[deltaX,deltaY]);
  assert.deepEqual(event.map(Math.sign), [Math.sign(deltaX),Math.sign(deltaY)]);
}

// Only return the setting under test from the disposable browser profile.
async function savedSetting(select) {
  return evaluate(`(async () => {
    let dir = await navigator.storage.getDirectory();
    for (const part of ['home','main','players']) dir = await dir.getDirectoryHandle(part);
    const active = await (await (await dir.getFileHandle('active.txt')).getFile()).text();
    dir = await dir.getDirectoryHandle(active.trim());
    // A settings write can invalidate a File between getFile() and arrayBuffer().
    const handle = await dir.getFileHandle('config_mp.cfg');
    for (let attempt=0; ; ++attempt) {
      let bytes;
      try {
        bytes = await (await handle.getFile()).arrayBuffer();
      } catch (error) {
        if (error.name !== 'NotReadableError' || attempt >= 2) throw error;
        await new Promise(resolve => setTimeout(resolve, 50));
        continue;
      }
      return (${select})(new TextDecoder('windows-1252').decode(bytes));
    }
  })()`);
}

// Start at Options on a disposable profile. Yes changes saved settings and
// restarts the renderer, so this is the last action in its navigation run.
async function verifyRecommended(main) {
  const options = await capture();
  await click(482,265);
  await verifyScreen('Optimal System Settings',options,false,panelTitle);
  assert(await evaluate(`(() => {
    window.previousOutput = Module.SDL2?.audio?.scriptProcessorNode;
    return typeof window.previousOutput?.onaudioprocess === 'function';
  })()`), 'No SDL output before restarting');
  recommended = {readings:new Map()};
  await click(262,195); // Yes
  for (let i=0; i<300 && !recommended.restarted; ++i) {
    if (exception) throw exception;
    await delay(100);
  }
  assert(recommended.row, 'No configuration row selected after Yes');
  assert(recommended.restarted, 'No video restart after choosing the recommended settings');
  // A renderer message precedes UI initialization. Wait for the game to
  // draw its main menu and consume the console key before pasting text.
  // The preset can switch a widescreen canvas to 640x480 with side bars.
  // The seven labels keep their vertical spacing, but the glyphs shift
  // horizontally. Look for each line of light text and its dark gap.
  function menuLabelsVisible(frame) {
    for (let top = 49; top < 105; top += 8) {
      let text = 0, gap = 0;
      for (let y = top; y < top + 8; ++y) {
        for (let x = 144; x < 189; ++x) {
          const i = (y * 256 + x) * 4;
          if (Math.min(frame[i], frame[i+1], frame[i+2]) <= 112) continue;
          if (y < top + 2) ++gap;
          else ++text;
        }
      }
      if (text < 3 || text <= gap * 3) return false;
    }
    return true;
  }
  assert(menuLabelsVisible(main), 'Main menu labels missing before restart');
  let restarted;
  for (let attempt = 0; attempt < 60; ++attempt) {
    if (exception) throw exception;
    const frame = await capture();
    if (menuLabelsVisible(frame)) {
      restarted = frame;
      break;
    }
    await delay(150);
  }
  assert(restarted, 'Main menu labels missing after restart');
  const callbacks = await evaluate(`(() => {
    const old = window.previousOutput;
    delete window.previousOutput;
    const current = Module.SDL2?.audio?.scriptProcessorNode;
    return [old !== current, old.onaudioprocess === null, typeof current?.onaudioprocess];
  })()`);
  assert.deepEqual(callbacks,[true,true,'function'],'Old and new SDL output callbacks');
  await key('`','Backquote',192);
  await verifyScreen('Console after restart',restarted,false,frame => frame.slice(0,8*256*4));
  const settings = recommended.readings;
  for (const name of ['sys_cpughz','sys_sysmb','fx_sort','ai_corpsecount','g_usegear','mss_khz']) {
    await paste('/'+name);
    await delay(150);
    await key('Enter','Enter',13,'\r');
    for (let i=0; i<30 && !settings.has(name); ++i) {
      if (exception) throw exception;
      await delay(100);
    }
    assert(settings.has(name),'Missing readback for '+name);
  }
  await key('`','Backquote',192);
  const memory = settings.get('sys_sysmb');
  assert(memory > 0);
  const tier = memory + 8 >= 512 ? 512 : memory + 8 >= 256 ? 256 : 128;
  console.log('Optimal System Settings',recommended.row,Object.fromEntries(settings));
  assert.deepEqual(recommended.row,[2,tier]);
  assert.equal(settings.get('sys_cpughz'),0,'Keep the unavailable clock unset');
  assert.equal(settings.get('fx_sort'),1);
  assert.equal(settings.get('ai_corpsecount'),10);
  assert.equal(settings.get('g_usegear'),1);
  assert.equal(settings.get('mss_khz'),tier===512 ? 44 : tier===256 ? 22 : 11);
  console.log('Optimal System Settings selected the retail quality and memory rows after Yes');
}

async function verifyReloadBindings(wheel) {
  function savedKeys() {
    return savedSetting(cfg => cfg.split('\n').flatMap(line => {
      const match = /^bind (\S+) "[+]reload"$/i.exec(line.trim());
      return match ? [match[1].toUpperCase()] : [];
    }).sort());
  }
  async function assign(name, code, number, expected) {
    await click(345,153);
    await key(name,code,number);
    let actual;
    for (let attempt=0; attempt<30; ++attempt) {
      await delay(100);
      if (exception) throw exception;
      actual = await savedKeys();
      if (JSON.stringify(actual) === JSON.stringify(expected)) return;
    }
    assert.deepEqual(actual,expected,'Reload Weapon bindings after '+name);
  }
  assert.deepEqual(await savedKeys(),['R'],'Binding check requires a fresh retail profile');
  if (wheel) {
    for (const [x,y,name] of wheelCases) {
      await click(345,153);
      await sendWheel(x,y);
      if (!name) {
        assert.deepEqual(await savedKeys(), ['R']);
        await key('Escape','Escape',27);
      } else {
        for (let i=0; i<20 && !(await savedKeys()).includes(name); ++i) await delay(100);
        assert.deepEqual(await savedKeys(), [name,'R'], 'Wheel binding for '+[x,y]);
        await assign('Backspace','Backspace',8,[]);
        await assign('r','KeyR',82,['R']);
      }
    }
    console.log('Wheel binding directions and ignored horizontal and zero motion passed');
  }
  await assign('F7','F7',118,['F7','R']);
  await assign('Escape','Escape',27,['F7','R']);
  await assign('F9','F9',120,['F9']);
  await assign('Backspace','Backspace',8,[]);
  await assign('r','KeyR',82,['R']);
  console.log('Retail Shoot menu assigned, cancelled, replaced, cleared and restored Reload Weapon');
}
function menuRegion(left,top,width,height) {
  return frame => {
    const pixels = [];
    for (let row=top; row<top+height; ++row) {
      const start = (row*256+left)*4;
      pixels.push(...frame.slice(start,start+width*4));
    }
    return pixels;
  };
}

async function verifyJoinGameTypes() {
  // Read only the value after "Game Type". Moving the cursor outside the
  // control keeps the hovered label and tooltip out of the comparison.
  const value = menuRegion(118,9,47,4);
  const seen = [];
  for (let i=0; i<=6; ++i) {
    if (i) await click(355,35);
    await call('Input.dispatchMouseEvent',{type:'mouseMoved',x:62,y:410});
    await delay(250);
    const pixels = value(await capture());
    assert(pixels.some((c,j) => j%4 !== 3 && c>48), 'Empty Game Type value at step '+i);
    if (i===6) assert(difference(seen[0],pixels)<1, 'Game Type did not wrap to All');
    else assert(seen.every(other => difference(other,pixels)>1), 'Repeated Game Type value at step '+i);
    seen.push(pixels);
  }
  console.log('Six visible Game Type values cycled back to All');
}

const soundQuality = {x:478,y:176,width:200,height:18,scale:1};
async function soundLabel(clip) {
  await call('Input.dispatchMouseEvent',{type:'mouseMoved',x:62,y:410});
  await delay(250);
  const pixels = await capture(clip);
  let bright = 0;
  for (let i=0; i<pixels.length; i+=4)
    if (Math.min(pixels[i],pixels[i+1],pixels[i+2])>150) ++bright;
  assert(bright>20, 'Empty Sound option');
  return pixels;
}

async function verifySoundOptions() {
  // Cycle the pending quality without applying it. The software mixer has
  // just one provider, so its label must survive a click unchanged.
  const quality = soundQuality;
  const provider = {...quality,y:196};
  const seen = [await soundLabel(quality)];
  for (let i=1; i<=3; ++i) {
    await click(330,116);
    const next = await soundLabel(quality);
    if (i===3) assert(difference(next,seen[0])<.9, 'Sound Quality did not wrap');
    else assert(seen.every(other => difference(other,next)>1), 'Repeated Sound Quality');
    seen.push(next);
  }
  const first = await soundLabel(provider);
  await click(330,128);
  assert(difference(first,await soundLabel(provider))<.9, 'Sound Provider offered an unavailable choice');
  console.log('Three Sound Quality choices cycled and Sound Provider stayed on the software mixer');
}

async function verifySoundRestart() {
  const initial = await evaluate('window.takeLevels()');
  assert.equal(initial.state, 'suspended', 'Expected autoplay to be blocked');
  assert.equal(await evaluate('navigator.userActivation.hasBeenActive'), false);

  // The CoD2x menu has no idle music. Measure the button sound itself.
  async function openOptions(audible) {
    await evaluate('window.takeLevels()');
    await click(480,264);
    await delay(1100);
    const {state, rate, channels} = await evaluate('window.takeLevels()');
    assert.equal(state, 'running');
    assert.equal(channels?.length, 2, 'Expected stereo output');
    for (const {frames, nonzero, peak} of channels) {
      assert(frames >= rate / 2 && Number.isFinite(peak), 'Missing or invalid output samples');
      assert.equal(nonzero > 0, audible, 'Unexpected Options sound level');
    }
    console.log('Options', {audible, rate, channels});
    await click(483,227);
  }

  await openOptions(true);
  const original = await soundLabel(soundQuality);
  await click(291,105); // Minimum volume, left of the thumb’s travel
  await click(466,300); // Back
  await delay(700);
  await openOptions(false);
  await click(380,105); // Fresh profile volume

  for (const steps of [1, 2]) {
    for (let i=0; i<steps; ++i) await click(330,116);
    const pending = await soundLabel(soundQuality);
    if (steps === 1) assert(difference(pending,original)>1, 'Sound Quality did not change');
    else assert(difference(pending,original)<.9, 'Initial Sound Quality was not restored');
    await evaluate('window.beforeRestart = Module.SDL2.audio.scriptProcessorNode; true');
    await click(270,187); // Apply
    await click(403,162); // Yes
    let restarted = false;
    for (let i=0; i<60 && !restarted; ++i) {
      await delay(150);
      restarted = await evaluate(`(() => {
        const previous = window.beforeRestart;
        const current = Module.SDL2?.audio?.scriptProcessorNode;
        return previous !== current && previous.onaudioprocess === null &&
               typeof current?.onaudioprocess === 'function' && current.context.state === 'running';
      })()`);
    }
    assert(restarted, 'Sound restart did not replace the active callback');
    await evaluate('delete window.beforeRestart');
    await delay(1200);
    await openOptions(true);
    assert(difference(pending,await soundLabel(soundQuality))<.9, 'Applied Sound Quality did not survive restart');
  }
  console.log('Blocked autoplay, stereo output, mute and both Sound Quality restarts passed');
}

async function verifyShadowSwitch() {
  // The DX9 Shadows value sits between SLI and Dynamic Lights. Exclude
  // the label, the pointer, and the Apply button that appears on change.
  const value = menuRegion(104,68,9,3);
  const moveAway = async () => {
    await call('Input.dispatchMouseEvent',{type:'mouseMoved',x:62,y:410});
    await delay(250);
  };
  await moveAway();
  const first = await capture();
  await click(337,215);
  await moveAway();
  await verifyScreen('DX9 Shadows toggle',first,false,value);
  await click(337,215);
  await moveAway();
  await verifyScreen('DX9 Shadows restored',first,true,value);
  console.log('DX9 Shadows switched and returned to its original value before Apply');
}

async function verifyMapPreview() {
  // Exclude the selected row. Its highlight changes even when the picture is missing.
  const preview = menuRegion(153,36,46,34);
  await click(528,235);
  const first = await capture();
  await key('ArrowDown','ArrowDown',40);
  await verifyScreen('Next map preview',first,false,preview);
  await key('ArrowUp','ArrowUp',38);
  await verifyScreen('First map preview restored',first,true,preview);
  console.log('Map preview followed the selection and returned to the first map');
}

async function verifyProfileCaret() {
  // At 1280 × 634 the blinking underscore is only one pixel high.
  // Three letters without descenders leave its row clear.
  const clip = {x:600, y:276, width:160, height:32, scale:1};
  async function position(typed) {
    for (let attempt=0; attempt<12; ++attempt) {
      const pixels = await capture(clip);
      const bright = (x,y) => pixels[4*(y*clip.width+x)] > 85;
      let end = -1;
      for (let y=6; y<23; ++y)
        for (let x=0; x<clip.width; ++x)
          if (bright(x,y)) end = Math.max(end,x);
      if (typed ? end > 30 : end === -1) {
        for (let y=24; y<=27; ++y) {
          let run = 0;
          for (let x=0; x<=clip.width; ++x) {
            if (x<clip.width && bright(x,y)) ++run;
            else {
              const start = x-run;
              // The empty caret starts at x=606 or x=610 in the two 1280 × 634 captures.
              const aligned = typed ? start>=end-1 && start<=end+6 : start>=6 && start<=12;
              if (run>=8 && run<=16 && aligned)
                return start;
              run = 0;
            }
          }
        }
      }
      await delay(80);
    }
    throw Error('Profile caret missing '+(typed ? 'after typing' : 'on focus'));
  }
  const empty = await position(false);
  for (let i=0; i<3; ++i) {
    await key('m','KeyM',77,'m');
    await delay(80);
  }
  const typed = await position(true);
  assert(typed>empty+20, 'The caret did not move past the typed name');
  console.log('Profile caret visible at',clip.x+empty,'and after typing at',clip.x+typed);
}

async function verifyServerAndProfileMenus(main) {
  for (const escape of [true,false]) {
    const exit = escape ? 'Escape' : 'click';
    await click(480,165);
    const list = await verifyScreen('Join Game',main,false);
    if (escape) await verifyJoinGameTypes();
    await click(590,34);
    await verifyScreen('Filter Servers',list,false);
    if (escape) await key('Escape','Escape',27);
    else await click(400,326);
    await verifyScreen('Filter Servers '+exit,list,true);
    if (escape) await key('Escape','Escape',27);
    else await click(198,350);
    await verifyScreen('Join Game '+exit,main,true);

    await click(480,190);
    const server = await verifyScreen('Start New Server',main,false);
    if (escape) await verifyMapPreview();
    await click(395,350);
    await verifyScreen('Game Type Settings',server,false);
    if (escape) await key('Escape','Escape',27);
    else await click(182,350);
    await verifyScreen('Game Type Settings '+exit,main,true);

    await click(480,215);
    const profiles = await verifyScreen('Select Profile',main,false);
    await click(575,350);
    const dialog = await verifyScreen('Create Player Profile',profiles,false);
    if (escape) {
      // The focused name field consumes the first Escape.
      await key('Escape','Escape',27);
      await delay(250);
      await verifyScreen('Leave the name field',dialog,true);
      await key('Escape','Escape',27);
    } else {
      await verifyProfileCaret();
      // One click must exit the active field and cancel without creating a profile.
      await click(453,226);
    }
    await verifyScreen('Create Player Profile '+exit,profiles,true);
    if (escape) await key('Escape','Escape',27);
    else await click(519,350);
    await verifyScreen('Select Profile '+exit,main,true);
    console.log('Server filters, game type and new profile returned using '+exit);
  }
}

async function verifySettingsNavigation(main, exit, {wheel = false, hosting = false} = {}) {
  await click(480,264);
  const options = await verifyScreen('Options',main,false);
  for (const [label,y] of [['Look',123],['Move',136],['Shoot',148],['Interact',160],
                           ['Graphics',215],['Sound',227],['Voice Chat',240],['Game Options',252]]) {
    await click(483,y);
    const panel = await verifyScreen(label,options,false);
    if (values['check-nested-menus'] && label === 'Sound' && exit === 'Escape') await verifySoundOptions();
    if (values['check-nested-menus'] && label === 'Graphics') {
      await click(217,264);
      await verifyScreen('Texture Settings',panel,false,panelTitle);
      if (exit === 'Escape') {
        await key('Escape','Escape',27);
        await verifyScreen('Texture Settings Escape',main,true);
        await click(480,264);
        await verifyScreen('Reopen Options after Texture Settings',options,true);
        await click(483,y);
        await verifyScreen('Reopen Graphics',panel,true);
        if (values['check-dx9-shadows']) await verifyShadowSwitch();
      } else {
        await click(220,279);
        await verifyScreen('Texture Settings Back to Graphics',panel,true,panelTitle);
        await verifyScreen('Restored Graphics controls',panel,true);
      }
    }
    if ((values['check-bindings'] || wheel) && label === 'Shoot' && exit === 'Back') await verifyReloadBindings(wheel);
    if (exit === 'Escape') await key('Escape','Escape',27);
    else await click(466,300);
    await verifyScreen(label+' '+exit,main,true);
    console.log(label+' returned to main using '+exit);
    await click(480,264);
    await verifyScreen('Reopen Options',main,false);
  }
  if (!values['check-nested-menus']) return;
  for (const [label,y] of [['Set Default Controls',174], ['Optimal System Settings',265]]) {
    await click(482,y);
    // ui_mp/options.menu hides the system reset while sv_running is 1.
    if (hosting && label === 'Optimal System Settings') {
      await verifyScreen('System reset hidden while hosting',options,true);
      continue;
    }
    const prompt = await verifyScreen(label,options,false,panelTitle);
    if (exit === 'Back') {
      await click(343,196); // No
      await verifyScreen(label+' cancelled',prompt,false,panelTitle);
      await click(466,300);
    } else await key('Escape','Escape',27);
    await verifyScreen(label+' '+exit,main,true);
    console.log(label+' returned to main using '+(exit === 'Back' ? 'No and Back' : exit));
    await click(480,264);
    await verifyScreen('Reopen Options after '+label,options,true);
  }
}
async function hostResponds(port, expectedMap) {
  const udp = createSocket('udp4');
  try {
    return await new Promise((resolve, reject) => {
      const timeout = setTimeout(() => resolve(false), 350);
      udp.once('error', error => { clearTimeout(timeout); reject(error); });
      udp.once('message', data => {
        clearTimeout(timeout);
        const status = data.subarray(4).toString();
        const map = status.match(/\\mapname\\([^\\\r\n]+)/)?.[1];
        resolve(status.startsWith('statusResponse') && (!expectedMap || map === expectedMap));
      });
      udp.send(Buffer.concat([Buffer.alloc(4, 255), Buffer.from('getstatus menu\n')]), port, '127.0.0.1');
    });
  } finally {
    udp.close();
  }
}

// The UDP sender runs outside the game page. A different challenge per
// request exposes late replies, duplicate responses and reordering.
async function measureHostPackets(port) {
  const count = 54;
  const worker = await evaluate('!!Module.gameTransport.workerHost?.ready');
  for (const busy of [false, true]) {
    const udp = createSocket('udp4');
    const sent = [], replies = [];
    let error;
    udp.on('error', e => { error = e; });
    udp.on('message', data => {
      const message = data.subarray(4).toString('latin1');
      if (!message.startsWith('infoResponse\n')) return;
      const match = message.match(/\\challenge\\pkt(\d+)(?=\\|\0|\r|\n|$)/);
      if (match) replies.push({id:Number(match[1]), at:performance.now()});
    });
    // Chrome derives movementX from successive positions, even under pointer
    // lock. Count motion delivered to the game, not dispatch attempts.
    await evaluate(`(() => {
      const canvas = Module.canvas;
      const motion = {left:0, right:0};
      function record(e) {
        if (${!!values['check-pointer-lock']} && document.pointerLockElement !== canvas) return;
        if (e.movementX < 0) ++motion.left;
        if (e.movementX > 0) ++motion.right;
      }
      canvas.addEventListener('mousemove', record, true);
      window.endHostMotionCheck = () => {
        canvas.removeEventListener('mousemove', record, true);
        delete window.endHostMotionCheck;
        return motion;
      };
    })()`);
    let moving = false, moves = 0, x = 640;
    let motion;
    const timer = setInterval(async () => {
      if (moving || error) return;
      moving = true;
      try {
        x += moves++ % 60 < 30 ? 5 : -5;
        await call('Input.dispatchMouseEvent', {type:'mouseMoved', x, y:317});
      } catch (e) { error = e; }
      finally { moving = false; }
    },16);
    try {
      if (busy) await evaluate(`(() => {
        window.testPauses = 0;
        const timer = window.testPageLoad = setInterval(() => {
          const until = performance.now() + 85;
          while (performance.now() < until) {}
          ++testPauses;
        },240);
        setTimeout(() => clearInterval(timer), 12000);
      })()`);
      for (let id=0; id<count; ++id) {
        if (error) throw error;
        sent.push(performance.now());
        udp.send(Buffer.concat([Buffer.alloc(4,255), Buffer.from('getinfo pkt'+id+'\n')]),port,'127.0.0.1');
        await delay(147);
      }
      await delay(360);
      if (error) throw error;
      if (busy) assert(await evaluate('testPauses >= 25'), 'Insufficient page load');
      assert(await evaluate('window.testHostActive && Module.gameTransport.hosting'), 'Host disconnected');
      assert.deepEqual(replies.map(r => r.id), sent.map((_,i) => i), 'Host replies lost or reordered');
    } finally {
      clearInterval(timer);
      udp.close();
      if (busy) await evaluate('clearInterval(window.testPageLoad)');
      motion = await evaluate('window.endHostMotionCheck()');
    }
    const times = replies.map(({id,at}) => at-sent[id]).sort((a,b) => a-b);
    assert(motion.left && motion.right, 'Host did not receive mouse movement in both directions');
    console.log(worker ? 'Game worker' : 'Page', busy ? 'busy' : 'normal', count, 'host replies,',
                motion.left, 'left and', motion.right, 'right mouse movements, p50/p95/max ms',
                [times[26], times[51], times.at(-1)].map(n => n.toFixed(1)).join('/'));
  }
}

async function verifyScoreboard() {
  // Compare just inside and outside both sides of the panel, away from the gun and muzzle smoke.
  function panelContrast(frame) {
    function strip(x) {
      let sum = 0;
      for (let y=53; y<95; ++y) {
        for (let col=x; col<x+5; ++col) {
          const offset = (y*256+col)*4;
          sum += frame[offset] + frame[offset+1] + frame[offset+2];
        }
      }
      return sum;
    }
    // The scoreboard spans columns 68–187 in the 256 × 128 capture.
    return (strip(81)+strip(170)) / Math.max(1, strip(56)+strip(195));
  }
  const inGame = () => evaluate('document.activeElement === Module.canvas && document.pointerLockElement === Module.canvas');
  assert(await inGame(), 'Scoreboard check requires focused gameplay');
  const before = panelContrast(await capture());
  const tab = {key:'Tab', code:'Tab', windowsVirtualKeyCode:9};
  await call('Input.dispatchKeyEvent', {type:'keyDown', ...tab});
  let held;
  try {
    await delay(1100);
    assert(await inGame(), 'Tab moved focus away from gameplay');
    held = panelContrast(await capture());
    assert(held < before * 0.65, 'Holding Tab did not draw the scoreboard panel');
  } finally {
    await call('Input.dispatchKeyEvent', {type:'keyUp', ...tab});
  }
  await delay(500);
  assert(await inGame(), 'Releasing Tab lost game focus');
  const released = panelContrast(await capture());
  assert(released > held + (before-held)*0.6, 'Releasing Tab did not restore the game view');
  console.log('Tab displayed the scoreboard and returned to focused gameplay');
}

const latinName = 'ZoéÅØÑŒŠžŸ';
async function typeLatin() {
  for (const c of latinName) {
    const ascii = c.charCodeAt(0) < 128;
    await key(c, ascii ? 'Key'+c.toUpperCase() : 'Unidentified', ascii ? c.toUpperCase().charCodeAt(0) : 0, c);
    await delay(65);
  }
  await delay(250);
}

async function verifyLatinName() {
  const savedName = () => savedSetting(cfg => cfg.match(/^seta name "([^"]*)"/mi)?.[1]);
  assert.equal(await savedName(), 'Unknown Soldier', 'Use a fresh English profile for --check-latin');
  for (const usePaste of [true, false]) {
    const expected = usePaste ? 'P'+latinName : latinName;
    await click(342,226);
    await call('Input.dispatchMouseEvent',{type:'mouseMoved',x:170,y:380});
    await key('End','End',35);
    for (let i=0; i<18; ++i) {
      await key('Backspace','Backspace',8);
      await delay(35);
    }
    await delay(350);
    if (usePaste) await paste(expected);
    else await typeLatin();
    await delay(300);
    await key('Enter','Enter',13,'\r');
    await delay(900);
    // Multiplayer Options commits ui_name on close.
    const options = await capture();
    await key('Escape','Escape',27);
    const closed = await verifyScreen('Close Multiplayer Options',options,false);
    for (let i=0; i<30 && await savedName() !== expected; ++i) await delay(100);
    assert.equal(await savedName(),expected);
    await click(490,240);
    await verifyScreen('Reopen Multiplayer Options',closed,false);
  }
  console.log('Saved the pasted and typed player names in the English profile');
}

async function sendLatinChat() {
  for (const usePaste of [false, true]) {
    await key('t','KeyT',84,'t');
    await delay(350);
    if (usePaste) await paste('P'+latinName);
    else await typeLatin();
    await delay(300);
    await key('Enter','Enter',13,'\r');
    await delay(900);
  }
}

async function verifyLatinChat() {
  // The JS console decodes raw game bytes as UTF-8. Read the server's actual messages.
  const messages = await evaluate(`(async () => {
    let dir = await navigator.storage.getDirectory();
    for (const part of ['home','main']) dir = await dir.getDirectoryHandle(part);
    const file = await (await dir.getFileHandle('games_mp.log')).getFile();
    const log = new TextDecoder('windows-1252').decode(await file.arrayBuffer());
    return log.split(/\\r?\\n/).filter(line => line.includes('say;')).map(line => line.split(';').at(-1));
  })()`);
  // Message_Key prepends the retail non-localized text marker.
  assert.deepEqual(messages.slice(0,2), ['\x15'+latinName, '\x15P'+latinName]);
  console.log('The local server received both accented chat messages');
}

async function verifyGameWheel() {
  // Each test binding prints a distinct dvar once.
  for (const [x,y,name] of wheelCases) {
    mouseCommands.length = 0;
    await sendWheel(x,y);
    assert.deepEqual(mouseCommands, name ? [name] : [], 'Game commands for wheel event '+[x,y]);
  }
  console.log('One game command per vertical wheel event, none for horizontal or zero motion');
  for (const [button, name] of [['back','MOUSE4'],['forward','MOUSE5']]) {
    mouseCommands.length = 0;
    for (let i=0; i<2; ++i) {
      for (const type of ['mousePressed','mouseReleased'])
        await call('Input.dispatchMouseEvent', {type, button, clickCount:1, x:400, y:198});
      await delay(350);
      assert.deepEqual(mouseCommands, Array(i+1).fill(name), 'Game commands for '+name);
    }
    assert(await evaluate('document.pointerLockElement === Module.canvas'), name+' lost capture');
  }
  console.log('Both side buttons triggered their own game command once per click');
}

async function enterFullscreen(main) {
  // The retail Graphics menu has no fullscreen row. Apply the video setting
  // through the console, then press a trusted key in the game.
  await key('`','Backquote',192);
  await verifyScreen('Console before fullscreen',main,false);
  for (const command of ['/r_fullscreen 1', '/vid_restart']) {
    await paste(command);
    await delay(250);
    await key('Enter','Enter',13,'\r');
    await delay(400);
  }
  for (let i=0; i<100 && !await evaluate('fullscreenWanted'); ++i) await delay(200);
  assert(await evaluate('fullscreenWanted'), 'Renderer restart did not ask for fullscreen');
  await delay(800);
  // Injected keys can reach the game even if the browser declined Keyboard Lock.
  await evaluate(`(() => {
    const keyboard = navigator.keyboard;
    const lock = keyboard.lock;
    keyboard.lock = function(keys) {
      delete keyboard.lock;
      return window.escapeLock = lock.call(this, keys).then(() => keys.includes('Escape'));
    };
  })()`);
  // The key that closes the console is the game's, so it brings fullscreen.
  await key('`','Backquote',192);
  for (let i=0; i<50 && !await evaluate('!!window.escapeLock'); ++i) await delay(100);
  assert(await evaluate('window.escapeLock'), 'Browser did not grant Escape lock');
  assert(await evaluate('!!document.fullscreenElement && document.activeElement === Module.canvas'));
  assert.equal(await savedFullscreen(), '1');
}

function savedFullscreen() {
  return savedSetting(cfg => cfg.match(/^seta r_fullscreen "([01])"/mi)?.[1]);
}

async function checkEscapePress(held, waitForGameCapture, locked) {
  const event = {key:'Escape',code:'Escape',windowsVirtualKeyCode:27};
  await evaluate('window.pointerProbe.changes.length = 0');
  await call('Input.dispatchKeyEvent',{type:'keyDown',...event});
  try {
    await delay(held ? 520 : 80);
    if (held) {
      for (let i=0; i<10; ++i) {
        await call('Input.dispatchKeyEvent',{type:'keyDown',...event,autoRepeat:true});
        await delay(140);
      }
    }
  } finally {
    await call('Input.dispatchKeyEvent',{type:'keyUp',...event});
  }
  await waitForGameCapture(false);
  await delay(300);
  assert.deepEqual(await evaluate('window.pointerProbe.changes'), [false], 'Escape should pause once');
  assert.equal(await locked(), false);
  assert(await evaluate('!!document.fullscreenElement'), 'This check requires browser Keyboard Lock');
  await key('Escape','Escape',27);
  await waitForGameCapture(true);
  await click(400,198);
  assert(await locked(), 'Gameplay did not recapture after Escape');
}

// Both vote panels draw the selected map behind the list. Sample only
// the picture to the right of the list, excluding headings and highlights.
async function verifyVotePreviews(waitForGameCapture) {
  const preview = menuRegion(123,25,77,76);
  let reference;
  for (const [label,buttonY,rowY] of [['Change Map',119,77],['Change Game Type/Map',139,116]]) {
    await click(234,139); // Call Vote
    await click(234,buttonY);
    const first = await capture();
    await click(234,rowY+20);
    const next = await verifyScreen(label+' Brecourt',first,false,preview);
    await click(234,rowY);
    await verifyScreen(label+' Beltot restored',first,true,preview);
    if (reference) {
      assert(difference(preview(first),reference.first)<1, 'Beltot differs between vote panels');
      assert(difference(preview(next),reference.next)<1, 'Brecourt differs between vote panels');
    } else {
      reference = {first:preview(first),next:preview(next)};
    }
    await key('Escape','Escape',27); // Return to gameplay without calling a vote.
    await waitForGameCapture(true);
    await key('Escape','Escape',27);
    await waitForGameCapture(false);
    console.log(label+' preview changed and returned to Beltot');
  }
}

async function verifyGameCursor() {
  // SDL can restore an inline default cursor when it releases pointer lock.
  assert.equal(await evaluate('getComputedStyle(Module.canvas).cursor'), 'none',
               'The system pointer must stay hidden over the game cursor');
  assert.equal(await evaluate('getComputedStyle(document.documentElement).cursor'), 'none',
               'The system pointer must stay hidden in the game margins');
}

async function verifyPointerLock() {
  // Continue past server info, join the American team and select the first rifle on Beltot.
  await click(560,354);
  await delay(6000);
  await click(226,99);
  await delay(6000);
  await click(240,118);
  await delay(9000);

  const locked = () => evaluate('document.pointerLockElement === Module.canvas');
  await click(400,198);
  assert(await locked(), 'Gameplay click did not capture the mouse in the foreground browser');
  if (values['check-host-packets']) await measureHostPackets(Number(values['host-port']));
  await verifyScoreboard();
  if (values['check-wheel']) await verifyGameWheel();
  await evaluate(`(() => {
    const probe = window.pointerProbe = {escapes: 0, wantsMouse: true, changes: []};
    const escape = Module._cod2_web_escape;
    const capture = Module.setGameMouseCapture;
    Module._cod2_web_escape = (...args) => { probe.escapes++; return escape(...args); };
    Module.setGameMouseCapture = (wanted, raw) => {
      if (probe.wantsMouse !== wanted) probe.changes.push(wanted);
      probe.wantsMouse = wanted;
      return capture(wanted, raw);
    };
    probe.restore = () => {
      Module._cod2_web_escape = escape;
      Module.setGameMouseCapture = capture;
      delete window.pointerProbe;
    };
  })()`);
  async function waitForGameCapture(wanted) {
    for (let i=0; i<50; ++i) {
      if (await evaluate('window.pointerProbe.wantsMouse') === wanted) return;
      await delay(100);
    }
    throw Error(wanted ? 'Escape did not resume gameplay' : 'Lock loss did not open the game menu');
  }
  try {
    if (values['check-fullscreen']) {
      await checkEscapePress(false, waitForGameCapture, locked);
      await checkEscapePress(true, waitForGameCapture, locked);
      console.log('Short and repeated Escape each paused once in fullscreen and resumed on the next press');
    }
    await evaluate('document.exitPointerLock()');
    await waitForGameCapture(false);
    assert.equal(await locked(), false);
    await verifyGameCursor();
    await key('Escape','Escape',27);
    await waitForGameCapture(true);
    await click(400,198);
    assert(await locked(), 'Mouse did not recapture after a single Escape resumed play');
    assert.equal(await evaluate('window.pointerProbe.escapes'), 1, 'Lock loss must send one game Escape');

    await evaluate('document.exitPointerLock()');
    await waitForGameCapture(false);
    if (values['check-vote-previews']) await verifyVotePreviews(waitForGameCapture);
    const pauseMenu = await capture();
    await click(220,354);
    const inMatchMain = await verifyScreen('Main Menu during a match',pauseMenu,false);
    for (const exit of ['Back','Escape']) {
      await verifySettingsNavigation(inMatchMain,exit,{hosting:true});
      await click(466,300);
      await verifyScreen('Close Options during a match',inMatchMain,true);
    }
    await click(480,165);
    await waitForGameCapture(true);
    await click(400,198);
    assert(await locked(), 'Back to Game did not restore mouse capture');
    assert(await evaluate('window.testHostActive'), 'Menu navigation disconnected the local player');
    console.log('In-match settings navigation and Back to Game restored focused gameplay');
  } finally {
    await evaluate('window.pointerProbe.restore()');
  }
  console.log('Pointer lock acquired, released with one game Escape, resumed and recaptured');
}

async function paste(text) {
  await evaluate(`(() => {
    const data = new DataTransfer();
    data.setData('text/plain', ${JSON.stringify(text)});
    document.getElementById('canvas').focus();
    document.dispatchEvent(new ClipboardEvent('paste',{clipboardData:data,bubbles:true,cancelable:true}));
  })()`);
}

// The console is open on a fresh local host. cl_shownet 3 reports each
// accepted snapshot after the client has committed it to the snapshot ring.
async function showNet(value) {
  await paste('/cl_shownet ' + value);
  await delay(250);
  await key('Enter','Enter',13,'\r');
}
async function startSnapshotTrace() {
  lastSnapshot = lastDelta = undefined;
  await showNet(3);
  for (let i=0; i<30 && lastSnapshot === undefined; ++i) await delay(100);
  assert(Number.isInteger(lastSnapshot), 'No foreground snapshots reported');
  return lastSnapshot;
}

async function waitVisible(visible) {
  for (let i=0; i<30; ++i) {
    if (await evaluate('!document.hidden') === visible) return;
    await delay(100);
  }
  throw Error('Game tab did not become ' + (visible ? 'visible' : 'hidden'));
}

async function verifyBackgroundHost(port) {
  await call('Page.bringToFront');
  await waitVisible(true);
  await startSnapshotTrace();
  // Count clock acknowledgements separately. A browser may keep running
  // animation frames in a hidden tab even if the worker clock has stalled.
  await evaluate(`(() => {
    const complete = Module.backgroundFrameComplete;
    const render = Module.renderFrame;
    window.testRendered = 0;
    Module.renderFrame = now => {
      ++window.testRendered;
      render(now);
    };
    window.testHiddenFrames = 0;
    Module.backgroundFrameComplete = () => {
      if (document.hidden) ++window.testHiddenFrames;
      complete();
    };
  })()`);
  await delay(500);
  assert(await evaluate('window.testRendered > 0'), 'Foreground render counter did not advance');
  const cover = await call('Target.createTarget', {url:'about:blank', background:false});
  try {
    await waitVisible(false);
    // Let queued foreground messages drain before measuring two intervals.
    await delay(1000);
    const samples = [lastSnapshot];
    const deltas = [lastDelta];
    const draws = [await evaluate('window.testRendered')];
    const frames = [await evaluate('window.testHiddenFrames')];
    for (let i=0; i<2; ++i) {
      await delay(2000);
      assert(await evaluate('document.hidden && window.testHostActive'), 'Hidden host lost active gameplay');
      frames.push(await evaluate('window.testHiddenFrames'));
      assert(frames.at(-1) > frames.at(-2), 'Background clock stopped receiving frame acknowledgements');
      assert(await hostResponds(port), 'Hidden host stopped answering UDP');
      assert(lastSnapshot > samples.at(-1), 'Snapshot stream stalled in the background');
      // A newer delta base means the server received the client's acknowledgement
      // in a move packet after the previous observation.
      assert(lastDelta > samples.at(-1), 'Server did not use a newly acknowledged snapshot');
      samples.push(lastSnapshot);
      deltas.push(lastDelta);
      draws.push(await evaluate('window.testRendered'));
    }
    console.log('Hidden host acknowledged frames ' + frames.join(' → '));
    console.log('Hidden host accepted snapshots ' + samples.join(' → '));
    console.log('Hidden host delta bases ' + deltas.join(' → '));
    console.log('Hidden host rendered frames ' + draws.join(' → '));
    assert(draws.every(count => count === draws[0]), 'Game kept rendering while hidden');
  } finally {
    await fetch(new URL('/json/close/'+cover.targetId,debug));
  }
  await call('Page.bringToFront');
  await waitVisible(true);
  const restored = lastSnapshot;
  const drawn = await evaluate('window.testRendered');
  await delay(1000);
  assert(lastSnapshot > restored, 'Snapshots stopped after returning to the game');
  assert(await evaluate('window.testRendered') > drawn, 'Rendering did not resume on return');
  console.log('Foreground snapshots resumed at ' + restored + ' → ' + lastSnapshot);
  await showNet(0);
}

async function verifyLoadingStages() {
  // Native Farmhouse order with the indentation used by CG_LoadingString.
  const expected = [
    'collision map', 'graphics', 'maps/mp/mp_farmhouse.d3dbsp', 'sound aliases', 'game media',
    ' - textures', ' - models', ' - items', ' - inline models', ' - server models',
    ' - game media done', 'sounds', 'clients'
  ];
  const {stages, shaders} = await evaluate(`({
    stages: window.testLoadingStages,
    shaders: document.getElementById('shaders').textContent,
  })`);
  assert.deepEqual(stages, expected.map(stage => [stage, 'Loading ' + stage.replace(/^ - /, '') + '…']));
  assert.match(shaders, /[1-9]\d* loaded · 0 failed/);
  const programs = await checkGraphicsPrograms(evaluate);
  console.log('All 13 Farmhouse loading stages and messages matched');
  console.log(shaders, programs);
}

async function verifyMapList() {
  async function expectMap(index) {
    let saved;
    for (let attempt=0; attempt<30; ++attempt) {
      await delay(100);
      if (exception) throw exception;
      saved = await savedSetting(cfg => cfg.match(/^seta ui_currentNetMap "(\d+)"/mi)?.[1]);
      if (saved === String(index)) return;
    }
    assert.equal(saved, String(index), 'Start New Server map selection');
  }
  // Focus the first row and return to it before the Farmhouse loading check.
  const point = {x:528*1.6, y:235*1.6};
  await clickPixel(point);
  await expectMap(0);
  for (const [x,y,index] of [[0,5,1], [100,0,1], [0,250,2], [0,-100,1]]) {
    await sendWheel(x,y,point);
    await expectMap(index);
  }
  await key('ArrowUp','ArrowUp',38);
  await expectMap(0);
  console.log('Map list followed vertical wheel and arrow input and ignored horizontal motion');
}

async function verifyHostWarning() {
  assert(!serverDisconnected, 'Refused host socket disconnected the local player');
  assert(await evaluate(`(() => {
    const warning = document.getElementById('hostError');
    const {socket, workerHost} = Module.gameTransport;
    const refused = workerHost ? workerHost.failed : socket?.readyState === WebSocket.CLOSED && !socket.protocol;
    const rect = warning.getBoundingClientRect();
    const canvas = Module.canvas.getBoundingClientRect();
    const clearCorners = rect.left >= canvas.left + canvas.width / 4 &&
      rect.right <= canvas.right - canvas.width / 4;
    return window.testHostActive && refused && clearCorners &&
      getComputedStyle(warning).pointerEvents === 'none' &&
      warning.checkVisibility() && warning.textContent.startsWith('Could not open the multiplayer port.');
  })()`), 'Expected active local play and a visible warning for the refused host socket');
}

async function verifyRouteLoss(main) {
  // A fresh profile cannot join a licensed match. Supply only the connecting
  // state and let the real route socket close through the normal handler.
  serverDisconnected = translatedDisconnect = false;
  await evaluate(`(async () => {
    const transport = Module.gameTransport;
    await transport.ensureRoute();
    if (!transport.routeReady || transport.socket.readyState !== WebSocket.OPEN)
      throw Error('Expected a working game relay');
    Module.clientState(3);
  })()`);
  const cover = await call('Target.createTarget', {url:'about:blank', background:false});
  try {
    await waitVisible(false);
    await evaluate('Module.gameTransport.socket.close()');
    for (let i=0; i<50; ++i) {
      if (translatedDisconnect && await evaluate('Module.gameTransport.socket === null')) break;
      await delay(100);
    }
    assert(translatedDisconnect, 'The engine did not translate the disconnect notice');
    assert(await evaluate('document.hidden && Module.gameTransport.socket === null && !Module.gameTransport.suspended'),
           'The hidden game did not finish handling the lost connection');
  } finally {
    await fetch(new URL('/json/close/'+cover.targetId,debug));
  }
  await call('Page.bringToFront');
  await waitVisible(true);
  await verifyScreen('Lost connection notice',main,false);
  await click(400,248);
  await verifyScreen('Dismiss lost connection notice',main,true);
  await evaluate(`(async () => {
    const transport = Module.gameTransport;
    await transport.ensureRoute();
    if (!transport.routeReady || transport.socket.readyState !== WebSocket.OPEN)
      throw Error('Could not reconnect to the relay after a socket loss');
    transport.close();
  })()`);
  console.log('Hidden game reported Server Disconnected and reopened the relay after dismissal');
}

// Only run on a fresh local profile. Check the actual arena size in play,
// then record to the normal home folder and replay the file after Disconnect.
const demo = {name:'webtest'+Date.now().toString(36)};
function observeDemo(line) {
  const capacity = line.match(/(\d+) bytes total hunk/);
  if (capacity) demo.bytes = Number(capacity[1]);
  const usage = line.match(/(\d+) total hunk in use/);
  if (usage) demo.used = Number(usage[1]);
  if (line.includes('recording to demos/'+demo.name+'.dm_1.')) demo.started = true;
  if (line.includes('Stopped demo.')) demo.stopped = true;
  const result = line.match(/(\d+) frames, .*seconds: .*fps/);
  if (result && demo.playing) demo.frames = Number(result[1]);
}

async function demoCommand(command) {
  await paste('/'+command);
  await delay(200);
  await key('Enter','Enter',13,'\r');
}

async function waitForDemo(check, message, attempts=40) {
  for (let i=0; i<attempts && !check() && !exception; ++i) await delay(100);
  if (exception) throw exception;
  assert(check(),message);
}

async function recordDemo() {
  const expectedMiB = values.edition === 'cod2x' ? 512 : 160;
  await demoCommand('meminfo');
  await waitForDemo(() => demo.used > 0, 'No live hunk usage');
  assert.equal(demo.bytes,expectedMiB*1024*1024);
  assert(demo.used <= demo.bytes);
  console.log('In-match hunk',demo.used,'bytes in use of',demo.bytes);
  await demoCommand('record '+demo.name);
  await waitForDemo(() => demo.started, 'Recording did not start');
  await delay(2000);
  await demoCommand('stoprecord');
  await waitForDemo(() => demo.stopped, 'Recording did not stop');
}

async function replayDemo(main) {
  const size = await evaluate(`(async () => {
    let dir = await navigator.storage.getDirectory();
    for (const part of ['home','main','demos']) dir = await dir.getDirectoryHandle(part);
    const file = await (await dir.getFileHandle('${demo.name}.dm_1')).getFile();
    const tail = new Uint8Array(await file.slice(-8).arrayBuffer());
    if (tail.length !== 8 || !tail.every(b => b === 255)) throw Error('Missing demo terminator');
    return file.size;
  })()`);
  assert(size>16);
  await key('\x60','Backquote',192);
  await verifyScreen('Console before replay',main,false);
  await evaluate(`(() => {
    const clientState = Module.clientState;
    window.testReplayActive = false;
    Module.clientState = state => {
      if (state === 8) window.testReplayActive = true;
      return clientState(state);
    };
  })()`);
  demo.playing = true;
  await demoCommand('timedemo '+demo.name);
  await waitForDemo(() => demo.frames > 1, 'Recorded demo did not play to completion',900);
  for (let i=0; i<50 && await evaluate('window.testHostActive'); ++i) await delay(100);
  assert(await evaluate('window.testReplayActive'),'Replay never reached active gameplay');
  assert(!await evaluate('window.testHostActive'),'Demo stayed active after completion');
  console.log('Recorded',size,'bytes and replayed',demo.frames,'frames after Disconnect');
}

// A transferred WebGL canvas lives in the game worker. Find the context
// actually drawing the match, excluding startup probes and helper canvases.
async function verifyContextLoss(port) {
  await call('Target.setAutoAttach', {autoAttach:true, waitForDebuggerOnStart:false,
    flatten:true, filter:[{type:'worker'}, {exclude:true}]});
  try {
    const targets = [undefined, ...workers];
    const results = await Promise.all(targets.map(async sessionId => {
      const probe = await call('Runtime.evaluate', {awaitPromise:true, expression:`(async () => {
        if (typeof WebGL2RenderingContext === 'undefined') return false;
        const proto = WebGL2RenderingContext.prototype;
        const draw = proto.drawElements;
        let context;
        proto.drawElements = function (...args) {
          context = this;
          proto.drawElements = draw;
          return draw.apply(this, args);
        };
        await new Promise(resolve => setTimeout(resolve, 500));
        proto.drawElements = draw;
        if (!context) return false;
        const extension = context.getExtension('WEBGL_lose_context');
        if (!extension) throw Error('WEBGL_lose_context required');
        extension.loseContext();
        return true;
      })()`}, 10000, sessionId);
      assert(!probe.exceptionDetails, 'Could not trigger WebGL context loss');
      return probe.result.value;
    }));
    assert.equal(results.filter(Boolean).length, 1, 'Expected one active graphics context');
    console.log('Context loss requested on ' + (results[0] ? 'page' : 'worker'));
  } finally {
    await call('Target.setAutoAttach', {autoAttach:false,waitForDebuggerOnStart:false,flatten:true});
  }
  const stopped = `(() => {
    const audio = Module.SDL2?.audio;
    const retry = document.getElementById('retry');
    const transport = Module.gameTransport;
    return document.getElementById('overlay').checkVisibility() &&
      /graphics|WebGL/i.test(document.getElementById('msg').textContent) &&
      retry.checkVisibility() && retry.textContent === 'Reload' &&
      !transport.socket && !transport.workerHost && !transport.authSocket &&
      !audio?.scriptProcessorNode?.onaudioprocess && !audio?.silenceTimer &&
      !document.pointerLockElement && !document.fullscreenElement;
  })()`;
  for (let i=0; i<50 && !await evaluate(stopped); ++i) await delay(100);
  assert(await evaluate(stopped), 'Expected a visible graphics error, Reload and a stopped game');
  const frames = await evaluate('window.testDraws');
  await delay(800);
  assert.equal(await evaluate('window.testDraws'), frames, 'Game continued drawing');
  assert.equal(await hostResponds(port), false, 'UDP server still answers after context loss');
  console.log('Graphics error and Reload visible, rendering, audio and hosting stopped');
  const stamp = await evaluate('performance.timeOrigin');
  await clickPixel(await evaluate(`(() => {
    const r = document.getElementById('retry').getBoundingClientRect();
    return {x:r.x+r.width/2, y:r.y+r.height/2};
  })()`));
  for (let i=0; i<600; ++i) {
    await delay(200);
    if (exception) throw exception;
    try {
      if (await evaluate(`performance.timeOrigin !== ${stamp} && document.getElementById('overlay')?.style.display === 'none'`))
        return;
    } catch (e) {
      if (!/context|navigat/i.test(e.message)) throw e;
    }
  }
  throw Error('Reload did not restore the game');
}

async function verifyHosting() {
  const port = values['host-port'] && Number(values['host-port']);
  serverDisconnected = false;
  if (!checkFailure) {
    assert(Number.isInteger(port) && port > 0 && port <= 65535);
    assert.equal(await hostResponds(port), false, 'Test host port is occupied');
  }
  await evaluate(`(() => {
    const clientState = Module.clientState;
    window.testHostActive = false;
    Module.clientState = state => {
      window.testHostActive = state === 8;
      return clientState(state);
    };
  })()`);
  if (values['check-loading-stages']) {
    await evaluate(`(() => {
      const notify = Module.loadingStage;
      window.testLoadingStages = [];
      Module.loadingStage = stage => {
        notify.call(Module, stage);
        window.testLoadingStages.push([stage, document.getElementById('msg').textContent]);
      };
    })()`);
  }
  const main = await capture();
  await verifyHostedMatch(main,port,false);
  if (values['check-rehost']) {
    assert.equal(await evaluate('window.testHostActive'),false,'First client stayed active');
    await verifyHostedMatch(main,port,true);
  }
}

async function verifyHostedMatch(main,port,second) {
  receivedChat = false;
  await click(480,190);
  await verifyScreen('Start New Server before hosting',main,false);
  if (second) {
    // Change the map so a stale UDP response from the first host cannot pass.
    await click(528,235);
    await key('ArrowDown','ArrowDown',40);
    await delay(250);
  } else if (values['check-wheel']) await verifyMapList();
  await click(628,350);
  if (!checkFailure) {
    const deadline = Date.now()+60000;
    while (!await hostResponds(port)) {
      if (Date.now()>deadline) throw Error('Start New Server did not open the UDP port');
      await delay(200);
    }
    console.log('Browser host returned a UDP status response');
  }
  const mapDeadline = Date.now()+180000;
  while (!await evaluate('window.testHostActive')) {
    if (checkFailure) assert(!serverDisconnected, 'Refused host socket disconnected the local player');
    if (Date.now()>mapDeadline) throw Error('The local client did not reach active gameplay within 180 seconds');
    await delay(250);
  }
  if (checkFailure) {
    // The local client can reach active play before the handshake fails.
    for (let i=0; i<100 && !serverDisconnected && !exception; ++i) {
      if (await evaluate('Module.gameTransport.workerHost?.failed || Module.gameTransport.socket?.readyState === WebSocket.CLOSED')) break;
      await delay(100);
    }
    if (exception) throw exception;
    await verifyHostWarning();
  }
  console.log(checkFailure ? 'Local client reached active gameplay with the hosting warning visible'
                           : 'Host returned a UDP status and its local client reached active gameplay');
  if (values['check-context-loss']) {
    await evaluate(`(() => {
      window.testDraws = 0;
      const frame = Module.renderFrame;
      Module.renderFrame = now => { ++window.testDraws; frame(now); };
    })()`);
    await delay(500);
    assert(await evaluate('window.testDraws > 0 && !!Module.SDL2?.audio?.scriptProcessorNode?.onaudioprocess'),
           'Need a live renderer and audio device in the hosted match');
    await checkGraphicsPrograms(evaluate);
    return;
  }
  if (second) {
    assert(await hostResponds(port,'mp_brecourt'),'Second host did not report Brecourt over UDP');
    console.log('Second match on the same page reached active gameplay on mp_brecourt');
  } else {
    if (values['check-loading-stages']) await verifyLoadingStages();
    if (values['check-pointer-lock']) await verifyPointerLock();
    else if (values['check-host-packets']) await measureHostPackets(port);
    if (values['check-latin']) await sendLatinChat();
  }
  const gameView = await capture();
  await key('`','Backquote',192);
  await verifyScreen('Console during local game',gameView,false);
  await paste(chatMessage);
  await delay(250);
  await key('Enter','Enter',13,'\r');
  for (let i=0; i<50 && !receivedChat && !serverDisconnected && !exception; ++i) await delay(100);
  if (exception) throw exception;
  if (checkFailure) assert(!serverDisconnected, 'Refused host socket disconnected the local player');
  assert(receivedChat, 'Local client did not receive the expected player chat text');
  console.log('Local player received chat with the expected placeholder handling');
  if (checkFailure) {
    const first = await startSnapshotTrace();
    await delay(1000);
    assert(lastSnapshot > first, 'Local snapshots stopped after the hosting failure');
    console.log('Local snapshots continued after hosting failure ' + first + ' → ' + lastSnapshot);
    await showNet(0);
    await verifyHostWarning();
  }
  if (!second && values['check-background-host']) await verifyBackgroundHost(port);
  if (!second && values['check-demo']) await recordDemo();
  for (const c of '/disconnect')
    await key(c,c==='/'?'Slash':'Key'+c.toUpperCase(),c==='/'?191:c.toUpperCase().charCodeAt(0),c);
  await key('Enter','Enter',13,'\r');
  for (let i=0; i<50 && !await evaluate('!Module.gameTransport.workerHost && Module.gameTransport.socket===null'); ++i) await delay(100);
  assert(await evaluate('!Module.gameTransport.workerHost && Module.gameTransport.socket===null'), 'Disconnect kept the relay open');
  if (checkFailure)
    assert(await evaluate("document.getElementById('hostError').hidden"), 'Hosting warning survived Disconnect');
  else
    assert.equal(await hostResponds(port), false, 'UDP server still answers after disconnect');
  // The retail disconnect command leaves its console over the disconnect notice.
  await delay(700);
  await key('`','Backquote',192);
  await verifyScreen('Disconnect notice',main,false);
  await click(400,248);
  await verifyScreen('Main menu after disconnect',main,true);
  await click(480,264);
  await verifyScreen('Options after disconnect',main,false);
  await click(466,300);
  await verifyScreen('Options Back after disconnect',main,true);
  if (!second && values['check-latin']) await verifyLatinChat();
  if (checkFailure) {
    console.log('Disconnect cleared the hosting warning and restored the interactive main menu');
    await verifyRouteLoss(main);
  } else console.log('Disconnect released the UDP port and restored the interactive main menu');
}

async function checkLinkTab(target) {
  let tabs;
  for (let i=0; i<40; ++i) {
    await delay(100);
    const pages = await (await fetch(new URL('/json/list',debug))).json();
    tabs = pages.filter(page => page.url === target);
    if (tabs.length) break;
  }
  assert.equal(tabs.length, 1, 'Expected one new tab for the game link');
  await fetch(new URL('/json/close/'+tabs[0].id,debug));
  await call('Page.bringToFront');
  assert(await evaluate("document.getElementById('openGameLink').hidden"));
}

// export-begin: app
async function checkUpdateLink() {
  // Trigger the original menu without querying an update service. Inspect the
  // requested destination, then keep the actual navigation on the test site.
  const target = new URL('launcher.css?update='+tab.id,site).href;
  await evaluate(`(() => {
    window.updateLinks = [];
    const link = document.getElementById('openGameLink');
    link.addEventListener('click', () => {
      window.updateLinks.push([link.href, navigator.userActivation.isActive]);
      link.href = ${JSON.stringify(target)};
    }, {capture:true,once:true});
  })()`);
  await key('`','Backquote',192);
  await delay(400);
  await paste('/set cl_updateavailable 1');
  await delay(200);
  await key('Enter','Enter',13,'\r');
  await delay(400);
  await key('`','Backquote',192);
  await delay(800);
  const menu = await capture();
  await click(486,364);
  await verifyScreen('Auto-Update confirmation',menu,false);
  await click(445,218);
  await verifyScreen('Cancel update',menu,true);
  assert.deepEqual(await evaluate('window.updateLinks'), []);
  await click(486,364);
  await verifyScreen('Auto-Update confirmation again',menu,false);
  await click(363,218);
  await checkLinkTab(target);
  assert.deepEqual(await evaluate('window.updateLinks'),
    [['https://github.com/cod2unbound/cod2-unbound/releases',true]]);
  await verifyScreen('Return from update',menu,true);
  console.log('CoD2x update cancelled, then confirmed with one release link');
}

// export-end

async function checkDeferredLink(target) {
  const point = await evaluate(`(() => {
    const link = document.getElementById('openGameLink');
    const rect = link.getBoundingClientRect();
    const x = rect.x + rect.width/2, y = rect.y + rect.height/2;
    if (document.elementFromPoint(x,y) === link) return {x,y};
  })()`);
  assert(point, 'Quit covered the pending game link');
  await clickPixel(point);
  await checkLinkTab(target);
  console.log('Deferred game link opened after Quit');
}

// Exercise the packaged profile code with a failed first sync. Keep the
// startup error panel intact so the real Reload still has to work afterwards.
async function retryProfileSave() {
  const panel = document.getElementById('panel');
  const test = document.createElement('div');
  panel.replaceWith(test);
  const key = 'test-profile-' + crypto.randomUUID();
  try {
    const showLoading = GamePage.mount(test);
    const {setMsg, showBar} = GameStart.installStatus({card: {active:false}, showLoading});
    // A previous Reload action must not run when this button changes jobs.
    GameStart.gameFailure({inputEvents:new AbortController(), overlay:test, setMsg, showBar})
      .startupError('Missing game file');
    let writes = 0, closed = false;
    const profile = GameStart.playerProfile({
      console, setMsg, isWasmfsBuild: () => false,
      Module: {gameClosed() { closed = true; }},
      FS: {syncfs(read, finish) {
        if (read) throw Error('Expected a profile write');
        if (++writes === 1) return finish(Error('Storage full'));
        sessionStorage.setItem(key, 'saved');
        finish();
      }},
    });
    await profile.returnHome();
    showLoading({file: 'profile'});
    await new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve)));
    if (test.querySelector('#fileLine').textContent !== 'profile') throw Error('Panel did not redraw');
    const retry = test.querySelector('#retry');
    if (retry.hidden || retry.textContent !== 'Retry Save' || closed || writes !== 1)
      throw Error('Missing Retry Save after failed write');
    retry.click();
    await new Promise(resolve => setTimeout(resolve, 0));
    return {writes, closed, saved: sessionStorage.getItem(key)};
  } finally {
    sessionStorage.removeItem(key);
    test.replaceWith(panel);
  }
}

async function verifyStartupLog() {
  const folder = await mkdtemp(join(tmpdir(), 'startup-log-'));
  try {
    await call('Browser.setDownloadBehavior', {behavior:'allow', downloadPath:folder});
    const save = await evaluate(`(() => {
      const button = document.querySelector('#saveLog');
      if (!button?.getClientRects().length) return null;
      const rect = button.getBoundingClientRect();
      return {x:rect.x + rect.width / 2, y:rect.y + rect.height / 2};
    })()`);
    assert(save, 'Missing Save Log');
    await clickPixel(save);
    for (let i = 0; i < 50; ++i) {
      await delay(100);
      const text = await readFile(join(folder, 'multiplayer-log.txt'), 'utf8').catch(error => {
        if (error.code !== 'ENOENT') throw error;
      });
      if (!text) continue;
      assert.match(text, /^Multiplayer startup log\nBuild [a-f0-9]{64}\.[a-f0-9]{64}\n/);
      assert.match(text, / ms  error - /);
      return;
    }
    throw Error('Save Log did not download multiplayer-log.txt');
  } finally {
    await call('Browser.setDownloadBehavior', {behavior:'default'});
    await rm(folder, {recursive:true, force:true});
  }
}

async function verifyStartupRecovery() {
  const script = new URL('cod2.js', site).href;
  await call('Network.enable');
  await call('Network.setBlockedURLs', {urls: [script]});
  let button;
  try {
    await call('Page.navigate', {url: site.href});
    for (let i = 0; i < 50 && !button; ++i) {
      await delay(100);
      button = await evaluate(`(() => {
        const retry = document.querySelector('#retry');
        const error = document.querySelector('#start-detail[role="alert"] #msg');
        if (retry?.textContent !== 'Reload' || retry.hidden || !error?.textContent) return null;
        const rect = retry.getBoundingClientRect();
        if (!rect.width || !rect.height) return null;
        return {x: rect.x + rect.width / 2, y: rect.y + rect.height / 2};
      })()`);
    }
    assert(button, 'Missing runtime did not show an error and Reload');
  } finally {
    await call('Network.setBlockedURLs', {urls: []});
    await call('Network.disable');
  }
  await verifyStartupLog();
  assert.deepEqual(await evaluate('(' + retryProfileSave + ')()'), {writes:2, closed:true, saved:'saved'});
  const before = await evaluate('performance.timeOrigin');
  for (const type of ['mousePressed', 'mouseReleased'])
    await call('Input.dispatchMouseEvent', {type, button: 'left', clickCount: 1, ...button});
  for (let i = 0; i < 100; ++i) {
    await delay(100);
    if (await evaluate('performance.timeOrigin !== ' + before + ' && !!document.querySelector("#panel")')) {
      console.log('Startup log downloaded, profile saved on retry and missing runtime reloaded');
      return;
    }
  }
  throw Error('Reload did not open a new game page');
}

async function runChecks() {
  await new Promise((resolve,reject) => { socket.onopen=resolve; socket.onerror=reject; });
  await call('Runtime.enable');
  if (values['check-sound-restart']) {
    await call('Page.bringToFront');
    await call('Page.enable');
    await call('Page.addScriptToEvaluateOnNewDocument', {source: '(' + observeOutput.toString() + ')()'});
  }
  if (values['check-pointer-lock']) await call('Page.bringToFront');
  await call('Emulation.setDeviceMetricsOverride', {width:1280,height:634,deviceScaleFactor:1,mobile:false});
  if (values['check-startup-recovery']) await verifyStartupRecovery();
  else await call('Page.navigate',{url:site.href});
  const deadline=Date.now()+180000;
  while (!await evaluate("document.querySelector('#overlay')?.style.display === 'none'")) {
    if (Date.now()>deadline) throw Error('Multiplayer menu startup timed out');
    await delay(200);
  }
  assert(await evaluate("!document.querySelector('#sessionMode, #joinServer, #hostSettings, #keyForm')"),
         'The loading page contains a second multiplayer setup menu');
  assert(await evaluate("!Module.arguments.includes('+connect') && !Module.arguments.includes('+map')"),
         'Default startup bypassed the retail main menu');
  await delay(1500);
  await verifyGameCursor();
  if (values['check-sound-restart']) return verifySoundRestart();
  if (values['check-context-loss']) {
    await verifyHosting();
    await verifyContextLoss(Number(values['host-port']));
    await delay(1500);
    await verifyHosting();
    console.log('Second match active after reload');
    return;
  }
  const main=await capture();
  await key('`','Backquote',192);
  await verifyScreen('Console',main,false);
  await paste('shortversion\nquit');
  await key('Enter','Enter',13,'\r');
  for (let i=0; i<30 && !reportedVersion && !exception; ++i) await delay(100);
  if (exception) throw exception;
  assert.equal(reportedVersion,expectedVersion);
  await key('`','Backquote',192);
  await verifyScreen('Close console',main,true);
  console.log('Console opened, reported '+reportedVersion+' and closed');
  for (const [label,x,y,backX,backY] of [
    ['Join Game',480,165,198,350], ['Start New Server',480,190,182,350],
    ['Select Profile',480,215,519,350], ['Options',480,264,466,300],
  ]) {
    await click(x,y);
    await verifyScreen(label,main,false);
    await click(backX,backY);
    await verifyScreen(label+' return',main,true);
    console.log(label+' returned to main');
  }
  if (values['check-nested-menus']) await verifyServerAndProfileMenus(main);
  await click(490,240);
  const multiplayer = await verifyScreen('Multiplayer Options',main,false);
  if (values['check-latin']) await verifyLatinName();
  if (values['check-key-storage']) {
    await click(280,278);
    for (let i=0; i<30 && !await evaluate("!document.getElementById('keyPrivacy').hidden"); ++i)
      await delay(100);
    assert(await evaluate("!document.getElementById('keyPrivacy').hidden"));
    await evaluate(`(async () => {
      const vault = new PlayerKeyStore();
      if (await vault.load()) throw Error('A fresh profile is required for the key-menu test');
      await vault.save('menu-forget!invalid');
      document.getElementById('forgetPlayerKey').click();
    })()`);
    for (let i=0; i<30 && !await evaluate("document.getElementById('keyStorageStatus').textContent === 'Saved key removed.'"); ++i)
      await delay(100);
    assert.equal(await evaluate('new PlayerKeyStore().load()'), '');
    await key('Escape','Escape',27);
    await delay(300);
    assert(await evaluate("document.getElementById('keyPrivacy').hidden"));
    console.log('Retail key menu disclosed the relay and removed its stored test marker');
  }
  if (values['check-nested-menus']) {
    await key('Escape','Escape',27);
    await verifyScreen('Close Multiplayer Options',multiplayer,false,panelTitle);
    await verifySettingsNavigation(main,'Escape');
    await key('Escape','Escape',27);
    await verifyScreen('Close Options with Escape',main,true);
  }
  await verifySettingsNavigation(main, 'Back', {wheel:values['check-wheel']});
  if (values['check-key-storage']) {
    assert(await evaluate('(' + checkKeyStorage.toString() + ')()', 600000));
    console.log('Encrypted test marker round-tripped, persisted storage scanned, and key forgotten');
  }
  if (checkHost) {
    await click(466,300);
    await verifyScreen('Options return before hosting',main,true);
    if (values['check-wheel']) {
      await key('`','Backquote',192);
      await verifyScreen('Console before wheel check',main,false);
      for (const [button, command] of Object.entries(mouseBindings)) {
        await paste('/bind '+button+' '+command);
        await delay(250);
        await key('Enter','Enter',13,'\r');
        await delay(250);
      }
      await key('`','Backquote',192);
      await verifyScreen('Close console after wheel bindings',main,true);
    }
    if (values['check-fullscreen']) await enterFullscreen(main);
    await verifyHosting();
    if (values['check-demo']) await replayDemo(main);
    if (values['check-fullscreen']) {
      await evaluate('document.exitFullscreen()');
      await delay(4000);
      assert.equal(await savedFullscreen(), '1');
      console.log('Leaving fullscreen kept the archived video setting');
    }
  } else if (values['check-recommended']) {
    await verifyRecommended(main);
  } else {
    await click(466,300);
    await verifyScreen('Options return before Quit',main,true);
    const deferred = new URL('launcher.css?deferred='+tab.id,site).href;
    if (values['check-game-link']) {
      // export-begin: app
      if (values.edition === 'cod2x') await checkUpdateLink();
      // export-end
      await evaluate(`Module.openGameURL(${JSON.stringify(deferred)})`);
    }
    await click(470,314);
    await verifyScreen('Quit confirmation',main,false);
    if (values['check-quit-input']) await checkInputListeners(true);
    await click(404,179);
    for (let i=0; i<80 && !await evaluate("document.getElementById('msg').textContent === 'Game closed.'"); ++i)
      await delay(150);
    assert(await evaluate("document.getElementById('msg').textContent === 'Game closed.' && !document.getElementById('retry').hidden"));
    console.log('Confirmed retail Quit and restart control');
    if (values['check-quit-input']) await verifyQuitInput();
    if (values['check-game-link']) await checkDeferredLink(deferred);
  }
}

try {
  await runChecks();
} finally {
  socket.close();
  await fetch(new URL('/json/close/'+tab.id,debug));
}
