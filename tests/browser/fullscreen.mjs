// Exercise the actual shell listeners without a browser profile or game archives.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const html = readFileSync(new URL('../../src/web/shell.html', import.meta.url), 'utf8');
const input = readFileSync(new URL('../../src/web/game_start.js', import.meta.url), 'utf8') + `
  const inputEvents = new AbortController();
  const controls = GameStart.installInput({
    canvas, signal:inputEvents.signal, voiceInput, startCard, engine:Module,
    get connectionState() { return connectionState; },
    get failed() { return failed; },
    acceptsGameInput:() => started && !failed && overlay.style.display === 'none',
    showHost() {++hostUpdates;}
  });
`;
const quit = 'gameQuit() { return GameStart.gameQuit(globalThis); }';
const failure = 'globalThis.inputEvents=inputEvents; const {startupError}=GameStart.gameFailure(globalThis);';

function shell(keyboard, userActivation, brave) {
  const button = {hidden:true}, calls = [], elements = {};
  const canvas = Object.assign(new EventTarget(), {style:{}, dataset:{}, focus() { document.activeElement = canvas; }});
  const timers = new Map();
  let click, release = () => {};
  canvas.addEventListener = (name, fn, options) => {
    if (name === 'pointerdown') click = fn;
    else if (name === 'pointerup') release = fn;
    else EventTarget.prototype.addEventListener.call(canvas,name,fn,options);
  };
  canvas.matches = selector => selector === ':hover';
  const document = Object.assign(new EventTarget(), {
    hasFocus:()=>true,
    fullscreenEnabled:true, activeElement:canvas,
    exitPointerLock() {
      document.pointerLockElement = null;
      queueMicrotask(() => document.dispatchEvent(new Event('pointerlockchange')));
    },
    getElementById(id) {
      return id === 'enterFullscreen' ? button : elements[id] ??= Object.assign(new EventTarget(), {hidden:true, focus() { document.activeElement = this; }});
    },
    documentElement: {async requestFullscreen() { document.fullscreenElement = this; }},
    async exitFullscreen() {
      document.fullscreenElement = null;
      await Promise.resolve();
      document.dispatchEvent(new Event('fullscreenchange'));
    },
  });
  let keydown, keyup;
  document.addEventListener = (name, fn, options) => {
    if (name === 'keydown' && options === true) keydown = fn;
    if (name === 'keyup' && options === true) keyup = fn;
    EventTarget.prototype.addEventListener.call(document, name, fn, options);
  };
  const Module = {
    _cod2_web_input_blur() { calls.push('blur'); },
    _cod2_web_escape() { calls.push('escape'); },
    _cod2_web_watch() { calls.push('watch'); },
  };
  const voiceInput = {resets:0, reset() { ++this.resets; }, input() {}};
  const frames = [];
  const scope = {
    requestAnimationFrame(fn) { frames.push(fn); },
    setTimeout(fn,ms) { timers.set(fn,ms); return fn; },
    clearTimeout(fn) { timers.delete(fn); },
    AbortController, gameLaunch:null, canvas, document, Module, voiceInput, navigator:{keyboard, userActivation, brave}, window:new EventTarget(),
    localServerRunning:false, gameCommand(line) { calls.push(line); },
    hostUpdates:0, startCard:{press() {}},
    overlay:{style:{display:'none'}}, started:true, failed:false,
    connectionState:8, hosting:{quit() {}}, connection:{pending:false, stopBackgroundClock() {}}, transport:{close() {}}, showBar() {}, setMsg() {},
  };
  const keyListeners = [];
  scope.window.addEventListener = (name, fn, options) => {
    if (name === 'keydown') keyListeners.push(options);
    EventTarget.prototype.addEventListener.call(scope.window, name, fn, options);
  };
  runInNewContext(input+failure+'\nObject.assign(Module, {...controls.callbacks, onAbort:startupError, '+quit+'});', scope);
  Module.configureFullscreen(true);
  return {keyListeners, button, document, calls, Module, voiceInput, window:scope.window, canvas, timers, click, release, keydown, keyup, frames, scope, elements};
}

test('the start card hears keys before they reach the game', () => {
  const {window,scope,keyListeners}=shell();
  assert.equal(keyListeners[0].capture, true);
  const heard=[];
  scope.startCard.press=event=>{heard.push(event.type);event.stopImmediatePropagation();};
  window.addEventListener('keydown',()=>heard.push('game'));
  window.dispatchEvent(new Event('keydown'));
  assert.deepEqual(heard,['keydown']);
});

test('the match panel follows every change of mouse capture', () => {
  const {scope,Module} = shell();
  assert.equal(scope.hostUpdates,0);
  Module.setGameMouseCapture(true,false);
  Module.setGameMouseCapture(false,false);
  assert.equal(scope.hostUpdates,2);
});

test('raw mouse requests unadjusted movement and falls back on refusal', async () => {
  for (const kind of ['supported','throw','promise','event']) {
    const {canvas,document,Module,click,timers}=shell();
    const calls=[];
    canvas.requestPointerLock = options => {
      calls.push(!!options?.unadjustedMovement);
      if (!options || kind==='supported') return Promise.resolve();
      if (kind==='throw') throw Error('unavailable');
      if (kind==='promise') return Promise.reject(Error('unavailable'));
    };
    Module.setGameMouseCapture(true,true);
    click({isTrusted:false});
    assert.deepEqual(calls,[]);
    click({isTrusted:true});
    if (kind==='event') document.dispatchEvent(new Event('pointerlockerror'));
    await Promise.resolve();
    assert.deepEqual(calls,kind==='supported'?[true]:[true,false]);
    assert.equal(timers.size,0);
  }
});

test('a raw mouse setting that changes during play asks again at once, and a refusal keeps the mouse', async () => {
  for (const kind of ['supported','throw','promise','event']) {
    const {canvas,document,Module,click,timers,calls:game}=shell();
    const calls=[];
    canvas.requestPointerLock = options => {
      calls.push(!!options?.unadjustedMovement);
      if (kind==='supported' || calls.length===1) {
        document.pointerLockElement=canvas;
        document.dispatchEvent(new Event('pointerlockchange'));
        return Promise.resolve();
      }
      document.dispatchEvent(new Event('pointerlockerror'));
      if (kind==='throw') throw Error('unavailable');
      if (kind==='promise') return Promise.reject(Error('unavailable'));
    };
    Module.setGameMouseCapture(true,false);
    click({isTrusted:true});
    Module.setGameMouseCapture(true,false);
    assert.deepEqual(calls,[false],'the same setting asks nothing');
    Module.setGameMouseCapture(true,true);
    await new Promise(setImmediate);
    assert.deepEqual(calls,[false,true],kind);
    assert.equal(document.pointerLockElement,canvas);
    Module.setGameMouseCapture(true,false);
    await new Promise(setImmediate);
    assert.deepEqual(calls,[false,true,false],kind);
    assert.equal(document.pointerLockElement,canvas);
    assert.equal(timers.size,0,'no second try, and no Escape for the game');
    assert.deepEqual(game,[]);
  }
});

test('a raw mouse setting that changes in a menu waits for the next capture', () => {
  const {canvas,document,Module,click}=shell();
  const calls=[];
  canvas.requestPointerLock = options => { calls.push(!!options?.unadjustedMovement); };
  Module.setGameMouseCapture(true,false);
  Module.setGameMouseCapture(true,true);
  assert.deepEqual(calls,[],'the mouse is free');
  document.pointerLockElement=canvas;
  Module.setGameMouseCapture(false,false);
  assert.deepEqual(calls,[],'the game gives the mouse back');
  document.pointerLockElement=null;
  Module.setGameMouseCapture(true,true);
  click({isTrusted:true});
  assert.deepEqual(calls,[true]);
});

