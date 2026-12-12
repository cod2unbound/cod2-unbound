import {test} from 'node:test';
import {readFileSync} from 'node:fs';
import {runInNewContext} from 'node:vm';
import assert from 'node:assert/strict';

const load = name => readFileSync(new URL('../../src/web/' + name, import.meta.url), 'utf8');
const source = load('game_config.js');
const shell = load('shell.html');
const scope = 'cod2:/site/:';
const key = scope + 'preferences';

function fixture() {
  const values = new Map();
  const localStorage = {getItem:k => values.get(k), setItem:(k,v) => values.set(k,v)};
  const api = runInNewContext(source + '\nGameConfig', {localStorage});
  return {api, values};
}

test('rebuilds only typed settings and known bindings from a PC file', () => {
  const {api} = fixture();
  const parsed = api.parse([
    '// example', 'unbindall', 'bind W "+forward"', 'bind MOUSE2 "toggleads"',
    'bind F1 "vote yes"', 'seta sensitivity 2', 'set SENSITIVITY "3.25"',
    'seta r_mode "1600x900"', 'seta r_aspectRatio "wide 16:9"', 'seta r_aaSamples "4"',
    'seta con_inputBoxColor "0 0.1 0.5 1"', 'seta cg_drawFPS "Simple"',
    'seta r_filmTweakLightTint "1.2 1.1 .9"', 'seta name "Example"', 'seta sv_hostname "Test"',
    'seta unknown_setting "8"', 'exec another.cfg', 'connect nowhere',
  ].join('\r\n'));
  assert.equal(parsed.settings,7);
  assert.equal(parsed.bindings,3);
  assert.equal(parsed.omitted,5);
  assert.match(parsed.script,/^unbindall\n/);
  assert.match(parsed.script,/seta sensitivity "3.25"\n/);
  assert.match(parsed.script,/bind w "\+forward"\n/);
  assert.doesNotMatch(parsed.script,/Example|Test|unknown|exec|connect/);
  assert.equal(api.parse(parsed.script).script,parsed.script);
});

test('unsupported binds never erase the rest of the profile', () => {
  const {api} = fixture();
  const parsed = api.parse('unbindall\nbind W "+forward"\nbind x "wait; quit"\n');
  assert.equal(parsed.script,'bind w "+forward"\n');
  assert.equal(parsed.omitted,2);
  assert.equal(api.parse('unbindall\nseta cg_drawCrosshair 1').script,'seta cg_drawCrosshair "1"\n');
  assert.throws(() => api.parse('unbindall'));
});

test('ignores malformed data, compound commands and fields unrelated to player controls', () => {
  const {api} = fixture();
  for (const line of ['seta r_mode "1024x768; quit"', 'seta sensitivity "3"; quit',
        'seta sensitivity "Infinity"', 'seta sensitivity 1e500', 'seta r_fullscreen 3',
        'seta r_aaSamples 2147483648', 'seta r_filmTweakLightTint "1 2"',
        'seta name Test', 'seta net_socksServer example', 'seta ui_browserShowEmpty "1\nquit"',
        'seta r_rendererPreference "dx7+quit"', 'bind X "+forward;quit"', 'bind X "vstr test"',
        'bind Y "+forward" quit', 'bind WRONGKEY "+forward"', 'seta rate 25000\0',
        'seta whatever "1"', 'seta activeAction 1', 'bind mouse1 "say Test"'])
    assert.throws(() => api.parse(line));
  assert.throws(() => api.parse('a'.repeat(1024*1024+1)));
});

test('storage is revalidated and acknowledgment cannot clear a newer selection', () => {
  const {api,values} = fixture();
  const pending = api.parse('seta sensitivity 3').script;
  values.set(key,JSON.stringify({name:'Test',pending:pending+'quit\n'}));
  assert.throws(() => api.pending(scope));
  values.set(key,JSON.stringify({name:'Test',pending}));
  const older = api.pending(scope);
  const next = api.parse('seta sensitivity 4').script;
  values.set(key,JSON.stringify({name:'Other',pending:next}));
  older.applied();
  assert.equal(api.pending(scope).script,next);
  api.pending(scope).applied();
  assert.deepEqual(JSON.parse(values.get(key)),{name:'Other'});
  assert.equal(api.pending(scope),null);
});

