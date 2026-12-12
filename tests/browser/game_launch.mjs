import {test} from 'node:test';
import {readFileSync} from 'node:fs';
import {runInNewContext} from 'node:vm';
import assert from 'node:assert/strict';

const load = name => readFileSync(new URL('../../src/web/' + name, import.meta.url), 'utf8');
const shell = load('shell.html');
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

test('only active matches contribute to a bounded, per-edition recent list', () => {
  const {page} = tab();
  const GameLaunch = page();
  const state = shell.slice(shell.indexOf('clientState: function'), shell.indexOf('onAbort: startupError'));
  const client = runInNewContext('({' + state + '})', {GameLaunch, Module:{}, gameLaunch:{}, failed:false,
    enableBackgroundHost() {}, transport:{}, voiceInput:{reset() {}}, canvas:{focus() {}}, overlay:{style:{}}});
  client.clientState(3, '192.0.2.1:1234');
  client.clientState(8, null);
  assert.deepEqual([...GameLaunch.readList('recent')], []);
  for (let i=1; i<=12; ++i) client.clientState(8,'192.0.2.'+i+':28960');
  client.clientState(8,'192.0.2.6:28960');
  const recent = [...page().readList('recent')];
  assert.equal(recent.length, 10);
  assert.equal(recent[0], '192.0.2.6:28960');
  assert.equal(recent[1], '192.0.2.12:28960');
  assert(!recent.includes('192.0.2.1:28960'));
});

test('Quit awaits the last profile write and offers a retry on storage failure', async () => {
  const block = shell.slice(shell.indexOf('var homeSyncTimer'), shell.indexOf('var homeReady'));
  for (const worker of [false,true]) {
    const retry = {};
    let moved, finish;
    const save = () => new Promise((ok,fail) => { finish = err => err ? fail(err) : ok(); });
    const ctx = {gameLaunch:{home}, Module:{}, clearInterval, window:{removeEventListener() {}},
      isWorkerfsBuild:() => worker, isWasmfsBuild:() => false, mirrorOpfsHomeOut:save,
      FS:{syncfs(read,cb) { assert(!read); save().then(() => cb(), cb); }},
      setMsg() {}, document:{getElementById:() => retry}, location:{replace(url) { moved = url; }}};
    const quit = runInNewContext(block + '\nreturnHome', ctx);
    const pending = quit();
    await new Promise(resolve => setImmediate(resolve));
    assert(!moved);
    finish(Error('storage full'));
    await pending;
    assert(!moved && retry.hidden === false);
    const next = retry.onclick();
    await new Promise(resolve => setImmediate(resolve));
    finish();
    await next;
    assert.equal(moved, home);
  }
});

test('the actual shell passes Join to callMain once, after startup settings', async () => {
  const block = shell.slice(shell.indexOf('async function startGame()'), shell.indexOf('// ---- Buttons'));
  for (const address of [null, '192.0.2.1:28960']) {
    const {page} = tab();
    page().launch(address);
    const calls = [];
    const start = runInNewContext(block + '\nstartGame', {
      started:false, GameConfig:{pending:() => null}, gameLaunch:page().consume(), document:{getElementById:() => ({})},
      canvas:{style:{}}, fileLine:{}, showBar() {}, setMsg() {}, requestAnimationFrame:cb => cb(),
      hasActiveProfile:async () => true, watchDisplayRate() {}, playerKeys:{load:async () => null},
      GAME_ARGS:[], FS:{chdir() {}}, FS_BASEPATH:'/cod2', Module:{callMain:args => calls.push([...args])},
    });
    await start();
    await start();
    assert.deepEqual(calls, [['+set','com_introPlayed','1', ...(address ? ['+connect',address] : [])]]);
  }
});

// export-begin: app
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