test('free cursor movement after capture cannot turn the view while play wants the mouse', () => {
  const {canvas,document,window,Module}=shell();
  const move=(target=canvas,dx=0)=>{
    const event=new Event('mousemove');
    Object.defineProperties(event,{target:{value:target},movementX:{value:dx}});
    window.dispatchEvent(event);
    return event.cancelBubble;
  };
  const lock=element=>{
    document.pointerLockElement=element;
    document.dispatchEvent(new Event('pointerlockchange'));
  };
  Module.setGameMouseCapture(true,false);
  assert(!move(), 'preserve the fallback on a browser that has never captured');
  lock(canvas);
  assert(!move(canvas,850), 'keep fast captured movements');
  document.pointerLockElement=null;
  assert(move(), 'released before pointerlockchange');
  lock(null);
  assert(move(), 'released before the Options menu opens');
  assert(!move(document));
  Module.setGameMouseCapture(false,false);
  assert(!move(), 'the menu needs absolute cursor positions');
  Module.setGameMouseCapture(true,false);
  assert(move(canvas,180), 'resumed before the click to recapture');
  lock(canvas);
  assert(!move(canvas,1));
  assert(!move(canvas,850));
  lock(null);
  Module.gameQuit();
  assert(!move(), 'listener detached');
});

test('a single captured jump is ignored, but an abrupt flick reaches the canvas in order', () => {
  const {canvas,document,window,Module,scope}=shell();
  const delivered=[];
  scope.MouseEvent=class extends Event {
    constructor(type,init) {
      super(type);
      Object.defineProperties(this, {target:{value:canvas}, movementX:{value:init.movementX},
        movementY:{value:init.movementY},timeStamp:{value:init.timeStamp}});
    }
  };
  canvas.addEventListener('mousemove',e=>delivered.push([e.movementX,e.movementY]));
  const lock=element=>{
    document.pointerLockElement=element;
    document.dispatchEvent(new Event('pointerlockchange'));
  };
  function move([timeStamp,movementX,movementY]) {
    const event=new scope.MouseEvent('mousemove',{timeStamp,movementX,movementY});
    window.dispatchEvent(event);
    if (!event.cancelBubble) canvas.dispatchEvent(event);
  }
  Module.setGameMouseCapture(true,false);
  lock(canvas);
  // Chromium 156 on macOS, captured canvas. DevTools supplied the moves,
  // including the isolated 780 px fault. Times rounded to tenths of a ms.
  const recorded=[
    [86.9,4,0],[87.7,4,0],[91.7,-4,0],[107.3,4,0],[122.9,-4,0],[139.1,4,0],
    [157,780,0],[181.7,4,0],[194,4,0],[211.3,-4,0],[227.2,160,0],[244,-160,0],
    [260.6,0,2],[277.2,0,3],[435.9,0,3],[436.1,0,4],[439.5,0,-3],[461.5,0,3],
    [477.1,0,660],[494.3,0,-680],[510.4,0,4],
  ];
  recorded.forEach(move);
  assert.deepEqual(delivered,recorded.filter(([t])=>t!==157).map(row=>row.slice(1)));
  for (const row of [[700,1,0],[710,2,0],[720,-1,0],[730,-900,0]]) move(row);
  lock(null);
  lock(canvas);
  move([740,900,0]);
  assert.deepEqual(delivered.slice(-2),[[-1,0],[900,0]],'never carry a jump across captures');
  move([900,0,-800]);
  assert.deepEqual(delivered.at(-1),[0,-800],'no comparison after a pause');
});

test('the click to regain mouse capture does not also activate the primary binding', () => {
  for (const state of ['released','locked','menu','unsupported','synthetic']) {
    const {canvas,document,Module,click}=shell();
    let requests=0, prevented=0;
    if (state!=='unsupported') canvas.requestPointerLock=()=>{ requests++; };
    Module.setGameMouseCapture(state!=='menu',false);
    if (state==='locked') document.pointerLockElement=canvas;
    if (state==='released') document.activeElement=null;
    click({isTrusted:state!=='synthetic',button:0,pointerType:'mouse',preventDefault(){ prevented++; }});
    assert.equal(prevented,state==='released'?1:0,state);
    assert.equal(requests,state==='released'?1:0,state);
    if (state==='released') assert.equal(document.activeElement,canvas);
  }
});

test('the last menu click can capture the mouse when play starts on the next game frame', () => {
  for (const action of ['play','fake','other button','outside match','expired','blur','hidden','leave',
                        'escape','away','no focus','menu','disconnect','quit']) {
    const {canvas,document,window,Module,click,timers,scope}=shell();
    const requests=[];
    canvas.requestPointerLock = options => { requests.push(options?.unadjustedMovement); };
    if (action==='outside match') scope.connectionState=1;
    click({isTrusted:action!=='fake',button:action==='other button'?2:0,pointerType:'mouse'});
    assert.deepEqual(requests,[]);
    scope.connectionState=action==='disconnect'?0:8;
    if (action==='expired') {
      assert.equal(timers.size,1);
      for (const fn of [...timers.keys()]) { timers.delete(fn); fn(); }
    }
    if (action==='blur') window.dispatchEvent(new Event('blur'));
    if (action==='hidden') {
      document.hidden=true;
      document.dispatchEvent(new Event('visibilitychange'));
      document.hidden=false;
    }
    if (action==='leave') canvas.dispatchEvent(new Event('pointerleave'));
    if (action==='escape') document.dispatchEvent(Object.assign(new Event('keydown'),{key:'Escape'}));
    if (action==='away') canvas.matches=()=>false;
    if (action==='no focus') document.hasFocus=()=>false;
    if (action==='menu') Module.setGameMouseCapture(false,false);
    if (action==='quit') Module.gameQuit();
    Module.setGameMouseCapture(true,true);
    Module.setGameMouseCapture(true,false);
    assert.deepEqual(requests,action==='play'?[true]:[],action);
    assert.equal(timers.size,0,action);
  }
});

test('a refused spawn can use the trusted release of the same menu click', () => {
  for (const action of ['play','fake','other pointer','other button','menu','disconnect','blur','pending','early']) {
    const {canvas,document,window,Module,click,release,scope,timers}=shell();
    const mouse={isTrusted:true,button:0,pointerType:'mouse',pointerId:7};
    const requests=[];
    canvas.requestPointerLock = options => { requests.push(!!options?.unadjustedMovement); };
    click(mouse);
    if (action==='early') release(mouse);
    Module.setGameMouseCapture(true,true);
    if (action!=='pending') {
      document.dispatchEvent(new Event('pointerlockerror'));
      document.dispatchEvent(new Event('pointerlockerror'));
    }
    const before=requests.length;
    if (action==='menu') Module.setGameMouseCapture(false,false);
    if (action==='disconnect') scope.connectionState=0;
    if (action==='blur') window.dispatchEvent(new Event('blur'));
    if (action!=='early') release({...mouse, isTrusted:action!=='fake',
      button:action==='other button'?2:0, pointerId:action==='other pointer'?8:7});
    assert.equal(requests.length,before+Number(action==='play'),action);
    if (action==='play') {
      assert.deepEqual(requests,[true,false,true]);
      assert.equal(timers.size,0);
    }
  }
});