test('first launch preserves imported graphics settings and hands the game clean data once', async () => {
  const {api,values} = fixture();
  const pending = api.parse('seta r_picmip 2\nseta r_mode "1280x720"\nseta r_gamma 1.1').script;
  values.set(key,JSON.stringify({pending}));
  const calls = [];
  const Module = {callMain:args => calls.push([...args])};
  const block = shell.slice(shell.indexOf('async function startGame()'),shell.indexOf('// ---- Buttons'));
  const start = runInNewContext(block + '\nstartGame', {
    started:false, GameConfig:api, gameLaunch:{scope,args:['+set','r_rendererPreference','dx9']},
    document:{getElementById:() => ({})}, canvas:{style:{}}, fileLine:{}, showBar() {}, setMsg() {},
    requestAnimationFrame:cb => cb(), hasActiveProfile:async () => false, watchDisplayRate() {},
    playerKeys:{load:async () => null}, GAME_ARGS:[], FS:{chdir() {}}, FS_BASEPATH:'/install', Module,
  });
  await start();
  assert(!calls[0].includes('r_picmip'));
  assert(!calls[0].includes('r_mode'));
  assert(calls[0].includes('r_picmip_bump'));
  assert.equal(Module.importedConfig.script,pending);
  assert(!calls[0].includes(pending));
  const seam = load('seams/common/09.inc');
  const body = seam.split('MAIN_THREAD_EM_ASM_INT({')[1].split('}, imported,')[0];
  const heap = new Uint8Array(32768);
  const transfer = runInNewContext('(function () {'+body+'})',{Module,$0:0,$1:heap.length,HEAPU8:heap});
  assert.equal(transfer(),1);
  assert.equal(new TextDecoder().decode(heap.slice(0,heap.indexOf(0))),pending);
  assert.equal(transfer(),0);
  assert(api.pending(scope));
  const finish = shell.slice(shell.indexOf('function finishConfigImport()'),shell.indexOf('async function returnHome()'));
  const saved = shell.slice(shell.indexOf('configSaved() {'),shell.indexOf('clientState: function'));
  const ack = runInNewContext(finish+'\n({'+saved+'}).configSaved',{Module,isWasmfsBuild:() => true});
  ack();
  assert.equal(api.pending(scope),null);
});

test('Join Server imports the source, connection, game type and ten visible filters', () => {
  const {api} = fixture();
  const options = {
    ui_netSource:[0,1,2], rate:[5000,25000], ui_joinGametype:[0,1,2,3,4,5,31],
    ui_browserShowEmpty:[0,1], ui_browserShowFull:[0,1], ui_browserShowPassword:[0,1],
    ui_browserShowNoPassword:[0,1], ui_browserShowPure:[0,1], ui_browserShowDedicated:[0,1],
    ui_browserMod:[-1,0,1], ui_browserFriendlyfire:[-1,0,1,2,3], ui_browserKillcam:[-1,0,1],
    ui_browserShowPunkBuster:[-1,0,1],
  };
  for (const [name,values] of Object.entries(options)) {
    for (const value of values) {
      const parsed = api.parse('seta '+name.toLowerCase()+' '+value);
      assert.equal(parsed.script, 'seta '+name+' "'+value+'"\n');
    }
    if (name !== 'rate') {
      for (const invalid of [values[0]-1, values.at(-1)+1])
        assert.throws(() => api.parse('seta '+name+' '+invalid), /No supported/);
    }
  }
  assert.throws(() => api.parse('seta ui_browserShowTourney 1'), /No supported/);
});
