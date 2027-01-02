import {test} from 'node:test';
import {createHash} from 'node:crypto';
import {readFileSync} from 'node:fs';
import {runInNewContext} from 'node:vm';
import assert from 'node:assert/strict';

const load = name => readFileSync(new URL('../../src/web/' + name, import.meta.url), 'utf8');
const reportClient = load('game_start.js') + '\n({clientState:GameStart.clientState(globalThis)})';
const storage = () => {
  const values = new Map();
  return {getItem:k => values.get(k) ?? null, setItem:(k,v) => values.set(k,v), removeItem:k => values.delete(k)};
};
const home = 'https://test.invalid/original/index.html?relay=%2Froute&hostRelay=%2Fhost';
function tab() {
  const location = new URL(home + '&connect=192.0.2.1:1234');
  location.replace = url => { location.href = url; };
  const ctx = {URL, URLSearchParams, location, crypto, localStorage:storage(), sessionStorage:storage(),
    history:{replaceState(a,b,url) { location.replace(url); }}};
  const page = () => runInNewContext(load('game_launch.js') + '\nGameLaunch', {...ctx});
  return {page, ...ctx};
}

// export-begin: app
test('Mac Safari changes the address once, cancels the matching ticket and never repeats Join', () => {
  const timers = [];
  const {location, history, sessionStorage} = tab();
  const document = {body:{}, documentElement:{style:{}}};
  const navigator = {vendor:'Apple Computer, Inc.', userAgent:'Macintosh Version/27.0 Safari/605.1.15'};
  const ctx = {URL, URLSearchParams, crypto, location, history, sessionStorage, navigator, document,
    setTimeout:fn => timers.push(fn)};
  const open = (params = {}) => runInNewContext(load('game_launch.js') + '\nGameLaunch', {...ctx,...params});
  history.replaceState = (state, _, url) => { history.state = state; location.href = url; };
  let reloads = 0;
  location.reload = () => { reloads++; };
  const address = '192.0.2.3:28960';
  const launch = () => {
    location.href = home;
    open().launch(address, {}, 'cod2x');
    assert.equal(location.pathname, '/original/cod2x/cod2.html');
    assert.equal(location.hash, '');
    assert.deepEqual(Object.keys(history.state), ['cod2Starting']);
    assert.equal(document.body.inert, true);
    timers.shift()();
    assert.equal(document.documentElement.style.cursor, 'none');
    timers.shift()();
  };
  launch();
  const card = open({location:new URL('index.html?start', home), parent:{location,history}});
  assert.equal(card.cancelStart(location.href), home);
  assert.equal(open().prepare(), null);
  launch();
  assert.equal(reloads, 2);
  assert.equal(open().prepare().address, address);
  const game = open().consume();
  assert.deepEqual([...game.args], ['+connect',address]);
  assert.equal(history.state.cod2Launcher, 'cod2x');
  assert.equal(history.state.cod2Starting, undefined);
  const menu = open().consume();
  assert.equal(menu.home, home);
  assert.deepEqual([...menu.args], []);
});
// export-end

function checkStartCancellation(edition) {
  const {page, location, sessionStorage} = tab();
  const launcher = page();
  launcher.launch('192.0.2.3:28960', {}, edition);
  const old = location.href;
  const ticket = page().scope + 'pending';
  location.href = new URL('index.html?start', home).href;
  const card = page();
  assert.equal(card.cancelStart(old + '&name=ignored'), home);
  assert.equal(sessionStorage.getItem(ticket), null);
  location.href = home;
  launcher.launch(null, {}, edition);
  const current = location.href;
  location.href = new URL('index.html?start', home).href;
  const saved = sessionStorage.getItem(ticket);
  assert.ok(saved);
  assert.equal(card.cancelStart(old), home);
  assert.equal(sessionStorage.getItem(ticket), saved);
  assert.equal(card.cancelStart(current.replace('test.invalid', 'other.invalid')), new URL('index.html',home).href);
  assert.equal(sessionStorage.getItem(ticket), saved);
  sessionStorage.getItem = () => { throw Error('storage disabled'); };
  assert.equal(card.cancelStart(current), home);
}

test('Cancel returns to Home with both relays and discards only this launch', () => {
  checkStartCancellation('');
});