test('a quick spawn can capture on the first movement key without consuming it', () => {
  for (const action of ['walk','early','arrow','rebound','keypad','keyboard','blur','menu','hidden','escape','leave','disconnect',
                        'other key','former binding','repeat','shortcut','fake','other target','no focus','no selection','pending']) {
    const {scope,canvas,document,window,Module,click,release,keydown,timers}=shell();
    let requests=0;
    canvas.requestPointerLock=()=>{ ++requests; };
    const mouse={button:0,pointerId:7,pointerType:'mouse',isTrusted:true};
    if (action==='keyboard') keydown({key:'1',isTrusted:true,target:canvas});
    else if (action!=='no selection') { click(mouse); release(mouse); }
    const movement = new Uint8Array(256);
    movement[37] = movement[73] = movement[104] = 1; // Left, I and keypad 8.
    if (action !== 'former binding') movement[87] = 1;
    Module.setGameMouseCapture(true,false,movement);
    if (action!=='pending') document.dispatchEvent(new Event('pointerlockerror'));
    if (action!=='early' && action!=='pending') {
      for (const fn of [...timers.keys()]) { timers.delete(fn); fn(); }
      document.dispatchEvent(new Event('pointerlockerror'));
    }
    if (action==='blur') window.dispatchEvent(new Event('blur'));
    if (action==='menu') Module.setGameMouseCapture(false,false);
    if (action==='hidden') document.hidden=true;
    if (action==='escape') keydown({key:'Escape',target:canvas,isTrusted:true});
    if (action==='leave') canvas.dispatchEvent(new Event('pointerleave'));
    if (action==='disconnect') scope.connectionState=0;
    if (action==='no focus') document.activeElement=null;
    const before=requests;
    const [code,keyCode,key,location]=({
      'other key':['KeyT',84,'t'], arrow:['ArrowLeft',37,'ArrowLeft'],
      rebound:['KeyI',73,'i'], keypad:['Numpad8',38,'ArrowUp',3]
    })[action] || ['KeyW',87,'w'];
    const move={code,keyCode,key,location,isTrusted:action!=='fake',ctrlKey:action==='shortcut',
      repeat:action==='repeat',target:action==='other target'?window:canvas};
    keydown(move);
    keydown(move);
    assert.equal(requests-before,Number(['walk','early','arrow','rebound','keypad','keyboard'].includes(action)),action);
    assert.equal(timers.size,0,action);
  }
});

test('a slow spawn can use the original menu gesture only while it is still active', () => {
  for (const action of ['mouse','key','expired','consumed','unsupported','blur','escape','leave','hidden']) {
    const {scope,Module,canvas,document,window,click,keydown,timers}=shell();
    let locks=0;
    canvas.requestPointerLock=()=>{ ++locks; };
    if (action!=='unsupported') scope.navigator.userActivation={isActive:true};
    if (action==='key') keydown({key:'4',target:canvas,isTrusted:true});
    else click({button:0,pointerType:'mouse',isTrusted:true});
    for (const [fn,ms] of [...timers]) {
      if (ms <= (action==='expired' ? 5100 : 2275)) {
        timers.delete(fn);
        fn();
      }
    }
    if (action==='consumed') scope.navigator.userActivation.isActive=false;
    if (action==='blur') window.dispatchEvent(new Event('blur'));
    if (action==='escape') keydown({key:'Escape',target:canvas,isTrusted:true});
    if (action==='leave') canvas.dispatchEvent(new Event('pointerleave'));
    if (action==='hidden') {
      document.hidden=true;
      document.dispatchEvent(new Event('visibilitychange'));
      document.hidden=false;
    }
    assert.equal(locks,0);
    Module.setGameMouseCapture(true,false);
    Module.setGameMouseCapture(true,true);
    assert.equal(locks,Number(action==='mouse'||action==='key'),action);
    assert.equal(timers.size,0);
  }
});

test('a keyboard menu selection can capture only when the game enters play', () => {
  for (const [changes, allowed] of [
    [{}, true], [{key:'Enter'}, true], [{key:'w'}, false], [{key:'Escape'}, false],
    [{target:null}, false], [{repeat:true}, false], [{isTrusted:false}, false],
    [{ctrlKey:true}, false], [{metaKey:true}, false], [{altKey:true}, false],
    [{shiftKey:true}, false], [{isComposing:true}, false],
  ]) {
    const {canvas, keydown, Module, timers}=shell();
    let requests=0;
    canvas.requestPointerLock = () => { ++requests; };
    keydown({key:'4', target:canvas, isTrusted:true, ...changes});
    assert.equal(requests, 0);
    Module.setGameMouseCapture(true, false);
    assert.equal(requests, Number(allowed), JSON.stringify(changes));
    assert.equal(timers.size, 0);
  }
});

test('a keyboard spawn can capture before the first mouse movement while the canvas keeps focus', () => {
  for (const action of ['number','enter','leave','change focus','blur','menu','escape','inactive']) {
    const {scope,canvas,document,window,keydown,Module,timers}=shell();
    canvas.matches=()=>false;
    scope.navigator.userActivation={isActive:true};
    let requests=0;
    canvas.requestPointerLock=()=>{ ++requests; };
    keydown({key:action==='enter'?'Enter':'1',target:canvas,isTrusted:true});
    assert.equal(requests,0);
    if (action==='leave') canvas.dispatchEvent(new Event('pointerleave'));
    if (action==='change focus') document.activeElement=null;
    if (action==='blur') window.dispatchEvent(new Event('blur'));
    if (action==='menu') Module.setGameMouseCapture(false,false);
    if (action==='escape') keydown({key:'Escape',target:canvas,isTrusted:true});
    if (action==='inactive') scope.navigator.userActivation.isActive=false;
    Module.setGameMouseCapture(true,false);
    Module.setGameMouseCapture(true,false);
    assert.equal(requests,Number(action==='number'||action==='enter'),action);
    assert.equal(timers.size,0);
  }
});

test('closing the console restores mouse look only when play resumes', () => {
  for (const action of ['resume','layout','shift','menu','blur','away','hidden','expired']) {
    const {canvas,document,window,Module,keydown,timers}=shell();
    let requests=0;
    canvas.requestPointerLock = () => { ++requests; };
    Module.setGameMouseCapture(true, false);
    const toggle = () => keydown({key:action==='layout'?'Dead':'`',code:'Backquote',
      target:canvas, isTrusted:true, shiftKey:action==='shift'});
    toggle();
    Module.setGameMouseCapture(false, false);
    assert.equal(timers.size, 0);
    toggle();
    assert.equal(requests, 0);
    if (action==='menu') Module.setGameMouseCapture(false, false);
    if (action==='blur') window.dispatchEvent(new Event('blur'));
    if (action==='away') canvas.matches=()=>false;
    if (action==='hidden') {
      document.hidden=true;
      document.dispatchEvent(new Event('visibilitychange'));
      document.hidden=false;
    }
    if (action==='expired') {
      for (const fn of [...timers.keys()]) { timers.delete(fn); fn(); }
    }
    Module.setGameMouseCapture(true, false);
    assert.equal(requests, Number(action==='resume'||action==='layout'), action);
    assert.equal(timers.size, 0);
  }
});

test('a keyboard spawn retains focus through a browser capture cooldown', async () => {
  for (const action of ['retry','change focus','blur','menu','hidden','leave','escape','expired']) {
    const {scope,canvas,document,window,keydown,Module,timers}=shell();
    canvas.matches=()=>false;
    scope.navigator.userActivation={isActive:true};
    const requests=[];
    canvas.requestPointerLock=options=>{
      requests.push(options?.unadjustedMovement ?? false);
      return Promise.reject(Error('cooldown'));
    };
    keydown({key:'1',target:canvas,isTrusted:true});
    Module.setGameMouseCapture(true,true);
    await Promise.resolve();
    await Promise.resolve();
    assert.deepEqual(requests,[true,false]);
    assert.deepEqual([...timers.values()],[1100]);
    if (action==='change focus') document.activeElement=null;
    if (action==='blur') window.dispatchEvent(new Event('blur'));
    if (action==='menu') Module.setGameMouseCapture(false,true);
    if (action==='hidden') document.hidden=true;
    if (action==='leave') canvas.dispatchEvent(new Event('pointerleave'));
    if (action==='escape') keydown({key:'Escape',target:canvas,isTrusted:true});
    if (action==='expired') scope.navigator.userActivation.isActive=false;
    for (const fn of [...timers.keys()]) { timers.delete(fn); fn(); }
    await Promise.resolve();
    await Promise.resolve();
    assert.deepEqual(requests,action==='retry'?[true,false,true,false]:[true,false],action);
    assert.equal(timers.size,0);
  }
});

