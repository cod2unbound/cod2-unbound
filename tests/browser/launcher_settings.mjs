import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const load = name => readFileSync(new URL('../../src/web/'+name,import.meta.url),'utf8');
const form = load('launcher/index.html');
const source = ['game_launch.js','game_config.js','launcher/settings.js','launcher/home.js'].map(load).join('\n');
const event = {preventDefault() {}};

function page({saved={},recent=[],favorites=[],hash='home',fs={},fetch,locks,confirm}={}) {
  const elements = {}, events = {}, calls = [], priorities = [];
  let focus, reply;
  for (const [,id] of form.matchAll(/\bid="([^"]+)"/g)) {
    assert(!elements[id],id);
    elements[id] = {
      id,value:'',children:[],options:[{value:''}],
      setAttribute(k,v) {this[k]=v;}, focus() {focus=id;}, append(...nodes) {this.children.push(...nodes);},
      replaceChildren() {this.children=[];}, showModal() {this.open=true;}, close(value = '') {this.returnValue=value;this.open=false;this.onclose?.();},
    };
  }
  const key = 'cod2:/site/:preferences';
  const data = new Map([[key,JSON.stringify(saved)]]);
  data.set('cod2:/site/:recent',JSON.stringify(recent));
  data.set('cod2:/site/:favorites',JSON.stringify(favorites));
  const storage = {getItem:k => data.get(k),setItem:(k,v) => data.set(k,v)};
  const document = {
    getElementById:id => elements[id], createElement:() => ({append() {}}),
    body:{dataset:{layout:'paired',revision:'a'.repeat(64)},classList:{toggle(){}}},
    querySelectorAll:selector => selector === '[data-settings]' ? [elements.player,elements.configChip] : [],
  };
  const location = new URL('https://example.invalid/site/?relay=/route#'+hash);
  location.replace = () => {};
  const history = {replaceState(_state,_title,hash) {location.hash=hash;}};
  const system = {matches:false,addEventListener(k,fn) {this[k]=fn;}};
  class LauncherServers {
    servers = new Map();
    unresolved = new Map();
    unanswered = new Set();
    stop(_message, keepRows) { if (!keepRows) this.servers.clear(); }
    preferList(first) { priorities.push([...first].filter(Boolean)); }
    async refresh(relay,invite,first) {
      this.preferList(first);
      calls.push(relay);
      if (invite) reply = extended => {
        this.servers.set(invite.address,{extended});
        invite.join();
      };
    }
  }
  runInNewContext(source,{URL,URLSearchParams,location,history,document,localStorage:storage,sessionStorage:storage,
    TextEncoder,TextDecoder,crypto,AbortController,setTimeout,clearTimeout,fetch,matchMedia:() => system,
    addEventListener:(k,fn) => events[k]=fn,CoD2GameTransport:class {},LauncherServers,
    Cod2Fs:fs,launcherSetup() {},confirm,navigator:{locks,storage:{persisted:async () => false}}});
  return {e:elements, data, get reply() { return reply; }, key, system, events, calls, priorities, focus:() => focus, theme:() => document.body.dataset.theme,
    go(tab) {location.hash=tab;events.hashchange({type:'hashchange'});}};
}

test('no automatic refresh without an explicit opt-in, including a direct Servers link',() => {
  for (const autoRefresh of [undefined,false,'true',1]) {
    const p = page({saved:{page:{autoRefresh}},hash:'servers'});
    p.go('favorites');
    p.go('home');
    p.go('recent');
    assert.deepEqual(p.calls,[]);
  }
});

test('one refresh per visit, including restored pages, and no launcher flags in a game ticket',() => {
  const {e,calls,go,data,key,events} = page();
  e.player.onclick();
  e.autoRefresh.checked = true;
  e.options.onsubmit(event);
  assert.equal(JSON.parse(data.get(key)).page.autoRefresh,true);
  go('servers');
  go('favorites');
  go('recent');
  assert.deepEqual(calls,['/route']);
  events.pagehide();
  events.pageshow({persisted:true});
  assert.equal(calls.length,2);
  go('home');
  go('servers');
  assert.equal(calls.length,3);
  e.launch.onclick();
  const ticket = JSON.parse(data.get('cod2:/site/cod2x/:pending'));
  for (const field of ['page','autoRefresh','appearance']) assert(!(field in ticket));
});

