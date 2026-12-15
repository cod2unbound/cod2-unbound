import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const load = name => readFileSync(new URL('../../src/web/'+name,import.meta.url),'utf8');
const form = load('launcher/index.html');
const source = ['game_launch.js','game_config.js','launcher/setup.js'].map(load).join('\n');
const event = {preventDefault() {}};

function page({paired=false,storage='cache',hash='',old={},sessionStorage,fs={},manifest=async () => null}={}) {
  const elements = {};
  for (const [,id] of form.matchAll(/\bid="([^"]+)"/g)) {
    assert(!elements[id],id);
    elements[id] = {
      setAttribute(k,v) {this[k]=v;}, focus() {}, click() {this.clicked=true;},
      showModal() {this.open=true;}, close() {this.open=false;},
    };
  }
  const state = new Map(Object.entries(old));
  const localStorage = {getItem:k => state.get(k),setItem:(k,v) => state.set(k,v)};
  const document = {getElementById:id => elements[id],body:{dataset:{storage}},baseURI:'https://site.test/play/'};
  const location = new URL(document.baseURI+hash);
  const api = runInNewContext(source+'\n;({launcherSetup,GameLaunch,GameConfig})',{
    document,localStorage,sessionStorage,location,URL,HostedAssets:{manifest},
    Cod2Fs:{hasFsAccess:() => false,hasOpfs:() => true,getCacheMeta:async () => null,...fs},
  });
  const key = api.GameLaunch.scope+'preferences';
  const preferences = () => api.GameLaunch.settings(JSON.parse(state.get(key) || '{}'));
  const saveSettings = (prefs,config=api.GameConfig.pending(api.GameLaunch.scope)) => {
    state.set(key,JSON.stringify({...api.GameLaunch.settings(prefs),pending:config?.script}));
  };
  api.launcherSetup({paired,preferences,saveSettings});
  return {e:elements,state,key,location,next:() => elements.walkthrough.onsubmit(event)};
}

test('Open Game presents setup on #home, never after skipping it and quitting', () => {
  for (const dismiss of [e => e.later.onclick(), e => e.setup.oncancel(event)]) {
    const {e,state} = page({paired:true,hash:'#home'});
    assert(e.setup.open);
    dismiss(e);
    const old = Object.fromEntries(state);
    assert(!page({paired:true,old}).e.setup.open);
    assert(!page({paired:true,old,hash:'#home'}).e.setup.open);
  }
  assert(!page({paired:true,hash:'#join=127.0.0.1:28993'}).e.setup.open);
});

test('returning from a server link skips setup only in the tab that launched the game', () => {
  for (const edition of ['', 'stock', 'cod2x']) {
    const values = new Map();
    const sessionStorage = {getItem:k => values.get(k), setItem:(k,v) => values.set(k,v), removeItem:k => values.delete(k)};
    const location = new URL('https://site.test/play/index.html#servers');
    const replace = url => { location.href = url; };
    location.replace = replace;
    const game = () => runInNewContext(load('game_launch.js')+'\nGameLaunch', {
      URL, URLSearchParams, location, sessionStorage, crypto, history:{replaceState:(_,__,url) => replace(url)},
    });
    const paired = !!edition;
    assert(!page({paired,hash:'#servers',sessionStorage}).e.setup.open);
    game().launch('127.0.0.1:28993',{},edition);
    assert(page({paired,sessionStorage}).e.setup.open);
    location.href = game().consume().home;
    const returned = page({paired,hash:location.hash,sessionStorage});
    assert(!returned.e.setup.open);
    returned.e.reopenSetup.onclick();
    assert(returned.e.setup.open);
    assert(page({paired,hash:'#home'}).e.setup.open);
  }
});

test('first visit checks both manifests only on request, then saves reviewed settings and opens Servers',async () => {
  const paths = [];
  const {e,state,key,location,next} = page({paired:true,manifest:async url => {paths.push(url.pathname);return {};}});
  assert(e.setup.open);
  assert.deepEqual(paths,[]);
  e.setupContent.scrollTop = 120;
  await next();
  assert.equal(e.setupContent.scrollTop,0);
  assert.deepEqual(paths,['/play/stock/game-data/','/play/cod2x/game-data/']);
  assert(e.pickInstall.hidden && !e.next.disabled && e.later.hidden);
  next();
  assert(!e.keyStep.hidden);
  assert(!form.match(/id="keyStep"[\s\S]*?<\/div>/)[0].includes('<input'));
  next();
  const file = text => e.setupFile.onchange({target:{files:[{size:text.length,text:async () => text}]}});
  await file('exec other.cfg');
  assert.match(e.setupProblem.textContent,/No supported/);
  await file('seta ui_joinGametype 1\nbind w "+forward"\nseta name Sample');
  assert.match(e.setupReview.textContent,/1 setting and 1 binding. 1 line left out/);
  assert(!state.has(key));
  e.setupName.value = 'bad;name';
  next();
  assert.match(e.setupProblem.textContent,/31 characters/);
  assert(!state.has(key));
  e.setupName.value = '^2Pilot';
  next();
  assert.equal(e.nameSummary.textContent,'^2Pilot');
  const saved = JSON.parse(state.get(key));
  assert.equal(saved.name,'^2Pilot');
  assert.equal(saved.pending,'seta ui_joinGametype "1"\nbind w "+forward"\n');
  e.later.onclick();
  assert(!e.setup.open);
  assert.equal(location.hash,'#servers');
  const returning = page({old:Object.fromEntries(state)});
  assert(!returning.e.setup.open);
  returning.e.reopenSetup.onclick();
  assert(returning.e.setup.open);
  assert.equal(returning.e.setupName.value,'^2Pilot');
});