test('plain capture retries once after Escape and only while the player still wants it', async () => {
  for (const action of ['retry','leave','blur','menu','quit','away','success']) {
    const {canvas,document,Module,window,click,timers}=shell();
    let requests=0;
    canvas.requestPointerLock = (...args) => {
      assert.equal(args.length,0);
      requests++;
      return Promise.reject(Error('cooldown'));
    };
    Module.setGameMouseCapture(true,false);
    click({isTrusted:true});
    await Promise.resolve();
    assert.equal(requests,1);
    assert.deepEqual([...timers.values()],[1100]);
    if (action==='leave') canvas.dispatchEvent(new Event('pointerleave'));
    if (action==='blur') window.dispatchEvent(new Event('blur'));
    if (action==='menu') Module.setGameMouseCapture(false,false);
    if (action==='quit') Module.gameQuit();
    if (action==='away') canvas.matches=()=>false;
    if (action==='success') {
      document.pointerLockElement=canvas;
      document.dispatchEvent(new Event('pointerlockchange'));
    }
    for (const fn of [...timers.keys()]) { timers.delete(fn); fn(); }
    await Promise.resolve();
    assert.equal(requests,action==='retry'?2:1,action);
    assert.equal(timers.size,0);
  }
});

test('tab changes can drop pointer lock before blur without opening the game menu', () => {
  for (const action of ['unlock','blur','hidden','unfocused','relock','key','quit']) {
    const {canvas, document, Module, window, timers, calls} = shell();
    Module.setGameMouseCapture(true, false);
    function lock(value) {
      document.pointerLockElement = value;
      document.dispatchEvent(new Event('pointerlockchange'));
    }
    lock(canvas);
    lock(null);
    if (action === 'blur') window.dispatchEvent(new Event('blur'));
    if (action === 'hidden') {
      document.hidden = true;
      document.dispatchEvent(new Event('visibilitychange'));
      document.hidden = false;
    }
    if (action === 'unfocused') document.hasFocus = () => false;
    if (action === 'relock') lock(canvas);
    if (action === 'key') {
      for (const type of ['keydown', 'keyup'])
        document.dispatchEvent(Object.assign(new Event(type), {key:'Escape'}));
    }
    if (action === 'quit') Module.gameQuit();
    for (const fn of [...timers.keys()]) fn();
    assert.equal(calls.filter(c => c === 'escape').length, action === 'unlock' ? 1 : 0, action);
    if (action === 'blur' || action === 'hidden') assert(calls.includes('blur'));
  }
});

test('a trusted Escape release alone opens Options only once in focused, captured play', () => {
  for (const action of ['release','keydown','blur','hidden','unfocused','menu','fake','other','unlocked','quit']) {
    const {canvas,document,window,Module,keydown,keyup,calls} = shell();
    Module.setGameMouseCapture(true,false);
    document.pointerLockElement = canvas;
    document.dispatchEvent(new Event('pointerlockchange'));
    const event = {key:'Escape',isTrusted:action!=='fake',target:action==='other'?window:canvas};
    if (action==='keydown') keydown(event);
    if (action==='blur') window.dispatchEvent(new Event('blur'));
    if (action==='hidden') document.hidden=true;
    if (action==='unfocused') document.hasFocus=()=>false;
    if (action==='menu') Module.setGameMouseCapture(false,false);
    if (action==='unlocked') document.pointerLockElement=null;
    if (action==='quit') Module.gameQuit();
    keyup(event);
    keyup(event);
    assert.equal(calls.filter(c=>c==='escape').length,Number(action==='release'),action);
  }
});

test('a normal Escape closing Options can recapture on a bound movement key without a click', () => {
  for (const action of ['resume','blur','menu','expired','fake','repeat','shortcut','other','disconnected']) {
    const {canvas,window,Module,keydown,keyup,timers,scope} = shell();
    let requests=0;
    canvas.requestPointerLock=()=>{ ++requests; };
    const escape={key:'Escape',target:action==='other'?window:canvas,isTrusted:action!=='fake',
      repeat:action==='repeat',ctrlKey:action==='shortcut',stopPropagation(){}};
    keydown(escape);
    keyup(escape);
    if (action==='blur') window.dispatchEvent(new Event('blur'));
    if (action==='expired') for (const fn of timers.keys()) fn();
    if (action==='disconnected') scope.connectionState=0;
    Module.setGameMouseCapture(true,false,{73:true});
    if (action==='menu') Module.setGameMouseCapture(false,false);
    keydown({key:'w',keyCode:87,target:canvas,isTrusted:true});
    assert.equal(requests,0);
    keydown({key:'i',keyCode:73,target:canvas,isTrusted:true});
    assert.equal(requests,Number(action==='resume'),action);
  }
});

test('holding Escape to close Options preserves movement capture before and after the game resumes', () => {
  for (const phase of ['closing', 'playing', 'blurred']) {
    const {canvas, window, Module, keydown, keyup} = shell();
    let requests = 0;
    canvas.requestPointerLock = () => { ++requests; };
    const escape = {key:'Escape', target:canvas, isTrusted:true};
    const resume = () => Module.setGameMouseCapture(true, false, {87:true});
    keydown(escape);
    if (phase !== 'closing') resume();
    if (phase === 'blurred') window.dispatchEvent(new Event('blur'));
    for (let i = 0; i < 3; ++i)
      keydown({...escape, repeat:true, stopPropagation() {}});
    if (phase === 'closing') resume();
    keyup(escape);
    assert.equal(requests, 0);
    keydown({key:'w', keyCode:87, target:canvas, isTrusted:true});
    assert.equal(requests, Number(phase !== 'blurred'), phase);
  }
});

test('a second Safari Escape can leave fullscreen and return from Options to mouse look', async () => {
  for (const action of ['resume','normal','blur','hidden','untrusted','other','quit','disconnected','focus','windowed']) {
    const {button,canvas,document,window,Module,keydown,keyup,calls,scope} = shell();
    if (action !== 'windowed') await button.onclick();
    Module.setGameMouseCapture(true,false);
    document.pointerLockElement = canvas;
    document.dispatchEvent(new Event('pointerlockchange'));
    const event = {key:'Escape',target:canvas,isTrusted:true};
    keyup(event);
    Module.setGameMouseCapture(false,false);
    await Promise.resolve();
    assert.deepEqual(calls, ['escape']);
    if (action==='normal') keydown(event);
    if (action==='blur') window.dispatchEvent(new Event('blur'));
    if (action==='hidden') document.hidden=true;
    if (action==='untrusted') event.isTrusted=false;
    if (action==='other') event.target=window;
    if (action==='quit') Module.gameQuit();
    if (action==='disconnected') scope.connectionState=0;
    if (action==='focus') document.activeElement=null;
    keyup(event);
    keyup(event);
    assert.equal(calls.filter(c=>c==='escape').length, action==='resume'?2:1, action);
    if (action!=='resume') continue;
    let captures=0;
    canvas.requestPointerLock=()=>{ ++captures; };
    Module.setGameMouseCapture(true,false,{73:true});
    window.dispatchEvent(new Event('blur'));
    await document.exitFullscreen();
    const move = keyCode=>keydown({key:String.fromCharCode(keyCode),target:canvas,keyCode,isTrusted:true});
    move(87);
    assert.equal(captures,0);
    move(73);
    assert.equal(captures,1);
    move(73);
    assert.equal(captures,1);
  }
});