test('Launch always opens the menu and a direct page ignores query commands', () => {
  const {page, location} = tab();
  assert.equal(page().consume(), null);
  page().launch(null);
  assert.match(location.hash, /^#launch=/);
  const intent = page().consume();
  assert.deepEqual([...intent.args], []);
  assert.equal(intent.home, home);
  assert.equal(location.href, home.replace('index', 'cod2'));
  assert.equal(page().consume(), null);
});

test('Join carries one address into the right game with bounded player settings', () => {
  const {page, location} = tab();
  page().launch('192.0.2.2:65535', {name:'^3North Star', display:'fullscreen'});
  const target = location.href;
  assert(!target.includes('North') && !target.includes('192.0.2'));
  location.pathname = '/other/cod2.html';
  assert.equal(page().consume(), null);
  location.href = target;
  assert.deepEqual([...page().consume().args],
    ['+set','name','"^3North Star"','+set','r_fullscreen','1','+connect','192.0.2.2:65535']);
  location.href = target;
  assert.equal(page().consume(), null);
});

test('a server to host is named in the start, once, and its player comes back to its page', () => {
  const {page, location, sessionStorage} = tab(), hosted = '0a1b2c3d-0000-4000-8000-0123456789ab';
  page().launch(null, {name:'Blue'}, '', undefined, undefined, undefined, hosted);
  const start = page().prepare();
  assert.deepEqual([start.hosted, start.address, [...start.args]], [hosted, null, ['+set','name','"Blue"']]);
  assert.equal(new URL(start.home).hash, '#hosting');
  const key = page().scope + 'pending', request = JSON.parse(sessionStorage.getItem(key));
  for (const change of [{hosted:'mapletree7'}, {address:'192.0.2.2:28960'}]) {
    sessionStorage.setItem(key, JSON.stringify({...request, ...change}));
    assert.equal(page().prepare(), null);
  }
  assert(!location.href.includes(hosted));
});

test('extra options keep their folders out of a saved server, and a start that is given up goes back to its page', () => {
  const {page, location} = tab(), hosted = '0a1b2c3d-0000-4000-8000-0123456789ab';
  const options = {name:'Blue', extraOptions:'fs_game other\nFS_cdpath /x\ncg_fov 80'};
  page().launch(null, options, '', undefined, undefined, undefined, hosted);
  assert.equal(new URL(page().cancelStart(location.href)).hash, '#hosting');
  page().launch(null, options, '', undefined, undefined, undefined, hosted);
  assert.deepEqual([...page().prepare().args], ['+set','name','"Blue"','+set','cg_fov','"80"']);
  page().launch(null, options, '');
  assert([...page().prepare().args].includes('fs_game'));
  assert.throws(() => page().launch(null, options, '', undefined, undefined, {name:'one.dm_1'}, hosted), /Invalid launch request/);
});

function checkMenuReload(edition) {
  const {page, location, history, sessionStorage} = tab();
  history.replaceState = (state, _, url) => { history.state = state; location.replace(url); };
  page().launch('192.0.2.2:28960', {name:'Blue', renderer:'dx7'}, edition);
  const game = page();
  const launch = game.prepare();
  launch.commit();
  assert.equal(location.hash,'');
  assert.equal(sessionStorage.getItem(game.scope+'pending'),null);
  assert.equal(game.prepare(),null);
  assert.deepEqual({...history.state},{cod2Launcher:edition});
  const reloaded = page();
  const menu = reloaded.prepare();
  assert.equal(menu.home,home);
  assert.equal(menu.address,null);
  assert.deepEqual([...menu.args],[]);
  menu.commit();
  assert.equal(reloaded.prepare(),null);
  assert.equal(page().prepare().home, home);
  history.state = null;
  assert.equal(page().prepare(),null);
  history.state = {cod2Launcher:'../elsewhere'};
  assert.equal(page().prepare(),null);
}

test('Reload after a consumed Join keeps Quit routed to the launcher without replaying Join', () => {
  checkMenuReload('');
});

test('rejects command separators and malformed destinations before navigating', () => {
  const {page, location} = tab();
  const api = page();
  const original = location.href;
  for (const address of ['1.2.3:12','010.2.3.4:5','256.0.0.1:1','1.2.3.4:0','1.2.3.4:65536',
                         '1.2.3.4:1\n','1.2.3.4:1+quit','1.2.3.4:1;quit','localhost',undefined])
    assert.throws(() => api.launch(address));
  for (const name of ['x\nquit','x +quit','x;quit','"','x\\y','x'.repeat(32)])
    assert.throws(() => api.launch(null, {name}));
  assert.equal(location.href, original);
});

test('Join shows the connection stage on the starting card until play begins', () => {
  const details = [], messages = [];
  const asked = [];
  const card = {active:true, waiting(detail, forKey) { details.push(detail); if (forKey) asked.push(detail); }, close() { this.active = false; }};
  const client = runInNewContext(reportClient, {Module:{}, gameLaunch:null, joinedServer:null, failed:false,
    cod2StartCard:card, setMsg:text => messages.push(text), enableBackgroundHost() {}, transport:{workerRoute:{}},
    voiceInput:{reset() {}}, canvas:{focus() {}}, overlay:{style:{display:'none'}}});
  // The server can request authorization without advancing past CA_CONNECTING.
  client.clientState(3, null, false);
  client.clientState(3, null, false, false, null, null, true);
  for (const phase of [4,5,6,7]) client.clientState(phase, '192.0.2.1:28960', false);
  assert.deepEqual(details, ['Waiting for the server to respond…', 'Waiting for CD key authorization…',
    'Requesting a server slot…', 'Receiving game state…', 'Loading the map…', 'Waiting for the first game update…']);
  assert.deepEqual(messages, details);
  assert.deepEqual(asked, ['Waiting for CD key authorization…']);
  assert.equal(card.active, true);
  client.clientState(8, null, false);
  assert.equal(card.active, false);
  client.clientState(3, null, false);
  assert.equal(details.length, 6);
});

test('a server that needs PunkBuster is named on the starting card, with its own words, and the game is closed', () => {
  const refusal = load('game_start.js') + '\nObject.assign(globalThis,GameStart.serverFailure(globalThis,startupError));';
  const words = 'PunkBuster must be Enabled before joining this server. PunkBuster can be Enabled/Disabled in the Multiplayer Options menu.';
  const run = ({link = {address: '192.0.2.1:28960'}, active = true, needs = true, late = false} = {}) => {
    const shown = {}, commands = [], failures = [];
    const card = {active, send: patch => Object.assign(shown, patch), close() { this.active = false; }};
    const page = runInNewContext(refusal + '({hearRefusal, clientState:GameStart.clientState(globalThis)})', {Module:{}, gameLaunch:link, joinedServer:null, failed:false,
      cod2StartCard:card, startCard:card, startupError:(...args) => failures.push(args), gameCommand:line => commands.push(line),
      enableBackgroundHost() {}, transport:{workerRoute:{}}, voiceInput:{reset() {}}, canvas:{focus() {}}, overlay:{style:{display:'grid'}},
      input:{refreshHiddenCursor() {}}});
    page.hearRefusal('Resolving 192.0.2.1');
    if (!late) page.hearRefusal(words);
    page.clientState(0, null, false, false, null, null, false, false, needs);
    if (late) page.hearRefusal(words);
    return {shown, commands, failures, open:card.active};
  };
  for (const late of [false, true]) {
    const {shown, commands, failures, open} = run({late});
    assert.equal(shown.punkbuster, words);
    assert.deepEqual(commands, ['quit']);
    assert.deepEqual(failures, [['This server needs PunkBuster', false, true]]);
    assert.equal(open, true);
  }
  // Joined from the game's own menu, or sent away for something else: the game shows its own box.
  for (const other of [{link:{address:null}}, {active:false}, {needs:false}]) {
    const {shown, commands, open} = run(other);
    assert.deepEqual([shown.punkbuster, commands, open], [undefined, [], false]);
  }
});

test('a server that goes on asking for the CD key leads to another key after 20 seconds, and to nothing once it goes on', t => {
  t.mock.timers.enable({apis:['setTimeout']});
  const source = load('game_start.js') + '\nconst startCard = new GameStart.LaunchCard();';
  const open = () => {
    const shown = {};
    const card = runInNewContext(source + '\nstartCard', {setTimeout, clearTimeout, console:{error() {}},
      document:{documentElement:{classList:{remove() {}}}}});
    Object.assign(card, {frame:{remove() {}}, target:{update:patch => Object.assign(shown, patch)}});
    return {card, shown};
  };
  const refused = {detail:'The server hasn’t accepted your CD key yet.', offerSetup:'key'};
  const {card, shown} = open();
  card.waiting('Waiting for CD key authorization…', true);
  t.mock.timers.tick(19999);
  assert.deepEqual(shown, {detail:'Waiting for CD key authorization…', offerSetup:false});
  t.mock.timers.tick(1);
  assert.deepEqual(shown, refused);
  // The server took the key after all: the offer goes with the next stage.
  card.waiting('Requesting a server slot…');
  assert.deepEqual(shown, {detail:'Requesting a server slot…', offerSetup:false});
  t.mock.timers.tick(60000);
  assert.equal(shown.offerSetup, false);
  for (const end of ['fail', 'close']) {
    const {card, shown} = open();
    card.waiting('Waiting for CD key authorization…', true);
    card[end]('Checksum mismatch');
    t.mock.timers.tick(60000);
    assert.notEqual(shown.detail, refused.detail);
    assert.notEqual(shown.offerSetup, 'key');
  }
});

test('a guest learns that the game\u2019s key server is silent, only from the relay and only while it is', async t => {
  t.mock.timers.enable({apis:['setTimeout']});
  const source = load('game_start.js') + '\nconst startCard = new GameStart.LaunchCard();';
  const tick = async ms => { t.mock.timers.tick(ms); for (let i=0; i<9; ++i) await Promise.resolve(); };
  const open = () => {
    const shown = {};
    const card = runInNewContext(source + '\nstartCard', {setTimeout, clearTimeout, console:{error() {}},
      document:{documentElement:{classList:{remove() {}}}}});
    Object.assign(card, {frame:{remove() {}}, target:{update:patch => Object.assign(shown, patch)}});
    return {card, shown};
  };
  const waiting = 'Waiting for the server to respond\u2026';
  {
    const {card, shown} = open(), answers = ['silent', undefined, 'silent', 'answers', 'silent'];
    let asked = 0;
    card.waiting(waiting, false, async () => answers[asked++]);
    await tick(9999);
    assert.deepEqual([asked, shown], [0, {detail:waiting, offerSetup:false}]);
    await tick(1);
    assert.equal(shown.keysSilent, true);
    // The relay can't be asked, so the page doesn't know. Then it is silent again, and answers late.
    for (const silent of [false, true, false, true]) {
      await tick(1999);
      assert.equal(shown.keysSilent, !silent);
      await tick(1);
      assert.equal(shown.keysSilent, silent);
    }
    card.waiting('Requesting a server slot\u2026');
    assert.deepEqual(shown, {detail:'Requesting a server slot\u2026', offerSetup:false, keysSilent:false});
    await tick(60000);
    assert.equal(asked, 5);
  }
  {
    // A CoD2x match, a relay for the home network, any other server: asked once, never shown.
    const {card, shown} = open();
    let asked = 0;
    card.waiting(waiting, false, async () => { ++asked; return null; });
    for (let i=0; i<30; ++i) await tick(2000);
    assert.deepEqual([asked, shown], [1, {detail:waiting, offerSetup:false}]);
  }
  for (const end of ['fail', 'close', 'waiting']) {
    // The answer arrives when the card has moved on.
    const {card, shown} = open();
    let answer, asked = 0;
    card.waiting(waiting, false, () => { ++asked; return new Promise(resolve => { answer = resolve; }); });
    await tick(10000);
    card[end]('Loading the map\u2026');
    answer('silent');
    await tick(60000);
    assert.deepEqual([asked, shown.keysSilent], [1, undefined], end);
  }
});

test('only a guest whose server has said nothing yet asks about the key server, with the server\u2019s address', async () => {
  const given = [], asked = [];
  const context = {Module:{}, gameLaunch:{address:'192.0.2.1:28961'}, joinedServer:null, failed:false, setMsg() {}, enableBackgroundHost() {},
    cod2StartCard:{active:true, waiting:(_detail, forKey, askKeys) => given.push([forKey, askKeys]), close() {}},
    transport:{workerRoute:{}, keyServer:async address => { asked.push(address); return 'silent'; }},
    voiceInput:{reset() {}}, canvas:{focus() {}}, overlay:{style:{display:'none'}}};
  const client = runInNewContext(reportClient, context);
  client.clientState(3, null, false);
  client.clientState(3, null, false, false, null, null, true);
  client.clientState(4, null, false);
  context.gameLaunch = null;
  client.clientState(3, null, false);
  assert.deepEqual(given.map(([forKey, askKeys]) => [forKey, !!askKeys]), [[false,true], [true,false], [false,false], [false,false]]);
  assert.equal(await given[0][1](), 'silent');
  assert.deepEqual(asked, ['192.0.2.1:28961']);
});

test('a hidden panel remembers its newest state without rendering under the game or Home', () => {
  const renders = [], frames = [];
  let covered = true, observe;
  const overlay = {style:{}};
  const source = load('game_start.js') + '\nGameStart';
  const {panelUpdates, LaunchCard} = runInNewContext(source, {
    document:{documentElement:{classList:{contains:()=>covered}}},
    requestAnimationFrame() { /* No paint until the next input. */ },
    setTimeout(fn,delay) {assert.equal(delay,16);frames.push(fn);},
    MutationObserver:class {constructor(fn){observe=fn;} observe(){}},
  });
  const update = panelUpdates(overlay, patch=>renders.push({...patch}));
  const card = new LaunchCard(), percentages = [];
  Object.assign(card, {frame:{}, target:{update:({progress})=>percentages.push(Math.round(progress*100))}});
  for(let i=1;i<=10000;i++){
    update({percent:i/100, file:'file '+i});
    card.progress(i/10000);
  }
  assert.deepEqual(percentages,Array.from({length:97},(_,i)=>i+1));
  assert.deepEqual([frames,renders],[[],[]]);
  overlay.style.display='none';
  covered=false;
  observe();
  assert.equal(renders.length,0);
  overlay.style.display='grid';
  observe();
  assert.deepEqual(renders,[{percent:100,file:'file 10000'}]);
  update({percent:1});
  update({percent:2});
  assert.equal(frames.length,1);
  frames.shift()();
  assert.deepEqual(renders.at(-1),{percent:2});
  update({error:true,message:'Failed'});
  assert.deepEqual(renders.at(-1),{error:true,message:'Failed'});
});

test('a late response from the previous start cannot close the next card or give it an old failure', () => {
  const frames = [];
  const {LaunchCard} = runInNewContext(load('game_start.js')+'\nGameStart', {
    clearTimeout, URL, console:{error() {}},
    document:{
      documentElement:{classList:{add(){},remove(){}}},
      body:{append:frame=>frames.push(frame)},
      createElement:()=>({addEventListener(_,listener){this.load=listener;},remove(){}}),
    },
  });
  const card = new LaunchCard();
  card.open(home);
  card.fail('Old error');
  card.close();
  card.open(home);
  frames[0].load();
  assert(card.active);
  const updates = [];
  frames[1].contentWindow = {cod2Start:{update:patch=>updates.push({...patch})}};
  frames[1].load();
  assert.deepEqual(updates,[{}]);
  card.close();
  card.open(home);
  Object.defineProperty(frames[2],'contentWindow',{get(){throw Error('Unavailable');}});
  frames[2].load();
  assert(!card.active);
});

test('a key pressed in the game page reaches the starting card, and the game only gets what the card leaves', () => {
  const source = load('game_start.js') + '\nconst startCard = new GameStart.LaunchCard();';
  const card = runInNewContext(source + '\nstartCard', {setTimeout, clearTimeout, console,
    document:{documentElement:{classList:{remove() {}}}}});
  const press = key => {
    const done = [];
    card.press({key, preventDefault() { done.push('prevented'); }, stopImmediatePropagation() { done.push('stopped'); }});
    return done;
  };
  const heard = [];
  assert.deepEqual(press('Escape'), [], 'no card yet');
  Object.assign(card, {frame:{remove() {}}, target:{update() {}, press({key}) { heard.push(key); return key === 'Escape'; }}});
  assert.deepEqual(press('w'), []);
  assert.deepEqual(press('Escape'), ['prevented', 'stopped']);
  assert.deepEqual(heard, ['w', 'Escape']);
  card.target.press = () => { throw Error('the frame is gone'); };
  assert.deepEqual(press('Escape'), []);
  // The game draws: from here on Escape is the game's own.
  card.target.press = ({key}) => { heard.push(key); return true; };
  card.close();
  assert.deepEqual(press('Escape'), []);
  assert.deepEqual(heard, ['w', 'Escape']);
});

test('only active matches contribute to a bounded, per-edition recent list', () => {
  const {page} = tab();
  const GameLaunch = page();
  const client = runInNewContext(reportClient, {GameLaunch, Module:{}, gameLaunch:{}, joinedServer:null, failed:false,
    enableBackgroundHost() {}, transport:{}, voiceInput:{reset() {}}, canvas:{focus() {}}, overlay:{style:{display:'none'}}});
  client.clientState(3, '192.0.2.1:1234');
  client.clientState(8, null);
  assert.deepEqual([...GameLaunch.readList('recent')], []);
  for (let i=1; i<=32; ++i) client.clientState(8,'192.0.2.'+i+':28960');
  client.clientState(8,'192.0.2.6:28960');
  const recent = [...page().readList('recent')];
  assert.equal(recent.length, 30);
  assert.equal(recent[0], '192.0.2.6:28960');
  assert.equal(recent[1], '192.0.2.32:28960');
  assert(!recent.includes('192.0.2.1:28960'));
});

test('Quit awaits the last profile write and offers a retry on storage failure', async () => {
  const block = load('game_start.js') + '\nGameStart.playerProfile(globalThis).returnHome';
  for (const wasmfs of [false,true]) {
    const retry = new EventTarget();
    let moved, finish, writes = 0;
    const ctx = {gameLaunch:{home}, Module:{}, isWasmfsBuild:() => wasmfs,
      FS:{syncfs(read,cb) { assert(!read); ++writes; finish = cb; }},
      setMsg() {}, document:{querySelector:() => retry}, location:{replace(url) { moved = url; }}};
    const quit = runInNewContext(block, ctx);
    const pending = quit();
    if (wasmfs) {
      // Both WasmFS builds write directly to OPFS.
      await pending;
      assert.equal(finish, undefined);
    } else {
      assert(!moved);
      finish(Error('storage full'));
      await pending;
      assert(!moved && retry.hidden === false);
      retry.dispatchEvent(new Event('click'));
      const next = quit();
      retry.dispatchEvent(new Event('click'));
      assert.equal(writes, 2, 'two clicks must not start overlapping profile writes');
      finish(Error('still full'));
      await next;
      assert(!moved && retry.hidden === false);
      retry.dispatchEvent(new Event('click'));
      assert.equal(writes, 3);
      finish();
      await quit();
    }
    assert.equal(moved, home);
  }
});

test('a session report failure does not send a saved profile back to Retry Save', async () => {
  const block = load('game_start.js') + '\nGameStart.playerProfile(globalThis).returnHome';
  const messages = [], warnings = [], moved = [];
  const quit = runInNewContext(block, {
    gameLaunch:{home}, Module:{async gameClosed() { throw Error('diagnostics unavailable'); }},
    isWasmfsBuild:() => true, setMsg:text => messages.push(text), document:{querySelector:() => ({})},
    console:{warn:message => warnings.push(message)}, location:{replace:url => moved.push(url)},
  });
  await quit();
  assert.deepEqual(moved, [home]);
  assert.deepEqual(messages, []);
  assert.equal(warnings.length, 1);
});

test('the actual shell passes Join to callMain once, after startup settings', async () => {
  const block = load('game_start.js');
  for (const address of [null, '192.0.2.1:28960']) {
    const {page} = tab();
    page().launch(address);
    const calls = [];
    const start = runInNewContext(block + '\n() => GameStart.startGame(globalThis)', {
      started:false, transport:{}, GameConfig:{pending:() => null}, gameLaunch:page().prepare(), document:{getElementById:() => ({})},
      canvas:{style:{}}, showLoading() {}, showBar() {}, setMsg() {}, requestAnimationFrame:cb => cb(),
      profile:{home:null}, hasActiveProfile:async () => true, watchDisplayRate() {}, watchCanvasSize() {}, playerKeys:{load:async () => null},
      GAME_ARGS:[], FS:{chdir() {}}, FS_BASEPATH:'/cod2', Module:{callMain:args => { assert.equal(page().prepare(),null); calls.push([...args]); }},
    });
    await start();
    await start();
    assert.deepEqual(calls, [['+set','com_introPlayed','1', ...(address ? ['+connect',address] : [])]]);
  }
});

test('the game puts an old choice back first, runs the advanced binds and stops when its own choice is gone', async () => {
  const block = load('game_start.js');
  const loadout = 'b4b84cc0-3b2a-489e-a80c-36ffef482b56';
  for (const [chosen, stands] of [[undefined, false], [loadout, true], [loadout, false]]) {
    const {page} = tab();
    page().launch('192.0.2.1:28960', {}, '', undefined, undefined, undefined, undefined, chosen);
    const order = [], errors = [];
    const start = runInNewContext(block + '\n() => GameStart.startGame(globalThis)', {
      started:false, transport:{}, GameConfig:{pending:() => null}, gameLaunch:page().prepare(), document:{getElementById:() => ({})},
      canvas:{style:{}}, showLoading() {}, showBar() {}, setMsg() {}, requestAnimationFrame:cb => cb(), console:{error() {}},
      installFiles:[], Cod2Fs:{cod2xFiles:{async place() {}},settleConnection:async (_, keep) => { order.push(['settle',keep]); return stands; }, settleWatched:async (_, keep) => !!keep, advancedBinds:async () => { order.push('binds'); return 'cs_ab.cfg'; }},
      profile:{home:{}}, hasActiveProfile:async () => { order.push('profile'); return true; }, watchDisplayRate() {}, watchCanvasSize() {}, playerKeys:{load:async () => null},
      startupError:error => errors.push(error.message),
      GAME_ARGS:[], FS:{chdir() {}}, FS_BASEPATH:'/cod2', Module:{prepareHosting:() => order.push('host'), callMain:args => order.push([...args])},
    });
    await start();
    const gone = chosen && !stands;
    assert.deepEqual(order, gone ? [['settle',chosen]] :
      [['settle',chosen], 'profile', 'binds', 'host', ['+set','com_introPlayed','1','+exec','cs_ab.cfg','+connect','192.0.2.1:28960']]);
    assert.deepEqual(errors, gone ? ['The loadout chosen for this server is gone. Join again from the launcher.'] : []);
  }
});

// export-begin: app
test('Cancel clears the matching request in the selected edition folder', () => {
  for (const edition of ['stock','cod2x']) checkStartCancellation(edition);
});

test('Reload after Join returns to the paired launcher in either edition', () => {
  for (const edition of ['stock','cod2x']) checkMenuReload(edition);
  const {page, history, location} = tab();
  history.state = {cod2Launcher:'stock'};
  location.pathname = '/original/cod2x/cod2.html';
  assert.equal(page().prepare(),null);
});

test('both game paths return to the same launcher and contribute to one Recent list', () => {
  const {page,location} = tab();
  for (const [edition,address,renderer] of [
    ['stock','192.0.2.1:28960','dx9'], ['cod2x','192.0.2.2:28960','dx7'],
  ]) {
    page().launch(address,{renderer},edition);
    assert.equal(location.pathname, '/original/'+edition+'/cod2.html');
    const game = page();
    const launch = game.consume();
    assert.deepEqual([...launch.args], ['+set','r_rendererPreference',renderer,'+connect',address]);
    assert.equal(launch.home,home);
    assert.equal(page().consume(),null);
    game.remember(address);
    location.href = launch.home;
  }
  assert.deepEqual([...page().readList('recent')], ['192.0.2.2:28960','192.0.2.1:28960']);
});

test('Jump back in follows the last active map and mode on the same server after rotation', () => {
  for (const edition of ['stock', 'cod2x']) {
    const {page,localStorage} = tab();
    const address = '192.0.2.1:28960', other = '192.0.2.2:28960';
    const launcher = page(), key = launcher.scope + 'recentInfo';
    const saved = {name:'Maple',map:'mp_brecourt',mode:'tdm',extended:false,when:123};
    const stored = () => JSON.parse(localStorage.getItem(key));
    localStorage.setItem(key,JSON.stringify({[address]:saved,[other]:saved}));
    launcher.launch(address,{},edition);
    const GameLaunch = page();
    const gameLaunch = GameLaunch.consume();
    const client = runInNewContext(reportClient, {GameLaunch, Module:{}, gameLaunch, failed:false,
      enableBackgroundHost() {}, transport:{}, voiceInput:{reset() {}}, canvas:{focus() {}}, overlay:{style:{display:'none'}}});
    const report = (state,map,mode) => client.clientState(state,address,false,false,map,mode);
    report(8,'mp_brecourt','tdm');
    report(5,'mp_toujane','dm');
    assert.deepEqual(stored()[address],saved);
    report(8,'mp_toujane','dm');
    assert.deepEqual(stored()[address],{...saved,map:'mp_toujane',mode:'dm'});
    assert.deepEqual(stored()[other],saved);
    assert.deepEqual([...launcher.readList('recent')],[address]);
    report(8,'','');
    assert.equal(stored()[address].map,'mp_toujane');
  }
});

test('after a second admission Recent uses the active peer without borrowing the selected listing', () => {
  const first = '127.0.0.1:28960', second = '127.0.0.1:28961';
  for (const edition of ['stock','cod2x']) for (const cached of [false,true]) {
    const {page,localStorage,location} = tab();
    const launcher = page(), key = launcher.scope + 'recentInfo';
    const original = {name:'Maple',map:'mp_leningrad',mode:'dm',extended:edition === 'cod2x',when:1};
    const other = {...original,name:'Birch',map:'mp_brecourt'};
    localStorage.setItem(key, JSON.stringify({[first]:original,...cached && {[second]:other}}));
    launcher.launch(first,{},edition);
    const GameLaunch = page(), gameLaunch = GameLaunch.consume();
    assert.equal(gameLaunch.args.at(-1),first);
    const client = runInNewContext(reportClient, {GameLaunch, gameLaunch, Module:{}, failed:false,
      joinedServer:null, performance, enableBackgroundHost() {}, transport:{}, voiceInput:{reset() {}},
      canvas:{focus() {}}, overlay:{style:{display:'none'}}});
    client.clientState(8,first,false,false,original.map,original.mode);
    for (const phase of [0,3,4,5,6,7]) client.clientState(phase,null,phase === 5);
    assert.deepEqual([...launcher.readList('recent')],[first]);
    client.clientState(8,second,false,false,'mp_downtown','tdm');
    const info = JSON.parse(localStorage.getItem(key));
    assert.deepEqual(info[first],original);
    assert.deepEqual(info[second],cached ? {...other,map:'mp_downtown',mode:'tdm'} : undefined);
    const recent = launcher.readList('recent');
    assert.deepEqual([...recent],[second,first]);
    location.href = gameLaunch.home;
    page().launch(recent[0],{},edition);
    assert.equal(location.pathname,'/original/' + edition + '/cod2.html');
    assert.equal(page().consume().args.at(-1),second);
  }
});

test('paired Launch always opens the preferred game menu without a server command', () => {
  for (const edition of ['stock','cod2x']) {
    const {page,location} = tab();
    page().launch(null,{},edition);
    assert.equal(location.pathname,'/original/'+edition+'/cod2.html');
    assert.deepEqual([...page().consume().args],[]);
  }
});

test('only packaged game folders and known renderer settings can be selected', () => {
  const {page,location} = tab();
  const url = location.href;
  for (const path of ['../stock','https://other.invalid','/stock','cod2x/..','constructor',null])
    assert.throws(() => page().launch(null,{},path));
  for (const renderer of ['foo','dx7+quit','dx9\nquit',null])
    assert.throws(() => page().launch(null,{renderer}));
  assert.equal(location.href,url);
});
// export-end

test('the render scale is one of five steps and only a smaller one reaches the game', () => {
  const {page} = tab();
  assert.deepEqual([page().settings().renderScale, page().settings({renderScale:67}).renderScale], [100, 67]);
  for (const scale of [100,85,75,67,50]) {
    page().launch(null,{renderScale:scale});
    assert.deepEqual([...page().consume().args], scale === 100 ? [] : ['+set','r_renderScale',String(scale)]);
  }
  // Anything else is full size, as on the desktop, and it is never a launch option of the player's own.
  for (const scale of [0,10,49,99,101,200,'75','75+quit',NaN,null,{},[75]]) {
    page().launch(null,{renderScale:scale});
    assert.deepEqual([...page().consume().args], []);
  }
  assert.throws(() => page().launchOptions('r_renderScale 60'), /set elsewhere/);
});

test('the fullest start stays within the 32 commands the engine reads', () => {
  const {page} = tab();
  const {firstRun} = runInNewContext(load('game_config.js') + ';GameConfig', {TextDecoder, TextEncoder});
  page().launch(null, {name:'Blue', display:'window', renderer:'dx7', renderScale:50, matchSummaries:false,
    extraOptions:Array.from({length:12}, (_, n) => `a${n} 1`).join('\n')});
  const chosen = page().consume().args.filter(word => word.startsWith('+')).length;
  // The text before the first command, the two folders, a first run's settings, the raw mouse, the intro, the player's
  // extra binds, and a hosted server's three.
  assert.equal(chosen, 17);
  assert(1 + 2 + Object.keys(firstRun).length + 1 + 1 + 1 + chosen + 3 <= 32);
});

function configured(ports, fetch, performance = globalThis.performance) {
  const {location, ...ctx} = tab();
  location.search = '';
  const page = () => runInNewContext(load('game_launch.js').replace('@COD2_WEB_RELAY_PORTS@',ports) +
    '\nGameLaunch', {...ctx,location,fetch,performance,AbortSignal});
  return {location,page};
}

test('operator relay ports work without an archive manifest and stay on the page host', async () => {
  const unused = () => assert.fail('single or absent relay needs no timing requests');
  assert.equal(await configured('',unused).page().siteRelay(),null);
  const api = configured('8443',unused).page();
  assert.equal(await api.siteRelay(),'https://test.invalid:8443/route');
  assert.equal(await api.siteRelay('https://elsewhere.invalid:8443/route'),'https://test.invalid:8443/route');
  assert.equal(await api.siteRelay('https://test.invalid:9443/route'),'https://test.invalid:8443/route');
});

// export-begin: app
test('measure stable delay and reuse the listed route for a single Join in either edition', async () => {
  for (const edition of ['stock','cod2x']) {
    const attempts = new Map();
    const latencies = {'8443':[3,120,110], '9443':[210,30,31]};
    // Finish overlapping requests in virtual time order.
    let now = 0;
    const pending = [];
    function advance() {
      const first = pending.sort((a,b) => a.at-b.at).shift();
      now = first.at;
      if (pending.length) setImmediate(advance);
      first.resolve();
    }
    const {page,location} = configured('8443,9443,10443', async (url,options) => {
      assert.equal(url.pathname,'/ping');
      assert.equal(url.search,'');
      assert.equal(options.credentials,'omit');
      assert.equal(options.redirect,'error');
      assert.equal(options.cache,'no-store');
      assert(options.signal);
      const n = attempts.get(url.port) || 0;
      attempts.set(url.port,n+1);
      if (url.port==='10443') return {status:200};
      await new Promise(resolve => {
        pending.push({at:now+latencies[url.port][n],resolve});
        if (pending.length===1) setImmediate(advance);
      });
      return {status:204};
    }, {now:() => now});
    const launcher = page();
    const chosen = await launcher.siteRelay();
    assert.equal(chosen,'https://test.invalid:9443/route');
    assert.deepEqual([...attempts.values()],[3,3,1]);
    launcher.launch('192.0.2.3:28960',{},edition,chosen);
    assert.equal(location.search,'');
    const game = page();
    const intent = game.consume();
    assert.equal(intent.relay,chosen);
    assert.equal(await game.siteRelay(intent.relay),chosen);
    assert.deepEqual([...attempts.values()],[3,3,1]);
    assert.deepEqual([...intent.args],['+connect','192.0.2.3:28960']);
    assert.equal(game.consume(),null);
  }
});
// export-end

// export-begin: app
test('a recording asks no relay for its speed', async () => {
  const silent = () => assert.fail('a recording needs no timing requests');
  for (const [ports,first] of [['8443,9443','https://test.invalid:8443/route'],['',null]]) {
    const {page} = configured(ports,silent);
    page().launch(null,{},'cod2x',null,undefined,{name:'friday.dm_1',time:0});
    const intent = page().consume();
    assert(intent.args.includes('+demo'));
    assert.equal(intent.relay,first);
    assert.equal(await page().siteRelay(intent.relay),first);
  }
});
// export-end

test('an offline relay or cancelled refresh cannot keep polling', async () => {
  let calls = 0;
  const controller = new AbortController();
  const api = configured('8443,9443',async (url,{signal}) => {
    calls++;
    assert(!signal.aborted);
    if (url.port === '8443') throw Error('unreachable');
    return {status:204};
  }).page();
  assert.equal(await api.siteRelay(),'https://test.invalid:9443/route');
  assert.equal(calls,4);
  controller.abort();
  assert.equal(await api.siteRelay(null,controller.signal),null);
  assert.equal(calls,4);
  assert.equal(await configured('8443,9443', async () => {throw Error('offline');}).page().siteRelay(),null);
});

test('local installs keep the same archive name in distinct mod folders', async () => {
  const entry = (path, hash = 'a') => ({path, size:12, sha256:hash.repeat(64)});
  const main = entry('main/iw_00.iwd');
  const a = entry('maple/map-test.iwd','b'), b = entry('juniper/map-test.iwd','c');
  const local = 'http://127.0.0.1:18781/stock/cod2.html';
  function read(files, baseURI = local, directory, redirected = false) {
    const assets = runInNewContext(load('hosted_assets.js') + '\nHostedAssets', {
      URL, location:new URL(baseURI), document:{baseURI}, fetch:async () => ({ok:true, redirected, json:async () => ({version:1,files})})
    });
    return assets.manifest(directory);
  }
  assert.deepEqual((await read([main,a,b])).files, [main,a,b]);
  for (const name of ['main/mp_farm(test).iwd','checkmod/zzz_(league).iwd','mods/cup/a(2).IWD']) {
    const file = entry(name,'d');
    assert.deepEqual((await read([main,file])).files, [main,file]);
    await assert.rejects(read([main,file],home), /Invalid multiplayer file list/);
    await assert.rejects(read([main,file],local,home), /Invalid multiplayer file list/);
    await assert.rejects(read([main,file],local,undefined,true), /Invalid multiplayer file list/);
  }
  const tagged = entry('maple/zzz_~[league]!.iwd','d');
  assert.deepEqual((await read([main,tagged])).files, [main,tagged]);
  await assert.rejects(read([main,tagged],home), /Invalid multiplayer file list/);
  await assert.rejects(read([main,tagged],local,home), /Invalid multiplayer file list/);
  await assert.rejects(read([main,a],home), /Invalid multiplayer file list/);
  await assert.rejects(read([main,a],local,home), /Invalid multiplayer file list/);
  await assert.rejects(read([a]), /Invalid multiplayer file list/);
  await assert.rejects(read([main,a,entry('Maple/MAP-test.iwd')]), /Invalid multiplayer file list/);
  const map = entry('main/zzz_~[league]!.iwd','e');
  assert.deepEqual((await read([main,map,tagged])).files, [main,map,tagged]);
  await assert.rejects(read([map]), /Invalid multiplayer file list/);
  await assert.rejects(read([main,map],home), /Invalid multiplayer file list/);
  await assert.rejects(read([main,map],local,home), /Invalid multiplayer file list/);
  await assert.rejects(read([main,map],local,undefined,true), /Invalid multiplayer file list/);
  await assert.rejects(read([main,map,entry(map.path.toUpperCase())]), /Invalid multiplayer file list/);
  const nested = entry('mods/a/zzz_~[league]!.iwd','e');
  const sibling = entry('mods/b/zzz_~[league]!.iwd','f');
  assert.deepEqual((await read([main,nested,sibling])).files, [main,nested,sibling]);
  await assert.rejects(read([main,nested],home), /Invalid multiplayer file list/);
  await assert.rejects(read([main,nested],local,home), /Invalid multiplayer file list/);
  await assert.rejects(read([main,nested,entry(nested.path.toUpperCase())]), /Invalid multiplayer file list/);
  for (const path of ['../map.iwd','mods/../map.iwd','mods//map.iwd','main/a/map.iwd','players/map.iwd','mods/Players/a.iwd','/a.iwd','maple/autoexec.cfg','maple/../a.iwd','main/!extra.cfg','map..le/a.iwd',
    'main/zzz..[league].iwd','main/a/zzz_[league].iwd','maple/../[map].iwd','maple/zzz?.iwd','maple/a:b.iwd'])
    await assert.rejects(read([main,entry(path)]), /Invalid multiplayer file list/);
});

test('hosted install checks only missing archives before starting a download', async () => {
  const mb = 1024 * 1024;
  const contents = new Uint8Array(5*mb);
  const sha = bytes => createHash('sha256').update(bytes).digest('hex');
  const installed = {sha256:sha(contents), path:'main/old.iwd', size:contents.length,
    sha256_4mib:[sha(contents.subarray(0,4*mb)),sha(contents.subarray(4*mb))]};
  const stored = new Blob([contents]);
  // A cached OPFS file can be readable by range while its stream stalls.
  stored.stream = () => { throw Error('Unexpected stream read of indexed archive'); };
  const reads = [];
  stored.slice = (start, end) => {
    reads.push([start, end]);
    return Blob.prototype.slice.call(stored, start, end);
  };
  const next = {sha256:'new', path:'main/new.iwd', size:3*mb};
  let requests = 0, quota = 6*mb;
  const disk = {
    async getFileHandle(name, options) {
      if (!options?.create && name !== installed.sha256)
        throw new DOMException('Missing', 'NotFoundError');
      return {getFile:async () => name === installed.sha256 ? stored : new Blob()};
    }
  };
  const assets = runInNewContext(load('hosted_assets.js') + '\nHostedAssets', {
    URL, crypto, document:{baseURI:home}, FileSystemFileHandle:class {},
    navigator:{storage:{estimate:async () => ({quota, usage:installed.size}),
      getDirectory:async () => ({getDirectoryHandle:async () => disk})}},
    fetch:async () => { ++requests; return {status:429}; }
  });
  const install = files => assets.load(files, () => {}, () => {}, true);
  await assert.rejects(install([installed,next,{...next,path:'main/alt.iwd'}]), /3 MiB.*1 MiB available/);
  assert.equal(requests, 0);
  quota = installed.size;
  await install([installed]);
  assert.deepEqual(reads, [[0, 4*mb], [4*mb, 5*mb]]);
  assert.equal(requests, 0);
  quota += next.size;
  await assert.rejects(install([installed,next]), /too many requests/);
  await assert.rejects(assets.manifest(), /too many requests/);
  assert.equal(requests, 2);
  const damaged = {...installed, sha256_4mib:[installed.sha256_4mib[0], '0'.repeat(64)]};
  await assert.rejects(install([damaged]), /too many requests/);
  assert.equal(requests, 3);
});

test('repairing a damaged tail keeps total progress and shows the replacement advancing', async () => {
  const block = 4 * 1024 * 1024;
  const bytes = new Uint8Array(block + 29);
  const sha = b => createHash('sha256').update(b).digest('hex');
  const file = {path:'main/test.iwd', size:bytes.length, sha256:sha(bytes),
    sha256_4mib:[sha(bytes.subarray(0, block)), sha(bytes.subarray(block))]};
  const damaged = bytes.slice();
  damaged[damaged.length - 1] = 1;
  let stored = new Blob([damaged]), hash, requests = 0;
  const handle = {
    getFile:async () => stored,
    createWritable:async () => {
      const parts = [];
      return {
        write(part) { parts.push(part.slice(0)); },
        close() { stored = new Blob(parts); },
        async abort() {}
      };
    }
  };
  const assets = runInNewContext(load('hosted_assets.js') + '\nHostedAssets', {
    URL, crypto, document:{baseURI:home}, FileSystemFileHandle:class {},
    navigator:{storage:{getDirectory:async () => ({getDirectoryHandle:async () => ({
      getFileHandle:async () => handle
    })})}},
    Module:{
      _cod2_archive_hash_begin() { hash = createHash('sha256'); return 1; },
      ccall(name, type, args, [, value]) {
        if (name === 'cod2_archive_hash_update') return hash.update(value);
        assert.equal(name, 'cod2_archive_hash_end');
        return hash.digest('hex') === value;
      }
    },
    fetch:async () => { ++requests; return new Response(bytes); }
  });
  const events = [];
  await assets.load([file, {...file, path:'main/next.iwd'}], () => {},
    (done, total, label) => events.push({done, total, label}), true);
  assert.equal(requests, 1);
  assert.equal(sha(new Uint8Array(await stored.arrayBuffer())), file.sha256);
  assert(events.every((e, i) => e.total === 2 * file.size && (!i || e.done >= events[i-1].done)));
  const repairs = events.filter(e => e.label.startsWith('Repairing '));
  assert(repairs.length > 1);
  assert.equal(repairs[0].done, block);
  assert.notEqual(repairs[0].label, repairs.at(-1).label);
  assert.deepEqual(events.at(-1), {done:2*file.size, total:2*file.size, label:'main/next.iwd'});
});

test('only an opted-in local archive list paces fast cache reads and checks every block', async () => {
  const block = 4 * 1024 * 1024;
  const digest = createHash('sha256').update(new Uint8Array(block)).digest('hex');
  const size = 9 * block;
  const local = 'http://127.0.0.1:18781/stock/cod2.html';
  async function check(baseURI, paceArchiveReads, cost, redirected = false, busy = false) {
    const waits = [], reads = [];
    let time = 0, mounted = 0, closed = 0, attempts = 0;
    const clock = {
      performance:{now:() => time},
      setTimeout(fn, ms) { waits.push(ms); time += ms; queueMicrotask(fn); }
    };
    const handle = {
      getFile: async () => ({size, slice(start, end) {
        reads.push(start);
        time += cost;
        return {arrayBuffer: async () => new ArrayBuffer(end-start)};
      }}),
      async createSyncAccessHandle() {
        if (++attempts === 1 && busy) throw Error('busy');
        return {
          getSize: () => size,
          read(view, {at}) { reads.push(at); time += cost; return view.length; },
          close() { ++closed; }
        };
      }
    };
    class Worker {
      constructor() {
        this.self = {postMessage:data => queueMicrotask(() => this.onmessage({data}))};
        runInNewContext(load('archive_writer.js'), {self:this.self, crypto, ...clock});
      }
      postMessage(data) { this.self.onmessage({data}); }
      terminate() {}
    }
    const assets = runInNewContext(load('hosted_assets.js') + '\nHostedAssets', {
      URL, Worker, crypto, ...clock, location:new URL(baseURI), document:{baseURI}, FileSystemFileHandle:class {},
      navigator:{storage:{getDirectory:async () => ({getDirectoryHandle:async () => ({
        getFileHandle:async () => handle
      })})}},
      fetch:async () => ({ok:true, redirected, json:async () => ({version:1, paceArchiveReads,
        files:[{path:'main/test.iwd', size, sha256:'b'.repeat(64), sha256_4mib:Array(9).fill(digest)}]})})
    });
    const files = (await assets.manifest()).files;
    if (busy) files.push({...files[0], path:'main/second.iwd', sha256:'c'.repeat(64)});
    await assets.load(files, () => ++mounted, () => {}, true);
    const offsets = Array.from({length:9}, (_, i) => i * block);
    assert.deepEqual(reads, busy ? offsets.concat(offsets) : offsets);
    assert.equal(attempts, files.length);
    assert.equal(closed, 1);
    assert.equal(mounted, files.length);
    return waits;
  }
  assert.deepEqual(await check(local, true, 3), [76]);
  assert.deepEqual(await check(local, true, 15), []);
  assert.deepEqual(await check(local, undefined, 3), []);
  assert.deepEqual(await check(local, true, 3, true), []);
  assert.deepEqual(await check(home, true, 3), []);
  assert.deepEqual(await check(local, true, 3, false, true), [76, 76]);
  assert.deepEqual(await check(local, true, 15, false, true), []);
  assert.deepEqual(await check(home, true, 3, false, true), []);
});

test('an archive that a full disk cuts short says that storage is full', async () => {
  const bytes = new Uint8Array(300 * 1024);
  const file = {path:'main/test.iwd', size:bytes.length, sha256:'a'.repeat(64)};
  const removed = [];
  const staged = {createSyncAccessHandle: async () => ({truncate() {}, close() {}, write: block => Math.min(block.byteLength, 4096)})};
  const disk = {name:'hosted-iwd-v1', removeEntry: async name => { removed.push(name); },
    getFileHandle: async name => ({...staged, name, getFile: async () => new Blob()})};
  const navigator = {storage:{getDirectory:async () => ({getDirectoryHandle:async () => disk}), estimate:async () => ({quota:1e12, usage:0})},
    locks:{request:(_, task) => task()}};
  class Worker {
    constructor() {
      this.self = {postMessage:data => queueMicrotask(() => this.onmessage({data}))};
      runInNewContext(load('archive_writer.js'), {self:this.self, crypto, navigator, DOMException});
    }
    postMessage(data) { this.self.onmessage({data}); }
    terminate() {}
  }
  const assets = runInNewContext(load('hosted_assets.js') + '\nHostedAssets', {
    URL, Worker, crypto, navigator, document:{baseURI:home}, location:new URL(home),
    FileSystemFileHandle:class { move() {} }, fetch:async () => new Response(bytes),
    Module:{_cod2_archive_hash_begin:() => 1, _cod2_archive_hash_end() {}, ccall:() => 1},
  });
  await assert.rejects(assets.load([file], () => assert.fail('mounted'), () => {}, true), {name:'QuotaExceededError'});
  assert.deepEqual(removed, ['.pending-' + file.sha256]);
});

test('indexed archives share one read buffer, verify the tail and release every handle', async () => {
  const block = 4 * 1024 * 1024;
  const bytes = new Uint8Array(block + 29);
  bytes[block] = 42;
  const sha = b => createHash('sha256').update(b).digest('hex');
  const file = {path:'main/test.iwd', size:bytes.length, sha256:sha(bytes),
    sha256_4mib:[sha(bytes.subarray(0, block)), sha(bytes.subarray(block))]};
  const reads = [], progress = [], buffers = new Set();
  let active = 0, workers = 0, closed = 0, mounts = 0, fallback = 0, behavior = 'normal';
  const stored = new Blob([bytes]);
  const handle = {
    name:file.sha256,
    getFile: async () => ({size:bytes.length, slice(start, end) {
      ++fallback;
      return stored.slice(start, end);
    }}),
    async createSyncAccessHandle({mode}) {
      assert.equal(mode, 'read-only');
      if (behavior === 'busy') throw Error('busy');
      ++active;
      return {
        getSize: () => bytes.length,
        read(view, {at}) {
          reads.push([at, view.length]);
          buffers.add(view.buffer);
          view.set(bytes.subarray(at, at + view.length));
          return behavior === 'short' ? 0 : view.length;
        },
        close() { --active; }
      };
    }
  };
  let cloneAttempts = 0, reopened = 0;
  const navigator = {storage:{getDirectory:async () => ({
    async getDirectoryHandle(directory) {
      assert.equal(directory, 'hosted-iwd-v1');
      return {async getFileHandle(name, options) {
        assert.equal(name, file.sha256);
        assert.equal(options, undefined);
        ++reopened;
        return handle;
      }};
    }
  })}};
  class Worker {
    constructor() {
      ++workers;
      this.self = {postMessage:data => queueMicrotask(() => this.onmessage({data}))};
      runInNewContext(load('archive_writer.js'), {self:this.self, crypto, navigator});
    }
    postMessage(data) {
      if (behavior === 'no-clone' && data.handle) {
        ++cloneAttempts;
        throw new DOMException('The object can not be cloned.', 'DataCloneError');
      }
      if (behavior === 'old') this.self.postMessage({});
      else this.self.onmessage({data});
    }
    terminate() { ++closed; }
  }
  const assets = runInNewContext(load('hosted_assets.js') + '\nHostedAssets', {
    URL, Worker, crypto, document:{baseURI:home}, FileSystemFileHandle:class {},
    navigator:{storage:{getDirectory:async () => ({getDirectoryHandle:async () => ({
      getFileHandle:async () => handle
    })})}}, fetch:async () => ({status:429})
  });
  const install = files => assets.load(files, () => {
    assert.equal(active, 0);
    ++mounts;
  }, offset => progress.push(offset), true);
  await install([file, {...file, path:'main/second.iwd'}]);
  assert.equal(workers, 1);
  assert.equal(closed, 1);
  assert.equal(mounts, 2);
  assert.equal(fallback, 0);
  assert.equal(buffers.size, 1);
  assert.deepEqual(reads, [[0,block],[block,29],[0,block],[block,29]]);
  assert.ok(progress.includes(block) && progress.includes(file.size + block));
  for (const index of [0, block]) {
    bytes[index] ^= 1;
    await assert.rejects(install([file]), /too many requests/);
    bytes[index] ^= 1;
    assert.equal(active, 0);
    assert.equal(mounts, 2);
    assert.equal(workers, closed);
  }
  behavior = 'no-clone';
  await install([file, {...file, path:'main/second.iwd'}]);
  assert.equal(cloneAttempts, 1);
  assert.equal(reopened, 2);
  assert.equal(fallback, 0);
  assert.equal(mounts, 4);
  bytes[block] ^= 1;
  await assert.rejects(install([file]), /too many requests/);
  bytes[block] ^= 1;
  assert.equal(mounts, 4);
  assert.equal(active, 0);
  assert.equal(workers, closed);
  for (behavior of ['old','busy','short']) {
    fallback = 0;
    await install([file]);
    assert.equal(fallback, 2);
    assert.equal(active, 0);
    assert.equal(workers, closed);
  }
});

test('rate limits on the build record and engine files explain when to reload', async () => {
  const {currentBuild, verifiedFile} = runInNewContext(load('hosted_assets.js') + '\n' + load('game_start.js') + '\nGameStart', {
    URL, document:{baseURI:home}, AbortSignal, fetch:async () => ({status:429, ok:false})
  });
  await assert.rejects(currentBuild(), /too many requests.*reload/);
  for (const file of ['cod2.js','cod2.wasm'])
    await assert.rejects(verifiedFile(file), /too many requests.*reload/);
});

test('startup checks thread isolation and WebGL before fetching the engine or consuming a pending Join', async () => {
  const {page,location,sessionStorage} = tab();
  page().launch('192.0.2.2:28960');
  const launch = page();
  const requests = [];
  let context, released = 0, threaded = true;
  const files = {'cod2.js':[1, 2], 'cod2.wasm':[3, 4]};
  const record = Object.values(files).map(bytes => createHash('sha256').update(new Uint8Array(bytes)).digest('hex')).join('.');
  let version = record, seen, now = 0, onVisible, failed = false;
  const engine = {}, notice = {hidden:true}, opened = [];
  const globals = {
    crypto, GameLaunch:launch, Blob, AbortSignal,
    URL:{createObjectURL:blob=>{assert.equal(blob.size,2); return 'blob:verified';}},
    performance:{now:()=>now},
    matchMedia:query => ({matches:query === '(pointer: coarse)'}), sessionStorage,
    HostedAssets:{async download(name, options) {
      assert.equal(options.credentials,'omit');
      assert.equal(options.redirect,'error');
      if (name === 'cod2-build.txt') {
        if (failed) throw new Error('offline');
        assert.equal(options.cache,'no-store');
        return new Response(version);
      }
      requests.push(name);
      assert.equal(options.cache,'no-cache');
      return new Response(new Uint8Array(files[name]));
    }},
    crossOriginIsolated:false,
    document:{
      head:{append(script) { seen = script.src; }},
      addEventListener(name, fn) { assert.equal(name,'visibilitychange'); onVisible = fn; },
      removeEventListener(name, fn) { assert.equal(fn,onVisible); onVisible = null; },
      getElementById(id) { assert.equal(id,'buildNotice'); return notice; },
      querySelector:selector=>threaded && selector==='meta[name="cod2-threads"]' ? {} : null,
      createElement:()=>({getContext:type=>type==='webgl2'?context:null})
    }
  };
  const entry = runInNewContext(load('game_start.js') + '\nGameStart', globals);
  const boot = async () => {
    let request;
    await entry.loadEngine(record, engine, home => opened.push(home), (start,touch) => {
      request = start;
      if (touch) globals.touchCapture = start.scope;
    });
    return request;
  };
  await assert.rejects(boot(), /shared memory.*cross-origin isolation/i);
  assert.deepEqual(requests, []);
  assert.match(location.hash, /^#launch=/);
  threaded = false;
  await assert.rejects(boot(), /WebGL 2/);
  threaded = true;
  globals.crossOriginIsolated = true;
  await assert.rejects(boot(), /WebGL 2/);
  assert.deepEqual(requests, []);
  assert.match(location.hash, /^#launch=/);
  context = {isContextLost:()=>false, getExtension:()=>({loseContext:()=>++released})};
  const read = sessionStorage.getItem;
  sessionStorage.getItem = () => { throw new DOMException('Denied','SecurityError'); };
  await assert.rejects(boot(), /Allow site storage/);
  sessionStorage.getItem = read;
  files['cod2.wasm'][1] = 5;
  await assert.rejects(boot(), /cod2.wasm does not match/);
  assert.equal(seen,undefined);
  assert.equal(engine.wasmBinary,undefined);
  assert.match(location.hash, /^#launch=/);
  files['cod2.wasm'][1] = 4;
  const first = await boot();
  assert.equal(opened[0],first.home);
  assert.equal(seen,'blob:verified');
  assert.equal(engine.mainScriptUrlOrBlob,seen);
  assert.deepEqual([...engine.wasmBinary],[3,4]);
  assert.equal(first.address,'192.0.2.2:28960');
  assert.equal(globals.touchCapture,undefined);
  sessionStorage.setItem(first.scope + 'touch','1');
  assert.match(location.hash, /^#launch=/);
  // A quota failure while loading the archives leads to a page reload.
  globals.GameLaunch = page();
  const next = await boot();
  assert.equal(globals.touchCapture,first.scope);
  assert.deepEqual([...next.args],['+connect','192.0.2.2:28960']);
  next.commit();
  assert.equal(released,4);
  assert.equal(launch.consume(),null);
  version = record.split('.').reverse().join('.');
  const show = async () => {onVisible(); await new Promise(resolve=>setImmediate(resolve));};
  now = 59_999;
  await show();
  assert.equal(notice.hidden,true);
  failed = true;
  now = 60_000;
  await show();
  assert.equal(notice.hidden,true);
  failed = false;
  now = 120_000;
  await show();
  assert.equal(notice.hidden,false);
  assert.equal(onVisible,null);
});

test('only the verified engine can report a runtime exception before startup', () => {
  const code = load('game_start.js') + '\nGameStart.watchErrors(globalThis,startupError)';
  let handler;
  const messages = [];
  const window = {Module:{mainScriptUrlOrBlob:'blob:game'}, addEventListener(type, cb) {
    assert.equal(type,'error');
    handler = cb;
  }};
  runInNewContext(code, {window, HTMLScriptElement:class {}, runtimeReady:false, started:false,
    startupError:error => messages.push(error)});
  const error = new Error('Cannot enlarge memory arrays');
  handler({target:window, filename:'blob:other', error});
  assert.deepEqual(messages,[]);
  handler({target:window, filename:'blob:game', error});
  assert.deepEqual(messages,[error]);
  handler({target:{nodeType:1, namespaceURI:'http://www.w3.org/1999/xhtml', localName:'script'}});
  assert.match(messages[1], /Could not load the game files/);
});

const failureCode = load('game_start.js') + '\nconst {startupError, startupMessage, folderMessage} = GameStart.gameFailure(globalThis);\n';

test('fatal startup offers a reload and distinguishes memory from permanent storage', () => {
  const code = failureCode;
  for (const [failure, expected] of [[new DOMException('Full','QuotaExceededError'),/storage is full/],
      [new Error("Failed to execute 'write' on 'FileSystemSyncAccessHandle': No space available for this operation"),/storage is full/],
      ["Error during initialization:\nCan't create dvar 'example': 1280 dvars already exist\n",/too many settings for Original 1\.3.*smaller config/],
      ["Can't create dvar 'example': 4096 dvars already exist",/4096 dvars already exist/],
      ['Aborted(Cannot enlarge memory arrays)',/out of memory/],
      [new DOMException('SharedArrayBuffer transfer requires self.crossOriginIsolated', 'DataCloneError'),/shared memory/],
      ['Error during initialization: EXE_ERR_INVALID_CD_KEY',/Multiplayer Options/],
      [new Error('Checksum mismatch'),/Checksum mismatch/]]) {
    let message, card, reloads = 0;
    const retry = Object.assign(new EventTarget(), {hidden:true});
    runInNewContext(code + '\nstartupError(failure)', {
      failure, inputEvents:{abort() {}}, voiceInput:null, failed:false, overlay:{style:{}},
      cod2StartCard:{fail(text, setup = false) { card = {text, setup}; }},
      document:{getElementById:() => retry}, showBar() {}, setMsg:text => { message=text; },
      location:{reload:() => ++reloads}, started:false, gameLaunch:null
    });
    assert.match(message, expected);
    if (String(failure).includes('EXE_ERR_INVALID_CD_KEY')) {
      assert.deepEqual(card, {text: 'No CD key. The game needs one to join servers.', setup: 'key'});
    } else {
      assert.deepEqual(card, {text: message, setup: false});
    }
    assert.equal(retry.hidden, false);
    assert.equal(retry.textContent, 'Reload');
    retry.dispatchEvent(new Event('click'));
    assert.equal(reloads, 1);
  }
});

// export-begin: app
test('a large shared profile offers the other edition without exposing a setting name', () => {
  const error = "Error during initialization:\nCan't create dvar 'example': 1280 dvars already exist\n";
  const show = scope => runInNewContext(failureCode + '\nstartupMessage(error)', {
    error,gameLaunch:{home,scope},GameLaunch:{scope:'cod2:/stock/:'}
  });
  assert.doesNotMatch(show('cod2:/stock/:'),/CoD2x/);
  const message = show('cod2:/:');
  assert.equal(message,'This config has too many settings for Original 1.3. Choose CoD2x on Home or use a smaller config.');
});
// export-end

test('an exception without a message still replaces startup progress with an error', () => {
  for (const error of [new Error(),new DOMException('', 'NotReadableError')]) {
    const message = runInNewContext(failureCode + '\nstartupMessage(error)', {error});
    assert.equal(message, String(error));
    assert.ok(message);
  }
});

test('a start that can keep no file says whether the disk is full, never the browser\u2019s own words', async () => {
  const code = failureCode;
  const full = 'This browser has no room left for CoD2 Unbound. Free some space on this computer, then launch again.';
  const other = 'This browser didn\u2019t let CoD2 Unbound save files. Close other tabs with it, or restart the browser, then launch again.';
  for (const [name, left, expected] of [['NotAllowedError', 'room', full], ['UnknownError', 'room', full],
      ['UnknownError', 'refused', other], ['NoModificationAllowedError', 'fine', other], ['UnknownError', 'never', other],
      ['NotAllowedError', 'fine', other]]) {
    const said = [], cards = [], record = [], retry = Object.assign(new EventTarget(), {hidden:true});
    let due;
    const reason = new DOMException('Permission denied', name);
    runInNewContext(code + '\nstartupError(reason)', {
      reason, inputEvents:{abort() {}}, voiceInput:null, failed:false, overlay:{style:{}}, console:{error() {}},
      cod2StartCard:{fail(text, setup, server) { cards.push([text, setup]); assert.equal(server, undefined); }}, Module:{gameWrote:line => record.push(line)},
      Cod2Fs:{refusedStorage:() => true, tryStorage:() => left === 'never' ? new Promise(() => {}) : Promise.resolve(left)},
      document:{getElementById:() => retry}, showBar() {}, setMsg:text => said.push(text), location:{},
      started:false, gameLaunch:null, setTimeout(fn, ms) { assert.equal(ms, 3000); due = fn; },
    });
    if (left === 'never') due();
    await new Promise(resolve => setTimeout(resolve));
    assert.deepEqual(said, [expected]);
    assert.deepEqual(cards, [[expected, false]]);
    assert.equal(retry.hidden, false);
    assert.deepEqual(record, [`The game could not start. ${name}: Permission denied`]);
  }
});

// export-begin: app
test('a chosen folder that is gone says so and where to choose it again, and a full disk is not blamed on it', async () => {
  const code = failureCode;
  const gone = 'CoD2 Unbound can\u2019t open your Call of Duty 2 folder any more. Choose it again in Settings \u203a Game Data \u203a Set Up Again, then launch again.';
  const files = 'Your game files could not be read. ';
  for (const [reason, opens, left, expected, setup] of [
    [new DOMException('Permission denied', 'NotAllowedError'), false, 'fine', gone, true],
    [new DOMException('A requested file could not be found', 'NotFoundError'), false, 'fine', gone, true],
    [new DOMException('Permission denied', 'NotAllowedError'), true, 'room', 'This browser has no room left for CoD2 Unbound. Free some space on this computer, then launch again.', false],
    [new DOMException('A requested file could not be found', 'NotFoundError'), true, 'fine', files + 'Set up again to add them.', true],
    [new DOMException('Full', 'QuotaExceededError'), true, 'room', files + 'Browser storage is full. Free some space, then reload. Your profile will be kept.', false],
    [new Error('That folder does not look like a CoD2 install.'), true, 'fine', files + 'That folder does not look like a CoD2 install.', false],
  ]) {
    const record = [];
    const told = await runInNewContext(code + '\nfolderMessage(reason, {})', {
      reason, DOMException, console:{error() {}}, setTimeout, Module:{gameWrote:line => record.push(line)}, crossOriginIsolated:true,
      Cod2Fs:{refusedStorage:({name}) => name === 'NotAllowedError', tryStorage:async () => left, folderOpens:async () => opens},
    });
    assert.deepEqual([...told], [expected, setup]);
    assert(record.length === 0 || record[0] === `The game could not start. ${reason.name}: ${reason.message}`);
    assert.equal(record.length, [gone, files + 'Set up again to add them.'].includes(expected) || left === 'room' && reason.name === 'NotAllowedError' ? 1 : 0);
  }
  // The place that the words name.
  const settings = name => readFileSync(new URL('../../src/web/launcher/src/' + name, import.meta.url), 'utf8');
  assert(settings('lib/jump.ts').includes('label: "Game Data"') && settings('components/settings-data.tsx').includes('>Set Up Again\u2026</Button>'));
});
// export-end

test('a game that stops after it started leaves the flag Home reads, once, and a failed start does not', () => {
  const code = failureCode;
  for (const started of [true, false]) {
    const stored = new Map();
    runInNewContext(code + '\nstartupError(new Error("Checksum mismatch"))', {
      inputEvents:{abort() {}}, voiceInput:null, failed:false, overlay:{style:{}},
      document:{getElementById:() => new EventTarget()}, showBar() {}, setMsg() {}, location:{},
      Module:{}, started, gameLaunch:{home:'http://127.0.0.1/', scope:'cod2:/:'}, GameLaunch:{scope:'cod2:/stock/:'},
      sessionStorage:{setItem:(k, v) => stored.set(k, v)},
    });
    // Home lives at the site root, the game page in an edition folder: the flag goes under Home's scope.
    assert.deepEqual([...stored.keys()], started ? ['cod2:/:stopped'] : []);
  }
});

test('a game that only lacks a CD key says so to Home, and is no crash', () => {
  const code = failureCode;
  // The engine hands over its sentence in the player's language, and says apart from it that the key is missing.
  for (const [reason, noKey, mark, end] of [['EXE_ERR_INVALID_CD_KEY', false, 'key', 'closed'],
      ['Error during initialization:\nA sentence in any language\n', true, 'key', 'closed'], ['Checksum mismatch', false, '1', 'stopped']]) {
    const stored = new Map(), ends = [];
    runInNewContext(code + '\nstartupError(reason, noKey)', {
      reason, noKey, inputEvents:{abort() {}}, voiceInput:null, failed:false, overlay:{style:{}},
      document:{getElementById:() => new EventTarget()}, showBar() {}, setMsg() {}, location:{},
      Module:{gameClosed() { ends.push('closed'); }, gameStopped() { ends.push('stopped'); }},
      started:true, gameLaunch:{home:'http://127.0.0.1/', scope:'cod2:/:'},
      sessionStorage:{setItem:(k, v) => stored.set(k, v)},
    });
    assert.deepEqual([[...stored], ends], [[['cod2:/:stopped', mark]], [end]]);
  }
});

test('a saved server that the game came up without says so on the starting card, and the player who ended one hears nothing', () => {
  const failure = failureCode + 'Object.assign(globalThis,GameStart.serverFailure(globalThis,startupError));';
  const frame = 'const {backgroundFrameComplete}=GameStart.installConnection({engine:Module,transport});';
  const start = ({server = {start:true}, idle = true} = {}) => {
    const cards = [], ends = [], lines = [], stored = new Map(), overlay = {style:{display:'grid'}}, timers = [], leaving = [];
    const saved = {idle, missing:server.map, server:{name:'LAN night'}, log:['one', 'two'], failed() { this.idle = false; return server; }};
    let asked = 0;
    const module = {gameClosed() { ends.push('closed'); }, gameStopped() { ends.push('stopped'); }, _Sys_WebFrame() { ++asked; }};
    const page = runInNewContext(failure + '\n' + frame + '\n({startupError, serverStuck, backgroundFrameComplete, clientState:GameStart.clientState(globalThis)})', {
      inputEvents:{abort() {}}, voiceInput:{reset() {}}, overlay, hostedHostRelay:'', enableBackgroundHost() {}, transport:{}, canvas:{focus() {}},
      failed:false, connectionState:0, joinedServer:null, document:{getElementById:() => new EventTarget()}, showBar() {}, setMsg() {}, console:{error() {}},
      Module:module, GameLaunch:{},
      setTimeout(fn, ms) { assert.equal(ms, 500); timers.push(fn); }, window:{addEventListener(type, fn) { if (type === 'beforeunload') leaving.push(fn); else assert(['pagehide','pageshow'].includes(type)); }},
      retryDisconnectFrame:false, backgroundClock:null, started:true, gameLaunch:{home:'https://play.invalid/', scope:'app:'}, sessionStorage:{setItem:(k, v) => stored.set(k, v)},
      gameCommand:line => lines.push(line), location:{}, input:{refreshHiddenCursor() {}},
      cod2StartCard:{fail(...card) { cards.push(JSON.parse(JSON.stringify(card))); }, close() { cards.push('closed'); }, open(home) { cards.push('open ' + home); }},
      cod2HostedServer:saved,
    });
    const report = state => page.clientState(state, null, false, false, null, null, false, false);
    // Half a second passes. The game answers with a finished frame, or is still busy with this one.
    const tick = (answers = true) => {
      const before = asked;
      timers.splice(0).forEach(fn => fn());
      if (answers && asked > before) page.backgroundFrameComplete();
    };
    return {page, cards, ends, lines, stored, overlay, saved, report, tick, asked:() => asked, leave:() => leaving.forEach(fn => fn())};
  };
  const told = {called:'LAN night', log:'one\ntwo\n'};

  // The map is missing: the game would show its own menu. It is no crash.
  const missing = start({server:{start:true, map:'mp_old_mill', name:'Old Mill'}});
  missing.report(0);
  assert.deepEqual(missing.cards, [['The server did not start.', false, {start:true, map:'mp_old_mill', name:'Old Mill', ...told}]]);
  assert.deepEqual([missing.lines, missing.ends, missing.stored.size, missing.overlay.style.display], [['quit'], ['closed'], 0, 'grid']);
  missing.report(1);
  missing.tick();
  assert.equal(missing.cards.length, 1);

  // Its settings wait. The map loads for longer than five seconds, and nothing is said meanwhile.
  const late = start();
  late.report(0);
  late.report(1);
  for (let half = 0; half < 4; half++) late.tick();
  for (let half = 0; half < 20; half++) late.tick(false);
  assert.deepEqual([late.cards, late.overlay.style.display], [[], 'grid']);
  late.saved.idle = false;
  late.page.backgroundFrameComplete();
  late.report(8);
  for (let half = 0; half < 12; half++) late.tick();
  assert.deepEqual([late.cards, late.lines, late.overlay.style.display], [['closed'], [], 'none']);

  // It waits, and then the map is missing.
  const later = start();
  later.report(0);
  later.tick();
  later.saved.missing = 'mp_old_mill';
  later.tick();
  assert.deepEqual([later.cards.length, later.lines], [1, ['quit']]);

  // It never runs, and the game doesn't say why: five seconds.
  const never = start();
  never.report(0);
  for (let half = 0; half < 9; half++) {
    never.tick();
    never.report(half % 2);
  }
  assert.equal(never.cards.length, 0);
  never.tick();
  assert.deepEqual([never.cards, never.lines, never.ends], [[['The server did not start.', false, {start:true, ...told}]], ['quit'], ['closed']]);

  // The player cancels, or the page fails otherwise.
  const canceled = start();
  canceled.report(0);
  for (let half = 0; half < 9; half++) canceled.tick();
  canceled.leave();
  for (let half = 0; half < 3; half++) canceled.tick();
  assert.deepEqual([canceled.cards, canceled.lines, canceled.saved.idle], [[], [], true]);
  assert.equal(canceled.asked(),9,'a canceled server start must not schedule another engine frame');
  const broken = start();
  broken.report(0);
  broken.page.startupError('Aborted(Cannot enlarge memory arrays)');
  for (let half = 0; half < 12; half++) broken.tick();
  assert.deepEqual([broken.cards.length, broken.lines], [1, []]);
  assert.equal(broken.asked(), 0, 'a fatal error cancels the pending frame request');

  // The map is damaged: the engine ends the start with an error of its own.
  const damaged = start();
  damaged.page.startupError('Error during initialization:\nA sentence\n');
  assert.deepEqual(damaged.cards[0].slice(1), [false, {start:true, ...told}]);
  assert.deepEqual([damaged.lines, damaged.ends], [[], ['stopped']]);
  // The engine itself gave up on the map. That is no crash.
  const gave = start({server:{start:true, map:'mp_old_mill', damaged:true}});
  gave.saved.broken = {map:'mp_old_mill'};
  gave.page.startupError('Error during initialization:\nA sentence\n');
  assert.deepEqual([gave.ends, gave.stored.size], [['closed'], 0]);
  // A later map, after the card is long gone: it comes back with the reason, and the game closes behind it.
  const stuck = start({server:{map:'mp_old_mill', damaged:true}, idle:false});
  stuck.page.serverStuck();
  assert.deepEqual(stuck.cards, ['open https://play.invalid/', ['The server stopped with an error.', false, {map:'mp_old_mill', damaged:true, ...told}]]);
  assert.deepEqual([stuck.lines, stuck.ends, stuck.stored.size, stuck.overlay.style.display], [['quit'], ['closed'], 0, 'grid']);
  // The page knows better than the server's log.
  const memory = start();
  memory.page.startupError('Aborted(Cannot enlarge memory arrays)');
  assert.match(memory.cards[0][0], /out of memory/);
  assert.equal(memory.cards[0][2], null);

  // It runs, or it did and the player ended it.
  for (const connection of [4, 8, 0]) {
    const played = start({idle:connection === 4});
    played.report(connection);
    played.tick();
    assert.deepEqual([played.cards, played.lines], [['closed'], []]);
  }
});

test('Save Log keeps only bounded, fixed startup events and waits for a click', async () => {
  const code = load('game_start.js') + `
    const {setMsg} = GameStart.installStatus({
      engineRecord:'test',card:{active:false},showLoading,runtimeReady,started
    });`;
  const button = Object.assign(new EventTarget(), {hidden:true});
  let saved, clicks = 0, revoked, words;
  const link = {click() { ++clicks; }};
  const setMsg = runInNewContext(code + '\nsetMsg', {
    document:{querySelector:() => ({content:'test'}), getElementById:() => button, createElement:() => link},
    showLoading({error, message}) {button.hidden=!error; words=message;}, runtimeReady:true, started:false, performance:{now:() => 23}, Blob,
    URL:{createObjectURL(blob) { saved = blob; return 'blob:test'; }, revokeObjectURL(url) { revoked = url; }},
    setTimeout:callback => callback()
  });
  for (let i=0; i<30; ++i) {
    setMsg('Loading private path');
    assert.equal(button.hidden, true);
    setMsg('Could not download private file', true);
  }
  setMsg('Unknown error with private values', true);
  setMsg('Download failed for /private/game.iwd (HTTP 503).', true);
  assert.equal(words, 'We couldn’t download a game file. Check your connection and reload.');
  setMsg('Could not check the game build. Reload to try again.', true);
  assert.equal(words, 'We couldn’t check the game’s version. Reload to try again.');
  assert.equal(button.hidden, false);
  assert.equal(saved, undefined);
  button.dispatchEvent(new Event('click'));
  assert.equal(clicks, 1);
  assert.equal(link.download, 'multiplayer-log.txt');
  assert.equal(revoked, 'blob:test');
  const lines = (await saved.text()).trim().split('\n');
  assert.equal(lines.length, 36);
  assert.ok(lines.every(line => !line.includes('private')));
  assert.equal(lines.at(-4), '23 ms  error - download');
  assert.equal(lines.at(-3), '23 ms  error - other');
  assert.equal(lines.at(-2), '23 ms  error - Game archive HTTP 503');
  assert.equal(lines.at(-1), '23 ms  error - Game version check failed');
});

test('invites accept one game server and an optional validated player name', () => {
  const api = tab().page();
  assert.equal(api.invitation('#servers'), null);
  const link = api.invitation('#join=192.0.2.1:28960&name=Lee%20Smith');
  assert.equal(link.address,'192.0.2.1:28960');
  assert.equal(link.name,'Lee Smith');
  for (const suffix of ['&name=Bob%3Bquit','&join=192.0.2.1:28961','&relay=other','&name=x&name=y'])
    assert.throws(() => api.invitation('#join=192.0.2.1:28960'+suffix));
  for (const [target,address] of [['192.0.2.1','192.0.2.1:28960'],['Play.Example.com','play.example.com:28960'],
    ['play.example.com:28961','play.example.com:28961']]) assert.equal(api.invitation('#join='+target).address,address);
  for (const target of ['','192.0.2.1:0','256.0.1.1:80','192.0.2.1:65536','127.1','play.example.com;quit','a%20b','[::1]:28960',
    'cod2x://connect+192.0.2.1','192.0.2.1:28960:1'])
    assert.throws(() => api.invitation('#join='+target));
});

// Cancel on the starting card: before the game has taken its request, and after, while it waits for the server.
function giveUp(from, start, taken, change) {
  const {page, location, history, sessionStorage} = tab();
  history.replaceState = (state, _, url) => { history.state = state; location.replace(url); };
  location.href = home + from;
  start(page());
  const key = page().scope + 'pending';
  if (change) sessionStorage.setItem(key, JSON.stringify({...JSON.parse(sessionStorage.getItem(key)), ...change}));
  if (taken) {
    const game = page().prepare();
    game.commit();
    assert.equal(sessionStorage.getItem(key), null);
  }
  const parent = {location:new URL(location.href), history};
  const card = runInNewContext(load('game_launch.js') + '\nGameLaunch', {URL, URLSearchParams, crypto, history:{}, sessionStorage, parent,
    location:new URL('index.html?start', home)});
  return card.cancelStart(parent.location.href);
}

test('a start that is given up goes back to where it began, before and after the game has taken it', () => {
  const join = edition => launcher => launcher.launch('192.0.2.2:28960', {}, edition);
  const hosted = '0a1b2c3d-0000-4000-8000-0123456789ab';
  const versions = [
    '',
    // export-begin: app
    'cod2x',
    // export-end
  ];
  for (const taken of [false, true]) {
    for (const edition of versions) {
      for (const list of ['#servers', '#favorites', '#recent']) assert.equal(giveUp(list, join(edition), taken), home + list);
      // An invitation or a sheet must not open again, also not from a changed request.
      for (const other of ['', '#home', '#join=192.0.2.2', '#setup', '#key']) {
        assert.equal(giveUp(other, join(edition), taken), home);
        assert.equal(giveUp('', join(edition), taken, {from:other}), home);
      }
    }
    assert.equal(giveUp('#servers', launcher => launcher.launch(null), taken), home, 'the menu is no join');
    assert.equal(giveUp('#hosting', launcher => launcher.launch(null, {}, '', undefined, undefined, undefined, hosted), taken), home + '#hosting');
    // export-begin: app
    assert.equal(giveUp('#library', launcher => launcher.launch(null, {}, '', null, undefined, {name:'one.dm_1'}), taken),
      home + '#library/demos/one.dm_1');
    // export-end
  }
});

test('Quit after a join goes to Home as before', () => {
  const {page, location} = tab();
  location.href = home + '#servers';
  page().launch('192.0.2.2:28960');
  assert.equal(page().prepare().home, home);
});

test('a late launch cannot clear a newer selection in the same tab', () => {
  const {page,location} = tab();
  page().launch(null,{renderer:'dx7'});
  const first = page().prepare();
  location.href = home;
  page().launch(null,{renderer:'dx9'});
  assert.throws(() => first.commit(),/launch request changed/);
  const next = page().prepare();
  assert.deepEqual([...next.args],['+set','r_rendererPreference','dx9']);
  next.commit();
  assert.equal(page().prepare(),null);
});

// export-begin: app
test('a recording starts in the chosen version from the chosen time, and Quit and Cancel come back to it', () => {
  const {page, location} = tab();
  const back = home + '#library/demos/toujane_sd.dm_1';
  page().launch(null, {name:'Pat'}, 'cod2x', null, undefined, {name:'toujane_sd.dm_1', time:92000});
  assert.equal(location.pathname, '/original/cod2x/cod2.html');
  assert.ok(!location.href.includes('toujane'), 'the address carries only the request’s name');
  const game = page().consume();
  assert.deepEqual([...game.args], ['+set', 'name', '"Pat"', '+demo', 'toujane_sd.dm_1', '92000']);
  assert.equal(game.home, back);

  location.href = home;
  page().launch(null, {}, '', null, undefined, {name:'toujane_sd.dm_1', time:0});
  assert.deepEqual([...page().prepare().args], ['+demo', 'toujane_sd.dm_1']);
  const current = location.href;
  location.href = home;
  assert.equal(page().cancelStart(current), back);
  assert.equal(page().cancelStart(current), home, 'the request is gone');

  const refused = [{name:'a+quit.dm_1'}, {name:'a b.dm_1'}, {name:'../a.dm_1'}, {name:'.a.dm_1'}, {name:'a.cfg'}, {}, null, 'a.dm_1',
    {name:'a.dm_1', time:-1}, {name:'a.dm_1', time:1.5}, {name:'a.dm_1', time:'5'}, {name:'a.dm_1', time:1e12}];
  for (const recording of refused) assert.throws(() => page().launch(null, {}, '', null, undefined, recording), /Invalid launch request/);
  assert.throws(() => page().launch('192.0.2.1:28960', {}, '', null, undefined, {name:'a.dm_1', time:0}), /Invalid launch request/);
});

test('a recording the game can’t be given by name plays from the one copy, and its own name leads back to it', () => {
  const {page, location} = tab();
  for (const name of ['Scout_2v2_tj#69_r1.dm_1', 'sunday evening.dm_1', 'Überfall größer.dm_1', '.a.dm_1', 'a+quit.dm_1']) {
    location.href = home;
    page().launch(null, {}, '', null, undefined, {name, time:92000, copied:true});
    const game = page().consume();
    assert.deepEqual([...game.args], ['+demo', '.watching/recording.dm_1', '92000']);
    assert.equal(game.copied, true);
    assert.equal(game.home, home + '#library/demos/' + encodeURIComponent(name));
  }
  location.href = home;
  page().launch(null, {}, '', null, undefined, {name:'toujane_sd.dm_1', time:0, copied:false});
  assert.equal(page().prepare().copied, false);
  for (const name of ['../a.dm_1', 'a\\b.dm_1', 'a\nb.dm_1', 'a b.cfg', '.dm_1'])
    assert.throws(() => page().launch(null, {}, '', null, undefined, {name, time:0, copied:true}), /Invalid launch request/);
  assert.throws(() => page().launch(null, {}, '', null, undefined, {name:'a.dm_1', time:0, copied:'yes'}), /Invalid launch request/);
});

test('a loadout chosen for one server travels with a join and never with a plain start', () => {
  const {page, location, sessionStorage} = tab();
  const loadout = 'b4b84cc0-3b2a-489e-a80c-36ffef482b56';
  page().launch('192.0.2.2:28960', {}, '', undefined, undefined, undefined, undefined, loadout);
  assert(!location.href.includes(loadout));
  assert.equal(page().prepare().loadout, loadout);
  assert.throws(() => page().launch(null, {}, '', undefined, undefined, undefined, undefined, loadout), /Invalid launch request/);
  assert.throws(() => page().launch('192.0.2.2:28960', {}, '', undefined, undefined, undefined, undefined, {}), /Invalid launch request/);
  page().launch('192.0.2.2:28960');
  assert.equal(page().prepare().loadout, undefined);
  const key = page().scope + 'pending';
  page().launch('192.0.2.2:28960', {}, '', undefined, undefined, undefined, undefined, loadout);
  sessionStorage.setItem(key, JSON.stringify({...JSON.parse(sessionStorage.getItem(key)), address: null}));
  assert.equal(page().prepare(), null);
});

test('the game page keeps the words from before the record was there, and plays on without a record', async () => {
  const code = load('game_start.js');
  const run = async load => {
    const calls = [], Module = {};
    class CoD2GameRecord {
      constructor(scope) { calls.push(scope); }
      line(text) { calls.push(text); }
      open() { calls.push('open'); }
      stopped(reason, extended) { calls.push([reason, extended]); }
      async closed() { calls.push('closed'); }
    }
    runInNewContext(code + '\nGameBrand.keepRecord(Module,gameLaunch,load)', {Module, URL, CoD2GameRecord, load, gameLaunch:{home:'http://127.0.0.1/', scope:'cod2:/:'}});
    Module.gameWrote('early');
    await new Promise(done => setTimeout(done));
    return {calls, Module};
  };
  const asked = [];
  const {calls, Module} = await run(async url => asked.push(url));
  assert.deepEqual(asked, ['http://127.0.0.1/home-game-record.js']);
  Module.gameWrote?.('running');
  Module.homeMounted();
  await new Promise(done => setTimeout(done));
  Module.gameStopped('gone');
  await Module.gameClosed();
  assert.deepEqual(calls, ['cod2:/:', 'early', 'running', 'open', ['gone', false], 'closed']);
  const without = await run(async () => { throw Error('offline'); });
  without.Module.gameWrote?.('running');
  without.Module.homeMounted?.();
  assert.deepEqual([without.calls, without.Module.gameStopped, without.Module.gameClosed], [[], undefined, undefined]);
});
// export-end
