// Exercise the retail sound controls in an isolated Firefox over WebDriver BiDi.
import assert from 'node:assert/strict';
import {setTimeout as delay} from 'node:timers/promises';
import {parseArgs} from 'node:util';

const {values: {site, port, edition, 'check-host': checkHost}} = parseArgs({options: {
  'check-host': {type: 'boolean'},
  site: {type: 'string'}, port: {type: 'string'}, edition: {type: 'string', default: 'stock'},
}});
const url = new URL('cod2.html', site);
assert(['http:', 'https:'].includes(url.protocol) && ['127.0.0.1', 'localhost', '[::1]'].includes(url.hostname));
assert(['stock', 'cod2x'].includes(edition));
assert(/^\d+$/.test(port) && Number(port) > 0 && Number(port) <= 65535);

// The game registers SDL's callback synchronously. Read its output afterwards.
// Only return aggregate levels, never the sample buffers.
function observeOutput() {
  const create = AudioContext.prototype.createScriptProcessor;
  let context, channels;
  window.takeLevels = () => {
    const result = {state: context?.state, rate: context?.sampleRate, channels};
    channels = undefined;
    return result;
  };
  AudioContext.prototype.createScriptProcessor = function(...args) {
    const node = create.apply(this, args);
    context = this;
    queueMicrotask(() => node.addEventListener('audioprocess', ({outputBuffer}) => {
      channels ??= Array.from({length: outputBuffer.numberOfChannels}, () => ({frames: 0, nonzero: 0, peak: 0}));
      for (let i = 0; i < outputBuffer.numberOfChannels; i++) {
        const channel = channels[i];
        const data = outputBuffer.getChannelData(i);
        channel.frames += data.length;
        for (const sample of data) {
          if (sample !== 0) channel.nonzero++;
          channel.peak = Math.max(channel.peak, Math.abs(sample));
        }
      }
    }));
    return node;
  };
}

const socket = new WebSocket('ws://127.0.0.1:' + port + '/session');
await new Promise((resolve, reject) => {
  socket.onopen = resolve;
  socket.onerror = () => reject(Error('Cannot open Firefox BiDi on loopback'));
});

// Only one command is in flight at a time.
let sequence = 0, context;
function command(method, params = {}) {
  const id = ++sequence;
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => reject(Error(method + ' timed out')), 30000);
    socket.onmessage = ({data}) => {
      const message = JSON.parse(data);
      if (message.id !== id) return;
      clearTimeout(timer);
      if (message.type === 'error') reject(Error(method + ': ' + message.message));
      else resolve(message.result);
    };
    socket.send(JSON.stringify({id, method, params}));
  });
}

async function evaluate(expression) {
  const result = await command('script.evaluate', {
    target: {context}, awaitPromise: true, expression: '(async () => JSON.stringify(' + expression + '))()',
  });
  assert.equal(result.type, 'success', result.exceptionDetails?.text);
  return JSON.parse(result.result.value);
}

async function waitFor(expression, description, timeout = 180000) {
  const start = Date.now();
  do {
    if (await evaluate(expression)) return;
    await delay(250);
  } while (Date.now() - start < timeout);
  throw Error('Timed out waiting for ' + description);
}

// Coordinates use the same 800 x 396 menu reference as check_menu_navigation.
async function click(x, y) {
  await command('input.performActions', {context, actions: [{
    type: 'pointer', id: 'mouse', parameters: {pointerType: 'mouse'},
    actions: [
      {type: 'pointerMove', x: Math.round(x * 1.6), y: Math.round(y * 1.6)},
      {type: 'pause', duration: 80},
      {type: 'pointerDown', button: 0}, {type: 'pointerUp', button: 0},
    ],
  }]});
  await delay(800);
}

async function measure(label, audible, action) {
  await evaluate('window.takeLevels()');
  if (action) await action();
  await delay(1200);
  const levels = await evaluate('window.takeLevels()');
  console.log(label, JSON.stringify(levels));
  assert.equal(levels.state, 'running', label);
  assert.equal(levels.channels?.length, 2, label + ' needs stereo output');
  for (const {frames, nonzero, peak} of levels.channels) {
    assert(frames >= levels.rate / 2, label + ' needs at least half a second of samples');
    assert(Number.isFinite(peak), label + ' has invalid samples');
    if (audible) assert(nonzero > 0 && peak > 0, label + ' was silent');
    else assert.equal(nonzero, 0, label + ' produced unexpected sound');
  }
}

async function verifyMenu() {
  const music = edition === 'stock';
  const options = () => click(480, 264);
  await measure('Open Options', true, options);
  await click(483, 227); // Sound
  await measure('Sound menu', music);
  await click(302, 105); // Left end of Master Volume
  await measure('Master Volume at minimum', false);
  await click(466, 300); // Back
  await measure('Open Options muted', false, options);
  await click(483, 227);
  await click(380, 105); // Restore the fresh profile default
  await measure('Master Volume restored', music);
  await click(466, 300);
  await measure('Main menu', music);
  await measure('Open Options restored', true, options);
  await click(466, 300);
}

async function typeKeys(text) {
  const actions = [...text].flatMap(value => [
    {type: 'keyDown', value}, {type: 'keyUp', value}, {type: 'pause', duration: 40},
  ]);
  await command('input.performActions', {context, actions: [{type: 'key', id: 'keys', actions}]});
  await delay(800);
}

async function verifyMatch() {
  const relay = new URL(await evaluate('(await HostedAssets.manifest()).hostRelay'));
  assert(['ws:', 'wss:'].includes(relay.protocol) && ['127.0.0.1', 'localhost', '[::1]'].includes(relay.hostname));
  await evaluate(`(() => {
    const onState = Module.clientState;
    Module.clientState = state => {
      window.matchActive = state === 8;
      return onState(state);
    };
    return true;
  })()`);
  await click(480, 190); // Start New Server
  await click(600, 350); // Default Beltot game
  await waitFor('window.matchActive === true && Module.gameTransport.hosting', 'local match');
  await delay(1700);
  await measure('Beltot ambience', true);
  const enter = '\uE007';
  await typeKeys('`');
  await typeKeys('/snd_volume 0' + enter);
  await measure('Match muted', false);
  await typeKeys('/snd_volume 1' + enter);
  await measure('Match restored', true);
  await typeKeys('/disconnect' + enter);
  await waitFor('Module.gameTransport.socket === null', 'disconnect', 15000);
  await typeKeys('`');
  await click(400, 248); // Dismiss the disconnect notice
}

try {
  const {capabilities} = await command('session.new', {capabilities: {alwaysMatch: {}}});
  console.log(capabilities.browserName, capabilities.browserVersion, edition);
  ({context} = await command('browsingContext.create', {type: 'tab'}));
  await command('browsingContext.activate', {context});
  await command('script.addPreloadScript', {contexts: [context], functionDeclaration: observeOutput.toString()});
  await command('browsingContext.setViewport', {context, viewport: {width: 1280, height: 634}, devicePixelRatio: 1});
  await command('browsingContext.navigate', {context, url: url.href, wait: 'interactive'});
  await waitFor("document.getElementById('overlay').style.display === 'none'", 'main menu');
  await delay(1500);
  await verifyMenu();
  if (checkHost) await verifyMatch();
  await click(470, 314);
  await click(404, 179);
  await waitFor("document.getElementById('msg').textContent === 'Game closed.'", 'Quit', 15000);
  console.log('Quit reached');
} finally {
  if (context) await command('browsingContext.close', {context}).catch(() => {});
  socket.close();
}