test('exiting fullscreen in Options refreshes the hidden cursor without another pointer unlock', async () => {
  const {button,document,canvas,frames,timers,Module} = shell();
  await button.onclick();
  await document.exitFullscreen();
  assert.equal(canvas.dataset.unlocking,'');
  frames.shift()();
  const [reset]=[...timers].find(([,delay])=>delay>100);
  reset();
  assert.equal(canvas.dataset.unlocking,undefined);
  await button.onclick();
  Module.gameQuit();
  await Promise.resolve();
  assert.equal(canvas.dataset.unlocking,undefined);
});

test('release refreshes a hidden cursor through the unlock transition without a mouse move', () => {
  const {canvas,document,Module,frames,timers} = shell();
  Module.setGameMouseCapture(true,false);
  document.pointerLockElement=canvas;
  document.dispatchEvent(new Event('pointerlockchange'));
  assert.equal(canvas.dataset.unlocking,undefined);
  document.pointerLockElement=null;
  document.dispatchEvent(new Event('pointerlockchange'));
  assert.equal(canvas.dataset.unlocking,'');
  frames.shift()();
  assert.equal(canvas.dataset.unlocking,'');
  const [reset,ms]=[...timers].find(([,delay])=>delay>100);
  assert(ms<=500);
  reset();
  assert.equal(canvas.dataset.unlocking,undefined);
});

test('Escape consumed by the browser can resume mouse look after a quick message closes', () => {
  for (const action of ['quick', 'options', 'blur', 'hidden', 'disconnected']) {
    const {canvas, document, Module, window, timers, calls, keydown, scope} = shell();
    let requests = 0;
    canvas.requestPointerLock = () => { ++requests; };
    Module.setGameMouseCapture(true, false, {73:true});
    document.pointerLockElement = canvas;
    document.dispatchEvent(new Event('pointerlockchange'));
    document.pointerLockElement = null;
    document.dispatchEvent(new Event('pointerlockchange'));
    for (const [fn, ms] of [...timers]) {
      if (ms <= 20) fn();
    }
    assert.deepEqual(calls, ['escape']);
    // Quick messages leave the worker's capture request on throughout.
    if (action === 'options') Module.setGameMouseCapture(false, false);
    if (action === 'blur') window.dispatchEvent(new Event('blur'));
    if (action === 'hidden') document.hidden = true;
    if (action === 'disconnected') scope.connectionState = 0;
    keydown({key:'w', keyCode:87, target:canvas, isTrusted:true});
    assert.equal(requests, 0);
    keydown({key:'i', keyCode:73, target:canvas, isTrusted:true});
    assert.equal(requests, Number(action === 'quick'), action);
  }
});

test('a queued timer before Chrome reports blur must not inject Escape', () => {
  for (const switchTabs of [true, false]) {
    const {canvas, document, Module, window, timers, calls} = shell();
    Module.setGameMouseCapture(true, false);
    document.pointerLockElement = canvas;
    document.dispatchEvent(new Event('pointerlockchange'));
    document.pointerLockElement = null;
    document.dispatchEvent(new Event('pointerlockchange'));
    // A zero-delay task can run while the old tab still reports focus.
    for (const [fn, ms] of [...timers]) {
      if (ms <= 1) {
        timers.delete(fn);
        fn();
      }
    }
    if (switchTabs) window.dispatchEvent(new Event('blur'));
    for (const [fn, ms] of timers) {
      assert(ms <= 20, 'Focused unlock should respond within 20 ms');
      fn();
    }
    assert.deepEqual(calls, switchTabs ? ['blur'] : ['escape']);
  }
});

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

test('a runtime abort frees the pointer and keyboard for Reload without a subsequent Quit', async () => {
  const {button, canvas, document, Module, calls} = shell({unlock() { calls.push('unlock'); }});
  await button.onclick();
  Module.setGameMouseCapture(true, true);
  document.pointerLockElement = canvas;
  document.dispatchEvent(new Event('pointerlockchange'));
  Module.onAbort('Game stopped unexpectedly');
  await Promise.resolve();
  assert.equal(document.pointerLockElement, null);
  assert.equal(document.fullscreenElement, null);
  assert(button.hidden);
  assert.deepEqual(calls, ['unlock']);
});

test('the picture takes the true size of the display once full screen is on, wherever the game is', async () => {
  const told = {width:1440, height:900}, real = {innerWidth:1728, innerHeight:1080, devicePixelRatio:2};
  // What the renderer does when it makes a picture: Native before full screen takes the screen's own word.
  const make = (page, native = true) => {
    page.Module.toldWidth = native && !page.document.fullscreenElement ? told.width * 2 : 0;
    page.Module.toldHeight = told.height * 2;
    page.Module.configureFullscreen(true);
  };
  const open = ({brave, size = real, native = true, state = 0, hosting = false} = {}) => {
    const page = shell(undefined, undefined, brave);
    Object.assign(page.window, size);
    let looks = [];
    page.scope.setTimeout = (fn, ms) => { looks.push({fn, ms}); return looks.at(-1); };
    page.scope.clearTimeout = timer => { looks = looks.filter(one => one !== timer); };
    page.scope.connectionState = state;
    page.scope.localServerRunning = hosting;
    page.Module._cod2_web_fit_display = () => page.calls.push('fit');
    make(page, native);
    return {...page, fits:() => page.calls.filter(call => call === 'fit').length, wait() {
      const due = looks.filter(({ms}) => ms === 500);
      looks = [];
      due.forEach(({fn}) => fn());
      return due.length;
    }, async grant() {
      await page.button.onclick();
      page.document.dispatchEvent(new Event('fullscreenchange'));
    }};
  };
  // The menu, on the way into a match, in one, and in one that this tab hosts. A start of the renderer is never asked for.
  for (const where of [{state:0}, {state:6}, {state:8}, {state:8, hosting:true}, {state:8, brave:{}}]) {
    const page = open(where);
    page.window.dispatchEvent(new Event('resize'));
    assert.equal(page.wait(), 0, 'nothing before full screen');
    await page.grant();
    page.window.dispatchEvent(new Event('resize'));
    assert.equal(page.wait(), 1, 'one look, however often the page changes its size');
    assert.equal(page.fits(), 1);
    page.window.dispatchEvent(new Event('resize'));
    page.wait();
    await page.document.exitFullscreen();
    page.wait();
    assert.equal(page.fits(), 1, 'never twice, and not for leaving');
    assert(!page.calls.includes('vid_restart'));
  }
  for (const [why, options] of Object.entries({'the word was right':{size:{innerWidth:1440, innerHeight:900, devicePixelRatio:2}},
    'a size of the player\u2019s own':{native:false}})) {
    const page = open(options);
    await page.grant();
    page.wait();
    assert.equal(page.fits(), 0, why);
  }
  // Full screen was left before the look, or the game closed.
  const left = open();
  await left.grant();
  await left.document.exitFullscreen();
  left.wait();
  const closed = open();
  await closed.grant();
  closed.Module.gameQuit();
  closed.wait();
  assert.deepEqual([left.fits(), closed.fits()], [0, 0]);
});

// The browser's side of the mouse and of full screen, as the page hears it.
const mouse = ({document, canvas}, taken) => {
  document.pointerLockElement = taken ? canvas : null;
  document.dispatchEvent(new Event('pointerlockchange'));
};
const grant = async page => {
  await page.button.onclick();
  page.document.dispatchEvent(new Event('fullscreenchange'));
};