test('changing lists during a refresh gives priority to the visible saved addresses', () => {
  const recent = ['192.0.2.1:28960'], favorites = ['192.0.2.2:28960'];
  const p = page({recent,favorites,hash:'servers',saved:{page:{autoRefresh:true}}});
  p.go('favorites');
  p.go('recent');
  assert.deepEqual(p.calls,['/route']);
  assert.deepEqual(p.priorities,[[...recent,...favorites],favorites,recent]);
});

test('editing the address search during refresh updates priority without starting another refresh', async () => {
  const favorites = ['192.0.2.1:28960'];
  const {e, calls, priorities} = page({hash:'servers', favorites});
  const target = '192.0.2.2:28960';
  e.search.value = target;
  e.search.oninput();
  assert.deepEqual(calls, []);
  await e.refresh.onclick();
  assert.deepEqual(priorities.at(-1), [target, ...favorites]);
  e.search.value = '';
  e.search.oninput();
  assert.deepEqual(priorities.at(-1), favorites);
  e.search.value = '  192.0.2.3:28960  ';
  e.search.oninput();
  assert.deepEqual(priorities.at(-1), ['192.0.2.3:28960', ...favorites]);
  assert.deepEqual(calls, ['/route']);
});

test('manual refresh keeps the chosen game type even if no matching rows have replied', async () => {
  const {e,calls} = page({hash:'servers'});
  const selected = {value:'tdm',selected:true};
  e.mode.options.push(selected);
  e.mode.value = selected.value;
  await e.refresh.onclick();
  assert.deepEqual(calls,['/route']);
  assert.equal(e.mode.options[1],selected);
  assert.equal(e.mode.value,'tdm');
});

test('a join link uses the saved client only when the server version is unknown', () => {
  for (const preferExtended of [false,true]) {
    for (const extended of [null,false,true]) {
      const p=page({hash:'join=127.0.0.1:28993', saved:{preferExtended}});
      p.reply(extended);
      const edition=(extended ?? preferExtended) ? 'cod2x' : 'stock';
      const ticket=JSON.parse(p.data.get('cod2:/site/'+edition+'/:pending'));
      assert.equal(ticket.address,'127.0.0.1:28993');
      assert.equal(ticket.edition,edition);
      assert.equal(JSON.parse(p.data.get(p.key)).preferExtended,preferExtended);
    }
  }
});

test('a same-tab invite waits for Setup and only the latest target launches', () => {
  const p = page();
  p.e.setup.showModal();
  p.go('join=127.0.0.1:28993');
  p.go('join=127.0.0.1:28994&name=Lee');
  assert.deepEqual(p.calls,[]);
  p.e.setup.close('finish');
  assert.deepEqual(p.calls,['/route']);
  p.reply(true);
  const ticket = JSON.parse(p.data.get('cod2:/site/cod2x/:pending'));
  assert.equal(ticket.address,'127.0.0.1:28994');
  assert.equal(ticket.name,'Lee');
});

test('Setup protects against a late reply and dropping the invitation prevents a launch', () => {
  for (const action of ['finish','cancel','home','favorites','pagehide']) {
    const p = page({hash:'join=127.0.0.1:28993'});
    const stale = p.reply;
    p.e.setup.showModal();
    stale(false);
    const key = 'cod2:/site/stock/:pending';
    assert(!p.data.has(key));
    if (action === 'pagehide') p.events.pagehide();
    if (['home','favorites'].includes(action)) p.go(action);
    p.e.setup.close(action === 'cancel' ? '' : 'finish');
    stale(false);
    assert(!p.data.has(key));
    if (action === 'finish') {
      assert.equal(p.calls.length,2);
      p.reply(false);
      assert.equal(JSON.parse(p.data.get(key)).address,'127.0.0.1:28993');
    } else assert.equal(p.calls.length,1);
  }
});

