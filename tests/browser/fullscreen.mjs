// Exercise the actual shell listeners without a browser profile or game archives.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const html = readFileSync(new URL('../../src/web/shell.html', import.meta.url), 'utf8');
function section(start, end) {
  const a = html.indexOf(start), b = html.indexOf(end, a);
  assert(a >= 0 && b > a, 'Missing shell section '+start);
  return html.slice(a,b);
}
const input = section('const inputEvents =', 'const voiceInput =') + section('let gameWantsMouse', '// ---- emscripten Module');
const quit = section('gameQuit() {', 'archiveProgress:');

function shell(keyboard) {
  const button = {hidden:true}, calls = [];
  const canvas = Object.assign(new EventTarget(), {style:{}, focus() { document.activeElement = canvas; }});
  const document = Object.assign(new EventTarget(), {
    fullscreenEnabled:true, activeElement:canvas,
    getElementById(id) { return id === 'enterFullscreen' ? button : {}; },
    documentElement: {async requestFullscreen() { document.fullscreenElement = this; }},
    async exitFullscreen() {
      document.fullscreenElement = null;
      await Promise.resolve();
      document.dispatchEvent(new Event('fullscreenchange'));
    },
  });
  const Module = {
    _cod2_web_exit_fullscreen() { calls.push('game exit'); },
    _cod2_web_input_blur() { calls.push('blur'); },
  };
  const voiceInput = {resets:0, reset() { ++this.resets; }, input() {}};
  const scope = {
    AbortController, gameLaunch:null, canvas, document, Module, voiceInput, navigator:{keyboard}, window:new EventTarget(),
    overlay:{style:{display:'none'}}, started:true, failed:false,
    hostGeneration:0, disconnectPending:false, stopBackgroundClock() {}, transport:{close() {}}, showBar() {}, setMsg() {},
  };
  runInNewContext(input+'\nObject.assign(Module, {configureFullscreen, '+quit+'});', scope);
  Module.configureFullscreen(true);
  return {button, document, calls, Module, voiceInput, window:scope.window};
}

test('one Escape reaches SDL without cancelling the browser exit gesture', () => {
  const {document, Module} = shell();
  function press(key, repeat) {
    const event = Object.assign(new Event('keydown', {cancelable:true}), {key, repeat});
    let reachesSDL;
    // SDL listens on window after document capture.
    document.addEventListener('keydown', e => { reachesSDL = !e.cancelBubble; }, {once:true});
    document.dispatchEvent(event);
    assert.equal(event.defaultPrevented, false);
    return reachesSDL;
  }
  assert(press('Escape',false));
  assert(!press('Escape',true));
  assert(press('ArrowDown',true));
  Module.gameQuit();
  assert(press('Escape',true));
});

test('exiting fullscreen while running still updates the engine without Keyboard Lock', async () => {
  const {button, document, calls} = shell();
  await button.onclick();
  assert(document.fullscreenElement);
  await document.exitFullscreen();
  assert.deepEqual(calls, ['game exit']);
});

test('Quit releases the keyboard without calling the stopped game', async () => {
  const locks = [];
  const {button, Module, calls} = shell({
    async lock(keys) { locks.push(keys.join()); },
    unlock() { locks.push('unlock'); },
  });
  await button.onclick();
  Module.gameQuit();
  await Promise.resolve();
  assert.deepEqual(locks, ['Escape','unlock']);
  assert.deepEqual(calls, []);
});

test('Quit hides an unaccepted fullscreen request', () => {
  const {button, Module} = shell();
  assert(!button.hidden);
  Module.gameQuit();
  assert(button.hidden);
});

test('a late fullscreen grant after Quit cannot lock the keyboard', async () => {
  const {button, document, Module, calls} = shell({async lock() { calls.push('lock'); }});
  const pending = button.onclick();
  Module.gameQuit();
  await pending;
  assert.equal(document.fullscreenElement, null);
  assert.deepEqual(calls, []);
});

test('the game keeps focus when the browser declines Keyboard Lock', async () => {
  const {button, document} = shell({async lock() { throw Error('Unavailable'); }});
  const canvas = document.activeElement;
  document.activeElement = button;
  await button.onclick();
  assert(document.fullscreenElement && button.hidden);
  assert.equal(document.activeElement, canvas);
});

test('focus loss, hidden page, pointer release and Quit clear held voice input', () => {
  const {document,window,Module,voiceInput}=shell();
  window.dispatchEvent(new Event('blur'));
  assert.equal(voiceInput.resets,1);
  document.hidden=true;
  document.dispatchEvent(new Event('visibilitychange'));
  assert.equal(voiceInput.resets,2);
  document.dispatchEvent(new Event('pointerlockchange'));
  assert.equal(voiceInput.resets,3);
  Module.gameQuit();
  assert.equal(voiceInput.resets,4);
});

test('Quit detaches voice input for both keyboard and mouse', () => {
  const {window,Module,voiceInput}=shell();
  const events=[];
  voiceInput.input = (event,down) => events.push([event.type,down]);
  const send = () => {
    for (const type of ['keydown','keyup','mousedown','mouseup']) window.dispatchEvent(new Event(type));
  };
  send();
  assert.deepEqual(events,[['keydown',true],['keyup',false],['mousedown',true],['mouseup',false]]);
  Module.gameQuit();
  send();
  assert.equal(events.length,4);
});

test('publish canvas layout in CSS pixels through resizing and stop on exit', () => {
  const sizes = [], window = new EventTarget(), document = new EventTarget();
  let rect = {width:845.328125, height:634}, observer, stopped = false;
  const canvas = {style:{setProperty() {}}, getBoundingClientRect:() => rect};
  const source = section('let publishCanvasSize;', 'fitCanvas(canvas.width, canvas.height);');
  const inputEvents = new AbortController();
  const scope = {
    canvas, window, document, inputEvents,
    Module:{_cod2_web_canvas_size:(...size) => sizes.push(size)},
    ResizeObserver:class {
      constructor(fn) { observer = fn; }
      observe(target) { assert.equal(target,canvas); }
      disconnect() { stopped = true; }
    },
  };
  const fit = runInNewContext(source + 'watchCanvasSize(); fitCanvas', scope);
  rect = {width:800,height:600};
  window.dispatchEvent(new Event('resize'));
  rect = {width:1920,height:1080};
  document.dispatchEvent(new Event('fullscreenchange'));
  rect = {width:1440,height:1080};
  fit(800,600);
  rect = {width:606.65625,height:455};
  observer();
  inputEvents.abort();
  assert(stopped);
  window.dispatchEvent(new Event('resize'));
  document.dispatchEvent(new Event('fullscreenchange'));
  fit(1280,720);
  assert.deepEqual(sizes,[[845.328125,634],[800,600],[1920,1080],[1440,1080],[606.65625,455]]);
});