// A press as the browser reports it: the canvas hears it first, then the page. `taken` is what the game does between.
const press = async (page, {down = page.canvas, up = down, button = 0, isTrusted = true, pointerType = 'mouse', taken = () => {}} = {}) => {
  const send = (type, target, heard) => {
    const event = new Event(type);
    Object.defineProperties(event, Object.fromEntries(Object.entries({target, button, isTrusted, pointerType, pointerId:7}).map(([name, value]) => [name, {value}])));
    if (target === page.canvas) heard(event);
    page.window.dispatchEvent(event);
  };
  send('pointerdown', down, page.click);
  await new Promise(setImmediate);
  taken();
  await new Promise(setImmediate);
  send('pointerup', up, page.release);
  await new Promise(setImmediate);
};
const type = async (page, key, values = {}) => {
  const event = new Event('keydown');
  const all = {key, code:'', keyCode:key.toUpperCase().charCodeAt(0), target:page.canvas, isTrusted:true, ...values};
  Object.defineProperties(event, Object.fromEntries(Object.entries(all).map(([name, value]) => [name, {value}])));
  page.keydown(event);
  page.window.dispatchEvent(event);
  await new Promise(setImmediate);
};
const isFull = ({document}) => !!document.fullscreenElement;
/** The 250 ms and 1100 ms waits that are due. */
const wait = async (page, ms = 250) => {
  for (const [fn, due] of [...page.timers]) if (due === ms) { page.timers.delete(fn); fn(); }
  await new Promise(setImmediate);
};
// The browser: one gesture, which full screen uses up and the mouse needs, and what each asked in turn.
function browser(options = {}) {
  const page = shell(undefined, {isActive:false, hasBeenActive:true}, options.brave), asked = [];
  const {activation = page.scope.navigator.userActivation, canvas, document} = {...page};
  page.scope.connectionState = options.state ?? 8;
  document.body = new EventTarget();
  for (const name of ['pointerdown', 'keydown']) page.window.addEventListener(name, () => { activation.isActive = true; }, {capture:true});
  const {click, keydown} = page;
  Object.assign(page, {click:event => { activation.isActive = true; click(event); }, keydown:event => { if (event.key !== 'Escape') activation.isActive = true; keydown(event); }});
  canvas.requestPointerLock = async () => {
    asked.push('mouse');
    await options.mouseAnswer;
    if (!activation.isActive || options.mouseRefused) throw Error('gesture');
    document.pointerLockElement = canvas;
    document.dispatchEvent(new Event('pointerlockchange'));
  };
  document.documentElement.requestFullscreen = async () => {
    asked.push('screen');
    if (!activation.isActive || options.refused) throw Error('refused');
    activation.isActive = false;
    await options.screenAnswer;
    if (options.freesMouse) mouse(page, false);
    document.fullscreenElement = document.documentElement;
    document.dispatchEvent(new Event('fullscreenchange'));
  };
  return {...page, asked, options, activation};
}

test('the first click or key in the game goes full screen, and the button is never shown', async () => {
  for (const state of [0, 8]) for (const gesture of [press, page => type(page, 'w'), page => type(page, ' '),
    page => press(page, {pointerType:'touch'})]) {
    const page = browser({state});
    assert.equal(page.button.hidden, true);
    await gesture(page);
    await wait(page);
    assert.equal(isFull(page), true);
    assert.deepEqual(page.asked, ['screen']);
    await gesture(page);
    assert.deepEqual(page.asked, ['screen'], 'once');
    assert.equal(page.button.hidden, true);
    assert.deepEqual([page.calls, [...page.timers.values()].includes(250)], [[], false]);
  }
});

test('what is no press in the game asks for nothing', async () => {
  const other = new EventTarget();
  for (const [why, gesture] of Object.entries({
    'another button':page => press(page, {button:2}), 'not the player':page => press(page, {isTrusted:false}),
    'the page\u2019s own control':page => press(page, {down:other}), 'let go elsewhere':page => press(page, {up:other}),
    'begun elsewhere':page => press(page, {down:other, up:page.canvas}),
    'Esc':page => type(page, 'Escape'), 'F11':page => type(page, 'F11'), 'F5':page => type(page, 'F5'),
    'a shortcut':page => type(page, 't', {ctrlKey:true}), 'a Mac shortcut':page => type(page, 't', {metaKey:true}),
    'Alt':page => type(page, 'Tab', {altKey:true}), 'a held key':page => type(page, 'w', {repeat:true}),
    'the page itself':page => type(page, 'w', {target:page.document.body}), 'typing in a field of the page':page => type(page, 'w', {target:other}), 'a script\u2019s key':page => type(page, 'w', {isTrusted:false}),
    'the start card':page => { page.scope.startCard.active = true; return type(page, 'w'); },
    'the loading panel':page => { page.scope.overlay.style.display = 'grid'; return press(page); },
    'set to a tab':page => { page.Module.configureFullscreen(false); return press(page); },
    'no full screen here':page => { page.document.fullscreenEnabled = false; return press(page); },
  })) {
    const page = browser();
    await gesture(page);
    await wait(page);
    assert.deepEqual([page.asked.includes('screen'), isFull(page), page.button.hidden], [false, false, true], why);
  }
});

test('a click into the match takes the mouse first and then the screen', async () => {
  const page = browser();
  page.Module.setGameMouseCapture(true, false);
  await press(page);
  assert.deepEqual(page.asked, ['mouse', 'screen']);
  assert.deepEqual([page.document.pointerLockElement, isFull(page)], [page.canvas, true]);
  // A key in play that is no movement does the same.
  const key = browser();
  key.Module.setGameMouseCapture(true, false, {87:true});
  await type(key, 'r');
  assert.deepEqual([key.asked, key.document.pointerLockElement, isFull(key)], [['mouse', 'screen'], key.canvas, true]);
  // The browser takes its time over the mouse.
  const answer = Promise.withResolvers(), slow = browser({mouseAnswer:answer.promise});
  slow.Module.setGameMouseCapture(true, false);
  await press(slow);
  await wait(slow);
  assert.deepEqual(slow.asked, ['mouse']);
  answer.resolve();
  await new Promise(setImmediate);
  assert.deepEqual([slow.asked, isFull(slow)], [['mouse', 'screen'], true]);
  // With the game set to the tab only a click takes the mouse, as before.
  const tab = browser();
  tab.Module.configureFullscreen(false);
  tab.Module.setGameMouseCapture(true, false, {87:true});
  await type(tab, 'r');
  assert.deepEqual(tab.asked, []);
  // The mouse is refused: full screen all the same, and a movement key gets the mouse.
  const refused = browser({mouseRefused:true});
  refused.Module.setGameMouseCapture(true, false, {87:true});
  await press(refused);
  await wait(refused);
  assert.equal(isFull(refused), false, 'one more try for the mouse is due');
  await wait(refused, 1100);
  await wait(refused);
  assert.equal(isFull(refused), true);
  refused.options.mouseRefused = false;
  await type(refused, 'w');
  assert.equal(refused.document.pointerLockElement, refused.canvas);
});

test('a menu row that starts play gets the mouse and the screen from its one click', async () => {
  for (const gesture of [press, (page, {taken}) => type(page, 'Enter').then(taken).then(() => new Promise(setImmediate))]) {
    const page = browser();
    await gesture(page, {taken:() => page.Module.setGameMouseCapture(true, false)});
    await wait(page);
    assert.deepEqual([page.asked, isFull(page), page.document.pointerLockElement], [['mouse', 'screen'], true, page.canvas]);
  }
  // The mouse is refused twice.
  const refused = browser({mouseRefused:true});
  await type(refused, 'Enter');
  refused.Module.setGameMouseCapture(true, false);
  await new Promise(setImmediate);
  await wait(refused, 1100);
  await wait(refused);
  assert.deepEqual([refused.asked, isFull(refused)], [['mouse', 'mouse', 'screen'], true]);
  // A row that opens another menu: the screen after a moment.
  const menu = browser();
  await press(menu);
  assert.equal(isFull(menu), false);
  await wait(menu);
  assert.deepEqual([menu.asked, isFull(menu)], [['screen'], true]);
  // A match that answers later than that: the page still asks for the mouse, and a movement key gets it if refused.
  for (const [allowed, captured] of [[true, true], [false, false]]) {
    const late = browser();
    await press(late);
    await wait(late);
    if (allowed) late.activation.isActive = true;
    late.Module.setGameMouseCapture(true, false, {87:true});
    await new Promise(setImmediate);
    assert.equal(!!late.document.pointerLockElement, captured);
    await type(late, 'w');
    assert.equal(late.document.pointerLockElement, late.canvas);
  }
});