test('a guest can retry a timed-out invitation until leaving the list or refreshing all', async () => {
  const address = '127.0.0.1:28993', hash = 'join=' + address + '&name=Lee%20Smith';
  for (const extended of [false,true]) {
    const p = page({hash,saved:{name:'Pat'}});
    assert(p.e.first.hidden);
    // The failed check ends with an empty list and enables Refresh.
    p.e.refresh.disabled = false;
    p.e.search.oninput();
    assert.equal(p.e.first.hidden,false);
    assert.equal(p.e.first.textContent,'Retry Join');
    assert(p.e.noServers.textContent.includes(address));
    const stale = p.reply;
    await p.e.first.onclick();
    assert(p.e.first.hidden);
    assert.notEqual(p.reply,stale);
    const key = 'cod2:/site/' + (extended ? 'cod2x' : 'stock') + '/:pending';
    stale(extended);
    assert(!p.data.has(key));
    p.reply(extended);
    const ticket = JSON.parse(p.data.get(key));
    assert.equal(ticket.address,address);
    assert.equal(ticket.name,'Lee Smith');
    assert.equal(JSON.parse(p.data.get(p.key)).name,'Pat');
  }
  for (const action of ['refresh','recent','home']) {
    const p = page({hash});
    if (action === 'refresh') await p.e.refresh.onclick();
    else { p.go(action); p.go('servers'); }
    p.e.refresh.disabled = false;
    p.e.search.oninput();
    assert.equal(p.e.first.textContent,'Refresh Server List');
    assert(!p.e.noServers.textContent.includes(address));
    const previous = p.reply;
    await p.e.first.onclick();
    assert.equal(p.reply,previous);
  }
});

test('a late invitation reply cannot launch after the player changes lists', () => {
  const hash = 'join=127.0.0.1:28993';
  for (const edition of ['stock','cod2x']) {
    const key = 'cod2:/site/' + edition + '/:pending';
    for (const tab of ['favorites','recent','home']) {
      const p = page({hash});
      p.go(tab);
      p.go('servers');
      p.reply(edition === 'cod2x');
      assert.equal(p.data.has(key), false, tab);
      assert.deepEqual(p.calls, ['/route']);
    }
    const auto = page({hash, saved:{page:{autoRefresh:true}}});
    auto.go('favorites');
    auto.go('recent');
    auto.reply(edition === 'cod2x');
    assert.deepEqual(auto.calls, ['/route','/route']);
    assert.equal(auto.data.has(key), false);

    const p = page({hash});
    p.reply(edition === 'cod2x');
    assert.equal(JSON.parse(p.data.get(key)).address, '127.0.0.1:28993');
  }
});

test('Cancel restores system appearance, tab keys wrap, and version selection keeps page settings',() => {
  const {e,theme,system,focus,data,key} = page();
  e.configChip.onclick();
  assert.equal(focus(),'configTab');
  e.configTab.onkeydown({...event,key:'Home'});
  assert.equal(focus(),'generalTab');
  e.generalTab.onkeydown({...event,key:'ArrowLeft'});
  assert.equal(focus(),'aboutTab');
  assert.equal(e.aboutTab['aria-selected'],'true');
  e.generalTab.onclick();
  e.appearance.value='light';
  e.appearance.onchange();
  assert.equal(theme(),'light');
  e.settings.close();
  assert.equal(theme(),'dark');
  system.matches=true;
  system.change();
  assert.equal(theme(),'light');
  e.player.onclick();
  e.appearance.value='dark';
  e.options.onsubmit(event);
  e.version.value='stock';
  e.version.onchange();
  assert.equal(JSON.parse(data.get(key)).page.appearance,'dark');
  assert.equal(theme(),'dark');
});

test('file status checks cached file sizes only on request',async () => {
  const reads=[];
  const files = [{path:'main/one.iwd',size:10},{path:'main/two.iwd',size:20}];
  const {e} = page({fs:{hasOpfs:() => true,getCacheMeta:async () => ({files}),
    readCached:async file => {reads.push(file.path);return {size:10};}}});
  e.player.onclick();
  e.dataTab.onclick();
  await Promise.resolve();
  assert.deepEqual(reads,[]);
  await e.checkFiles.onclick();
  assert.deepEqual(reads,files.map(f=>f.path));
  assert.match(e.dataInfo.textContent,/changed size/);
});

test('only a requested, valid launcher revision establishes update status',async () => {
  for (const [result,expected] of [['a'.repeat(64),/current launcher/],['b'.repeat(64),/different launcher/],['',/Could not check/]]) {
    let calls=0;
    const {e} = page({fetch:async (url,options) => {
      assert.equal(url,'launcher-revision.txt');
      assert.equal(options.cache,'no-store');
      ++calls;
      return {ok:true,text:async () => result};
    }});
    e.player.onclick();
    e.updatesTab.onclick();
    assert.equal(calls,0);
    await e.checkUpdate.onclick();
    assert.equal(calls,1);
    assert.match(e.updateInfo.textContent,expected);
  }
});