test('picker cancellation, insufficient space, retries and navigation keep the correct folder state',async () => {
  let picks=0;
  const {e,next} = page({fs:{
    hasFsAccess:() => true,
    async pickDirectory() {
      if (++picks===1) throw new DOMException('cancelled','AbortError');
      return {kind:'directory'};
    },
    async ingestHandle(handle,report) {
      report({phase:'copy',bytesTotal:1234567,bytesDone:0,fileIndex:1,fileCount:1});
      assert(!e.copyProgress.hidden && e.previous.disabled);
      if (picks===2) throw new DOMException('full','QuotaExceededError');
      return {files:[{size:1234567}]};
    },
  }});
  await next();
  assert(e.next.disabled);
  await e.pickInstall.onclick();
  assert(e.next.disabled && !e.setupProblem.textContent);
  await e.pickInstall.onclick();
  assert(e.next.disabled && e.copyProgress.hidden);
  assert.match(e.setupProblem.textContent,/enough browser storage/);
  await e.pickInstall.onclick();
  assert(!e.next.disabled);
  next();
  e.previous.onclick();
  assert(!e.next.disabled && !e.dataStep.hidden);
  next(); next();
  e.setupName.value = 'Discard';
  e.later.onclick();
  assert.equal(e.nameSummary.textContent,'Game profile');
  assert.match(e.dataSummary.textContent,/2 MB/);
  next();
  assert(!e.setup.open);
});

test('direct access, folder input, existing cache and deferred selection follow their own paths',async () => {
  const direct = page({storage:'direct',fs:{
    getSavedHandle:async () => null, enumerateInstall:async () => ({files:[{size:100}]})
  }});
  await direct.next();
  await direct.e.dropZone.ondrop({...event,dataTransfer:{items:[{getAsFileSystemHandle:async () => ({kind:'directory'})}]}});
  assert.match(direct.e.fileStatus.textContent,/selected folder/);
  const fallback = page({fs:{folderFiles:files => files,cacheFolderFiles:async files => ({files})}});
  await fallback.next();
  fallback.e.pickInstall.onclick();
  assert(fallback.e.folderInput.clicked);
  await fallback.e.folderInput.onchange({target:{files:[{size:9000}]}});
  assert.match(fallback.e.fileStatus.textContent,/browser storage/);
  const cached = page({fs:{getCacheMeta:async () => ({files:[{size:999}]})}});
  await cached.next();
  assert(!cached.e.next.disabled);
  const later = page();
  await later.next();
  later.e.later.onclick();
  later.next();
  later.e.later.onclick();
  assert.match(later.e.dataSummary.textContent,/when you launch/);
  assert(!page({hash:'#servers'}).e.setup.open);
});

test('Game files shows the PC installation guide only until the files are available',async () => {
  const absent = page();
  await absent.next();
  assert.equal(absent.e.folderGuide.hidden,false);
  assert.match(form, /id="folderGuide">Install Call of Duty 2 with Steam on a PC, then choose the game folder\./);
  assert.match(form, /href="https:\/\/cod2unbound\.com\/guides" target="_blank" rel="noopener noreferrer">Game files guide/);
  const cached = page({fs:{getCacheMeta:async () => ({files:[{size:999}]})}});
  await cached.next();
  assert.equal(cached.e.folderGuide.hidden,true);
  const hosted = page({manifest:async () => ({})});
  await hosted.next();
  assert.equal(hosted.e.folderGuide.hidden,true);
});

test('a late manifest response cannot change a newly reopened setup',async () => {
  let resolve;
  const {e,next} = page({manifest:() => new Promise(done => {resolve=done;})});
  const waiting = next();
  e.setup.oncancel(event);
  e.setup.close();
  e.reopenSetup.onclick();
  resolve({});
  await waiting;
  assert(!e.welcome.hidden && e.dataStep.hidden && !e.next.disabled);
});

test('launcher reuses cached files while a direct visit still checks the installation',async () => {
  const shell = load('shell.html');
  const block = shell.slice(shell.indexOf('async function afterRuntime()'),shell.indexOf('function frameMeter()'));
  const meta = {files:[{path:'main/iw_00.iwd'}]};
  for (const [launch, direct, expected] of [[true,false,'cache'],[false,false,'handle'],[true,true,'handle']]) {
    const calls = [];
    const start = runInNewContext(block+'\nafterRuntime',{
      transport:{configureRuntime() {}}, Module:{}, configureFsBackend() {},
      HostedAssets:{manifest:async () => null}, GameLaunch:{siteRelay:async () => null}, gameRelay:null, gameLaunch:launch,
      setup:{}, pickBtn:{}, changeBtn:{style:{}}, clearBtn:{style:{}}, setBusy() {},
      Cod2Fs:{hasFsAccess:() => true, hasOpfs:() => true,
        getCacheMeta:async () => {assert(!direct);return meta;},
        getSavedHandle:async () => {calls.push('handle');return {};}, queryHandlePermission:async () => 'granted'},
      isWorkerfsBuild:() => direct, ingestAndBoot:async () => {},
      bootFromCache:async data => {assert.equal(data,meta);calls.push('cache');},
    });
    await start();
    assert.deepEqual(calls,[expected]);
  }
});