test('after Esc the next click or key brings full screen back, every time, without a restart of the picture', async () => {
  const page = browser({brave:{}}), {document, Module} = page;
  const esc = async () => {
    Module.setGameMouseCapture(true, false, {87:true});
    if (!document.pointerLockElement) await press(page);
    page.calls.length = page.asked.length = 0;
    await document.exitFullscreen();
    mouse(page, false);
    await wait(page, 16);
    assert.deepEqual(page.calls, ['escape'], 'the game opens its menu');
    Module.setGameMouseCapture(false, false);
    assert.deepEqual([page.asked, page.button.hidden], [[], true]);
  };
  await press(page);
  await wait(page);
  for (const back of [() => press(page, {taken:() => Module.setGameMouseCapture(true, false)}), () => press(page), () => type(page, '`'),
    async () => { await type(page, 'Escape'); Module.setGameMouseCapture(true, false, {87:true}); assert.equal(isFull(page), false); await type(page, 'w'); }]) {
    await esc();
    await back();
    await wait(page);
    assert.equal(isFull(page), true);
    assert.equal(page.button.hidden, true);
    assert.deepEqual(page.calls, ['escape']);
  }
});

test('a browser that frees the mouse on the way to full screen opens no menu, and the game gets the mouse again', async () => {
  const page = browser({freesMouse:true});
  page.Module.setGameMouseCapture(true, false, {87:true});
  await press(page);
  assert.equal(isFull(page), true);
  await wait(page, 16);
  assert.deepEqual([page.asked, page.calls], [['mouse', 'screen', 'mouse'], []]);
  await type(page, 'w');
  assert.equal(page.document.pointerLockElement, page.canvas);
});

test('the button is there once the browser refused, and each later press still tries', async () => {
  const page = browser({refused:true, state:0}), {button, options} = page;
  await press(page);
  assert.deepEqual([button.hidden, button.textContent], [false, 'Full Screen']);
  page.activation.isActive = true;
  await button.onclick();
  assert.deepEqual([button.hidden, button.textContent], [false, 'Try Full Screen Again']);
  page.Module.configureFullscreen(true);
  assert.equal(button.hidden, false, 'a restart of the video is no answer');
  page.Module.setGameMouseCapture(true, false);
  mouse(page, true);
  assert.equal(button.hidden, true, 'not over the picture in play');
  page.asked.length = 0;
  await type(page, 'w');
  await press(page);
  assert.deepEqual(page.asked, [], 'nor asked again with every step and shot');
  page.Module.setGameMouseCapture(false, false);
  await new Promise(setImmediate);
  assert.equal(button.hidden, false);
  options.refused = false;
  await press(page);
  assert.deepEqual([isFull(page), button.hidden, button.textContent], [true, true, 'Full Screen']);
  await page.document.exitFullscreen();
  assert.equal(button.hidden, true);
  // The button itself works too, and the game has the keys then.
  options.refused = true;
  await press(page);
  options.refused = false;
  page.activation.isActive = true;
  page.document.activeElement = button;
  await button.onclick();
  assert.deepEqual([isFull(page), button.hidden, page.document.activeElement], [true, true, page.canvas]);
  assert.match(html, /id="enterFullscreen" hidden>Full Screen<\/button>/);
});

test('r_fullscreen 0 in the game, Quit and a stop end it', async () => {
  for (const left of [false, true]) {
    const page = browser({state:0});
    await press(page);
    if (left) await page.document.exitFullscreen();
    page.Module.configureFullscreen(false);
    await new Promise(setImmediate);
    assert.equal(isFull(page), false);
    page.asked.length = 0;
    await press(page);
    assert.deepEqual([page.asked, page.button.hidden], [[], true]);
    page.Module.configureFullscreen(true);
    await press(page);
    assert.equal(isFull(page), true, 'on again there');
  }
  for (const end of ['gameQuit', 'onAbort']) for (const refused of [false, true]) {
    const page = browser({refused, state:0});
    await press(page);
    page.Module[end]('Game stopped unexpectedly');
    await new Promise(setImmediate);
    page.asked.length = 0;
    await press(page);
    assert.deepEqual([page.asked, isFull(page), page.button.hidden], [[], false, true], end);
  }
  // Turned off while the browser still asks the player: what it gives then is given back.
  for (const stop of [page => page.Module.configureFullscreen(false), page => page.Module.gameQuit()]) {
    const answer = Promise.withResolvers(), page = browser({state:0, screenAnswer:answer.promise});
    await press(page);
    stop(page);
    answer.resolve();
    await new Promise(setImmediate);
    assert.deepEqual([page.asked, isFull(page)], [['screen'], false]);
  }
  // Turned off, or Esc pressed, while the click still waits for the match's menu.
  for (const stop of [page => page.Module.configureFullscreen(false), page => type(page, 'Escape')]) {
    const page = browser();
    await press(page);
    await stop(page);
    await wait(page);
    assert.deepEqual([page.asked, isFull(page)], [[], false]);
  }
});

test('the full screen button lies under the bar for a match and the recording\u2019s own words', () => {
  const css = readFileSync(new URL('../../src/web/launcher.css', import.meta.url), 'utf8');
  const level = id => Number(new RegExp(`#${id}\\s*\\{[^}]*z-index:\\s*(\\d+)`).exec(css)[1]);
  for (const above of ['hostPanel', 'watchRecording', 'startCard']) assert(level('enterFullscreen') < level(above), above);
});