test('Game Data reviews only installed game-home archives under the player lock',async () => {
  const values = async function* (...files) { yield* files; };
  const makeFile = (name,size,lastModified) => ({
    name,kind:'file',getFile:async () => ({size,lastModified}),
  });
  const dir = (name,...entries) => ({name,kind:'directory',values:() => values(...entries)});
  const home = dir('home',
    dir('mod',makeFile('map.iwd',100,20),makeFile('map.iwd.tmp',50,5)),
    dir('main',makeFile('map.IWD',200,10),dir('players',makeFile('backup.iwd',33,4))),
    dir('players',makeFile('private.iwd',70,2)),makeFile('unrelated.iwd',44,5));
  let held = false, opens = 0;
  const {e} = page({fs:{hasOpfs:() => true,async opfsHomeDir(create) {
    assert.equal(create,false);
    assert.ok(held);
    opens++;
    return home;
  }},locks:{async request(key, options, fn) {
    assert.equal(key,'cod2-player-home');
    assert.equal(options.ifAvailable,true);
    held = true;
    try {return await fn({});} finally {held = false;}
  }}});
  e.player.onclick();
  e.dataTab.onclick();
  assert.equal(opens,0);
  await e.reviewDownloads.onclick();
  assert.equal(opens,1);
  assert.deepEqual(e.downloadList.children.map(x => x.textContent),['main/map.IWD · 200 B','mod/map.iwd · 100 B']);
  assert.match(e.downloadInfo.textContent,/2 files.*300 B/);
  assert.equal(held,false);
});

test('nested server mods count separately and removal uses the reviewed folder',async () => {
  const file = (size) => ({
    kind:'file',name:'map.iwd',
    async getFile() { return {size,lastModified:size}; },
    async isSameEntry(other) { return this===other; },
  });
  const dir = (name,...entries) => ({
    name,kind:'directory',
    async *values() { yield* entries; },
    async getDirectoryHandle(key) { return entries.find(entry => entry.name===key); },
    async getFileHandle(key) { assert.equal(key,'map.iwd'); return entries[0]; },
    async removeEntry(key) {
      assert.equal(name,'cup');
      assert.equal(key,'map.iwd');
      entries.shift();
    },
  });
  const home=dir('home',dir('mods',dir('league',file(100)),dir('cup',file(200)),
      dir('Players',file(300)),dir('profiles',file(400)),dir('demos',file(500)),
      dir('extra',dir('too-deep',file(600)))));
  const {e} = page({
    fs:{hasOpfs:() => true,opfsHomeDir:async () => home},
    locks:{request:async (key,options,fn) => fn({})},
    confirm(message) { assert.match(message,/mods\/cup\/map\.iwd/); return true; },
  });
  await e.reviewDownloads.onclick();
  assert.match(e.downloadInfo.textContent,/2 files.*300 B/);
  assert.deepEqual(e.downloadList.children.map(x => x.textContent),
    ['mods/league/map.iwd · 100 B','mods/cup/map.iwd · 200 B']);
  e.downloadList.selectedIndex=1;
  await e.removeDownload.onclick();
  assert.match(e.downloadInfo.textContent,/1 file.*100 B/);
  assert.equal(e.downloadList.children[0].textContent,'mods/league/map.iwd · 100 B');
});

test('removing a download requires confirmation, exclusive access and the same file',async () => {
  let allow = false, busy = false, changed = false, gone = false, held = false;
  const file = {
    name:'map.iwd',kind:'file',
    isSameEntry:async other => file === other,
    getFile:async () => ({size:100,lastModified:changed ? 2 : 1}),
  };
  const mod = {
    name:'mod',kind:'directory',
    async *values() { if (!gone) yield file; },
    async getFileHandle(name) { assert.equal(name,file.name); return file; },
    async removeEntry(name) { assert.ok(held); assert.equal(name,file.name); gone=true; },
  };
  const home = {
    async *values() { yield mod; },
    async getDirectoryHandle(name) { assert.equal(name,mod.name); return mod; },
  };
  const {e} = page({
    fs:{hasOpfs:() => true,opfsHomeDir:async () => home},
    locks:{async request(key, options, fn) {
      held = !busy;
      try { return await fn(held ? {} : null); } finally { held = false; }
    }},
    confirm(message) { assert.match(message,/mod\/map\.iwd/); return allow; },
  });
  await e.reviewDownloads.onclick();
  e.downloadList.selectedIndex=0;
  await e.removeDownload.onclick();
  assert.equal(gone,false);
  allow = busy = true;
  await e.removeDownload.onclick();
  assert.match(e.downloadInfo.textContent,/other tab/);
  assert.equal(gone,false);
  busy = false;
  await e.reviewDownloads.onclick();
  changed = true;
  await e.removeDownload.onclick();
  assert.match(e.downloadInfo.textContent,/changed/);
  assert.equal(gone,false);
  await e.reviewDownloads.onclick();
  await e.removeDownload.onclick();
  assert.ok(gone);
  assert.match(e.downloadInfo.textContent,/No downloaded/);
});