test('Quit hides the button of a refused request', async () => {
  const {button, document, Module} = shell();
  document.documentElement.requestFullscreen = async () => { throw Error('refused'); };
  await button.onclick();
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

test('a late fullscreen grant after Quit tolerates a browser already leaving full screen', async () => {
  const {button, document, Module} = shell();
  let grant;
  document.documentElement.requestFullscreen = () => new Promise(resolve => {
    grant = () => { document.fullscreenElement = document.documentElement; resolve(); };
  });
  document.exitFullscreen = async () => {
    document.fullscreenElement = null;
    throw new TypeError('Document not active');
  };
  const pending = button.onclick();
  Module.gameQuit();
  grant();
  await pending;
  assert.equal(document.fullscreenElement, null);
  assert(button.hidden);
});

test('the game keeps focus when the browser declines Keyboard Lock', async () => {
  const {button, document} = shell({async lock() { throw Error('Unavailable'); }});
  const canvas = document.activeElement;
  document.activeElement = button;
  await button.onclick();
  assert(document.fullscreenElement && button.hidden);
  assert.equal(document.activeElement, canvas);
});

test('side buttons pair once on canvas, including release outside and loss of focus', () => {
  const {window, canvas, document, Module} = shell();
  const calls = [];
  Module._cod2_web_side_button = (button, down) => calls.push([button,down]);
  function mouse(type, button, target = canvas, isTrusted = true) {
    const event = new Event(type, {cancelable:true});
    Object.defineProperties(event, {button:{value:button}, target:{value:target}, isTrusted:{value:isTrusted}});
    return window.dispatchEvent(event);
  }
  for (const button of [0,1,2,5]) assert(mouse('mousedown', button));
  assert(mouse('mousedown', 3, document));
  assert(mouse('mousedown', 4, canvas, false));
  assert(!mouse('mousedown', 3));
  assert(!mouse('mousedown', 3));
  assert(!mouse('mousedown', 4));
  assert(!mouse('mouseup', 4, document));
  assert(!mouse('auxclick', 4));
  window.dispatchEvent(new Event('blur'));
  mouse('mouseup', 3);
  assert.deepEqual(calls, [[3,1],[4,1],[4,0],[3,0]]);
  mouse('mousedown', 4);
  document.dispatchEvent(new Event('pointerlockchange'));
  mouse('mouseup', 4);
  assert.deepEqual(calls.slice(4), [[4,1],[4,0]]);
  Module.gameQuit();
  assert(mouse('mousedown', 3));
  assert.equal(calls.length, 6);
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
  const source = readFileSync(new URL('../../src/web/game_start.js',import.meta.url),'utf8') +
    '\nconst {watchCanvasSize, fitCanvas}=GameStart.canvasSize(canvas,{publish:()=>Module._cod2_web_canvas_size,signal:()=>inputEvents.signal});';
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

test('a recording waits for the click a page needs for sound and the mouse', () => {
  for (const activation of [undefined, {hasBeenActive:false}]) {
    const {document,canvas,calls,Module,elements}=shell(undefined,activation);
    const {watchRecording,watchButton}=elements;
    assert.equal(Module.recordingStarted(), true);
    Module.showRecording(6);
    assert(watchRecording.hidden, 'the starting card is still there');
    Module.showRecording(8);
    assert(!watchRecording.hidden);
    assert.equal(document.activeElement,watchButton);
    assert.deepEqual(calls,[]);
    watchButton.onclick();
    assert(watchRecording.hidden);
    assert.equal(document.activeElement,canvas);
    Module.showRecording(8);
    assert(watchRecording.hidden, 'the next map asks for nothing');
    assert.deepEqual(calls,['watch']);
  }
});

test('a click while the recording was loading is enough', () => {
  const activation={hasBeenActive:false};
  const {calls,Module,elements}=shell(undefined,activation);
  assert.equal(Module.recordingStarted(), true);
  activation.hasBeenActive=true;
  Module.showRecording(8);
  assert(elements.watchRecording.hidden);
  assert.deepEqual(calls,['watch']);

  const later=shell(undefined,activation);
  assert.equal(later.Module.recordingStarted(), false);
  later.Module.showRecording(8);
  assert(later.elements.watchRecording.hidden);
  assert.deepEqual(later.calls,[]);
});

test('a game that stops takes the click it waited for with it', () => {
  const {Module,elements}=shell(undefined,{hasBeenActive:false});
  Module.recordingStarted();
  Module.showRecording(8);
  elements.freesMouse.hidden=false;
  Module.gameQuit();
  assert(elements.watchRecording.hidden && elements.freesMouse.hidden);
});

test('the free camera takes the mouse by key and says once how to get it back', () => {
  const {canvas,document,Module,timers,elements}=shell();
  let requests=0;
  canvas.requestPointerLock=()=>{ requests++; };
  const lock=element=>{
    document.pointerLockElement=element;
    document.dispatchEvent(new Event('pointerlockchange'));
  };
  Module.setGameMouseCapture(true,false,new Uint8Array(256));
  assert.equal(requests,0, 'a match asks for it with a click');
  Module.recordingCamera(false);
  Module.setGameMouseCapture(false,false);
  Module.recordingCamera(true);
  Module.setGameMouseCapture(true,false,new Uint8Array(256));
  assert.equal(requests,1);
  assert(elements.freesMouse.hidden, 'not before the browser gave it');
  lock(canvas);
  assert(!elements.freesMouse.hidden);
  for (const [hide,ms] of timers) if (ms===8000) hide();
  assert(elements.freesMouse.hidden);
  lock(null);
  Module.recordingCamera(false);
  Module.setGameMouseCapture(false,false);
  Module.recordingCamera(true);
  Module.setGameMouseCapture(true,false,new Uint8Array(256));
  assert.equal(requests,2, 'the bar has gone');
  lock(canvas);
  assert(elements.freesMouse.hidden, 'said once');

  const match=shell();
  match.Module.setGameMouseCapture(true,false,new Uint8Array(256));
  match.document.pointerLockElement=match.canvas;
  match.document.dispatchEvent(new Event('pointerlockchange'));
  assert(match.elements.freesMouse.hidden, 'a match does not say it');
});

test('a refused free camera gets the mouse with a movement key', async () => {
  const {canvas,document,Module,keydown,timers}=shell();
  let requests=0;
  canvas.requestPointerLock=()=>{ requests++; return Promise.reject(Error('refused')); };
  const movement=new Uint8Array(256);
  movement[87]=1;
  Module.recordingCamera(true);
  Module.setGameMouseCapture(true,false,movement);
  await new Promise(setImmediate);
  for (const [again,ms] of [...timers]) if (ms===1100) { timers.delete(again); again(); }
  await new Promise(setImmediate);
  assert.equal(requests,2);
  const event=new Event('keydown');
  Object.defineProperties(event,{keyCode:{value:87},code:{value:'KeyW'},key:{value:'w'},target:{value:canvas},isTrusted:{value:true}});
  keydown(event);
  assert.equal(requests,3);
});

test('touch fits the visible viewport immediately and refits the game once the turn settles', () => {
  const values = new Map(), pending = new Set(), input = new AbortController();
  const viewport = Object.assign(new EventTarget(),{width:440,height:796,offsetLeft:0,offsetTop:0});
  const window = Object.assign(new EventTarget(),{innerWidth:440,innerHeight:796,visualViewport:viewport});
  const canvas = {
    style:{setProperty:(name,value) => values.set(name,value)},
    getBoundingClientRect:() => ({width:440,height:796}),
  };
  const src = readFileSync(new URL('../../src/web/game_start.js',import.meta.url),'utf8');
  const size = runInNewContext(src + '\nGameStart.canvasSize', {
    window,document:new EventTarget(),ResizeObserver:class {observe() {} disconnect() {}},
    setTimeout(fn) { pending.add(fn); return fn; }, clearTimeout(fn) { pending.delete(fn); },
  })(canvas,{publish:()=>()=>{},signal:()=>input.signal});
  let refits = 0;
  size.fitCanvas(1320,2388);
  size.watchCanvasSize(() => refits++);
  function visible(width,height,left = 0,top = 0) {
    assert.deepEqual(['width','height','left','top'].map(k => values.get('--visible-'+k)),
      [width,height,left,top].map(n => n+'px'));
  }
  visible(440,796);
  Object.assign(window,{innerWidth:832,innerHeight:330});
  Object.assign(viewport,{width:832,height:330});
  for (const target of [window,viewport,window]) target.dispatchEvent(new Event('resize'));
  visible(832,330);
  assert.equal(pending.size,1);
  for (const fn of pending) fn();
  pending.clear();
  assert.equal(refits,1);
  size.fitCanvas(2496,990);
  // Safari's keyboard pans the visual viewport without resizing the layout viewport.
  viewport.height = 42;
  viewport.dispatchEvent(new Event('resize'));
  viewport.offsetTop = 11;
  viewport.dispatchEvent(new Event('scroll'));
  visible(832,42,0,11);
  assert.equal(pending.size,0);
  window.innerHeight = viewport.height = 380;
  window.dispatchEvent(new Event('resize'));
  assert.equal(pending.size,1);
  input.abort();
  viewport.height = 330;
  viewport.dispatchEvent(new Event('resize'));
  visible(832,380,0,11);
  assert.equal(pending.size,0);
});