function downloads({limit,accept = true,busy = false} = {}) {
  const MiB = 1024*1024;
  const removed = [], prompts = [];
  let held = false, finish;
  const file = (name,mb,time) => ({
    name,kind:'file',getFile:async () => ({size:mb*MiB,lastModified:time}),
    async isSameEntry(other) { return this===other; },
  });
  const dir = (name,...entries) => ({
    name,kind:'directory',
    async *values() { yield* entries; },
    async getDirectoryHandle(key) { return entries.find(e=>e.name===key); },
    async getFileHandle(key) { return entries.find(e=>e.name===key); },
    async removeEntry(key) {
      assert(held);
      const index = entries.findIndex(e=>e.name===key);
      assert(index>=0);
      entries.splice(index,1);
      removed.push(name+'/'+key);
    },
  });
  const home=dir('home',dir('main',file('map.iwd',100,2),file('map.iwd.tmp',800,0),
    dir('players',file('saved.iwd',800,0))),dir('mods',dir('league',file('map.iwd',101,1))),
    dir('other',file('new.IWD',450,3)));
  const p=page({saved:{page:{downloadLimit:limit}},
    confirm(message) { prompts.push(message); return accept; },
    fs:{hasOpfs:() => true,opfsHomeDir:async () => home},
    locks:{request(key,options,fn) {
      assert.equal(key,'cod2-player-home');
      assert.equal(options.ifAvailable,true);
      held=!busy;
      return finish=Promise.resolve(fn(held ? {} : null)).finally(()=>{held=false;});
    }},
  });
  return {...p,removed,prompts,async done() { await finish; await new Promise(resolve=>setImmediate(resolve)); }};
}

test('automatic download cleanup is off unless a player selects and confirms a limit',async () => {
  for (const limit of [undefined,0,-1,true,'512',513]) {
    const p=downloads({limit,accept:false});
    p.e.player.onclick();
    assert.equal(p.e.downloadLimit.value,'0');
    p.e.downloadLimit.value='512';
    p.e.options.onsubmit(event);
    await p.done();
    assert.equal(p.e.settings.open,true);
    assert.match(p.prompts[0],/oldest/i);
    assert.match(p.prompts[0],/both editions/i);
    assert.deepEqual(p.removed,[]);
    assert.equal(JSON.parse(p.data.get(p.key)).page.downloadLimit,limit);
  }
});

test('confirmed download limit removes only the oldest installed archives and is independent of edition',async () => {
  const p=downloads();
  p.e.player.onclick();
  p.e.downloadLimit.value='512';
  p.e.options.onsubmit(event);
  await p.done();
  assert.equal(p.e.settings.open,false);
  assert.equal(p.prompts.length,1);
  assert.deepEqual(p.removed,['league/map.iwd','main/map.iwd']);
  assert.match(p.e.notice.textContent,/2 files/);
  p.e.version.onchange();
  assert.equal(JSON.parse(p.data.get(p.key)).page.downloadLimit,512);
  p.e.player.onclick();
  assert.equal(p.e.downloadLimit.value,'512');
  p.e.downloadLimit.value='0';
  p.e.options.onsubmit(event);
  assert.equal(JSON.parse(p.data.get(p.key)).page.downloadLimit,0);
  assert.equal(p.prompts.length,1);
});

test('saved download limits apply on return, respect a busy game and ignore stale tab choices',async () => {
  const enabled=downloads({limit:512});
  await enabled.done();
  assert.deepEqual(enabled.removed,['league/map.iwd','main/map.iwd']);
  const busy=downloads({limit:512,busy:true});
  await busy.done();
  assert.deepEqual(busy.removed,[]);
  assert.match(busy.e.notice.textContent,/game/i);
  const roomy=downloads({limit:1024});
  await roomy.done();
  assert.deepEqual(roomy.removed,[]);
  const stale=downloads({limit:512});
  stale.e.player.onclick();
  stale.data.set(stale.key,JSON.stringify({page:{downloadLimit:0}}));
  stale.e.options.onsubmit(event);
  await stale.done();
  assert.deepEqual(stale.removed,[]);
  assert.equal(JSON.parse(stale.data.get(stale.key)).page.downloadLimit,0);
});
