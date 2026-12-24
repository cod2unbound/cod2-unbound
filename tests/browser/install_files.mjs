import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const source = readFileSync(new URL('../../src/web/cod2_fs.js', import.meta.url), 'utf8');
const core = ['iw_00.iwd', 'default_mp.cfg', 'language.cfg', 'english/localized.str'];
const privateFiles = ['PlAyErS/active.txt','players/Test/config_mp.cfg','PLAYERS/Test/savegame/mission.dat',
  'config.cfg','CONFIG_MP.CFG','config_mp_server.cfg','autoexec.cfg','AUTOEXEC_MP.CFG'];
const mods = ['modA/maps.iwd','modA/rules.cfg','zone/localized.txt',
  'mods/checkmod/zzz_~[league]!.iwd','mods/checkmod/rules.cfg','mods/other/maps.iwd'];
const inMain = path => 'main/' + path;

function fixture(cache, storage, locks, environment = {}) {
  const values = new Map([['opfs-cache-meta',cache]]);
  function request(result) {
    const req = {result};
    queueMicrotask(() => req.onsuccess());
    return req;
  }
  const store = {
    get:key => request(values.get(key)),
    put:(value,key) => values.set(key,value),
    delete:key => values.delete(key),
  };
  const db = {close() {}, transaction() {
    const tx = {objectStore:() => store};
    queueMicrotask(() => tx.oncomplete());
    return tx;
  }};
  const indexedDB = {open:() => request(db)};
  return runInNewContext(source + '\nCod2Fs', {indexedDB, DOMException, crypto, navigator:{storage,locks}, ...environment});
}

function fileList(paths) {
  return paths.map(path => ({name:path.split('/').at(-1),webkitRelativePath:'Game/'+path}));
}

function directory(paths, prefix='') {
  const names = new Set(paths.map(path => path.split('/')[0]));
  return {kind:'directory', name:prefix.split('/').at(-1), async *values() {
    assert(!/players/i.test(prefix), 'the picker entered a player directory');
    for (const name of names) {
      if (paths.includes(name)) {
        yield {kind:'file', name, getFile() {
          assert(!privateFiles.some(path => path.endsWith(name)), 'the picker read '+name);
          return {name,size:32};
        }};
      } else {
        const children = paths.filter(path => path.startsWith(name+'/')).map(path => path.slice(name.length+1));
        yield directory(children,prefix+'/'+name);
      }
    }
  }};
}

for (const root of [true,false]) {
  const label = root ? 'installation root' : 'main folder';
  const paths = [...core,...privateFiles];
  const input = root ? [...paths.map(path => 'MaIn/'+path),...mods,
    'modA/Players/active.txt','players/test.iwd','misc/random.txt','mods/notes.txt','mods/ignored/readme.txt',
    'mods/Players/bad.iwd','mods/checkmod/players/active.txt','mods/checkmod/autoexec.cfg'] : paths;
  const expected = [...core.map(inMain),...(root ? mods : [])].sort();

  test('folder input keeps game assets separate from profiles at the '+label, () => {
    const selected = fixture().folderFiles(fileList(input));
    assert.deepEqual(Array.from(selected,e => e.path).sort(),expected);
  });

  test('directory picker skips profile trees before reading files at the '+label, async () => {
    const {files} = await fixture().enumerateInstall(directory(input));
    assert.deepEqual(Array.from(files,e => e.path).sort(),expected);
  });
}

test('checking a folder cannot replace the remembered installation', async () => {
  const api = fixture();
  const original = directory(core.map(inMain));
  await api.enumerateInstall(original);
  const {files} = await api.inspectInstall(directory([...core,...privateFiles].map(inMain)));
  assert.equal(files.length,core.length);
  assert.equal(await api.getSavedHandle(),original);
});

test('older cache entries stay on disk but cannot enter the mounted game', async () => {
  const files = [...core,...privateFiles].map(name => ({path:inMain(name),size:32}));
  files[4].storagePath = '.objects/old-profile';
  const api = fixture({ready:true,files});
  const meta = await api.getCacheMeta();
  assert.deepEqual(Array.from(meta.files,e => e.path),core.map(inMain));
  assert.equal(files.length,core.length+privateFiles.length);
  for (const entry of files.slice(core.length)) {
    await assert.rejects(api.readCached(entry),{name:'NotFoundError'});
    await assert.rejects(api.readCached(entry.path),{name:'NotFoundError'});
  }
});

test('cache writes skip PC profiles before opening any selected file', async () => {
  const saved = [];
  const disk = {
    getDirectoryHandle:async () => disk,
    async getFileHandle(name,{create}) {
      if (!create) throw new DOMException('missing','NotFoundError');
      return {createWritable:async () => new WritableStream({write:data => saved.push([...data])})};
    },
  };
  const api = fixture(null,{getDirectory:async () => disk});
  const input = [{path:inMain(core[0]),file:new Blob([Uint8Array.of(11,42)])}];
  for (const name of privateFiles)
    input.push({path:inMain(name),get file(){assert.fail('read '+name)}});
  const meta = await api.cacheFolderFiles(input);
  assert.deepEqual(saved,[[11,42]]);
  assert.deepEqual(Array.from(meta.files,f => f.path),[inMain(core[0])]);
  assert.deepEqual((await api.getCacheMeta()).files,meta.files);
});

function objectStore(failAfter = Infinity) {
  const files = new Map();
  let writes = 0;
  const disk = {
    getDirectoryHandle:async () => disk,
    async removeEntry(name) { files.delete(name); },
    async getFileHandle(name,{create}) {
      if (!create && !files.has(name)) throw new DOMException('missing','NotFoundError');
      if (!files.has(name)) files.set(name,new Blob());
      return {
        getFile:async () => files.get(name),
        createWritable:async () => {
          const chunks = [];
          return new WritableStream({
            write:chunk => chunks.push(chunk),
            close() {
              if (writes === failAfter) throw new DOMException('full','QuotaExceededError');
              ++writes;
              files.set(name,new Blob(chunks));
            },
          });
        },
      };
    },
  };
  return {files, get writes() { return writes; }, getDirectory:async () => disk};
}

test('folder worker publishes complete objects and removes a failed staging file', async () => {
  const storage = objectStore();
  const disk = await storage.getDirectory();
  const {files} = storage;
  const open = disk.getFileHandle;
  const writes = [];
  let short = false, closed = 0, stopped = 0, workers = 0;
  disk.getFileHandle = async (name, opts) => {
    const handle = await open(name, opts);
    handle.name = name;
    handle.createWritable = () => assert.fail('unexpected temporary writable stream');
    handle.createSyncAccessHandle = async () => {
      assert.match(name, /^\.pending-[0-9a-f]{64}$/);
      return {
        truncate: size => { assert.equal(size, 0); files.set(name, new Blob()); },
        write(bytes, {at}) {
          assert.equal(at, files.get(name).size);
          writes.push(bytes.byteLength);
          files.set(name, new Blob([files.get(name), bytes]));
          return bytes.byteLength - Number(short);
        },
        flush() {},
        close() { ++closed; },
      };
    };
    handle.move = async (dir, target) => {
      assert.equal(dir, disk);
      assert.equal(name, '.pending-' + target);
      assert(closed > 0);
      files.set(target, files.get(name));
      files.delete(name);
    };
    return handle;
  };
  class Worker {
    constructor(url, {name}) {
      assert.equal(url, 'cod2_fs.js');
      ++workers;
      this.scope = {importScripts() {}, name, navigator:{storage}, DOMException, postMessage:data => this.onmessage({data})};
      runInNewContext(source, this.scope);
    }
    postMessage(data) { this.scope.onmessage({data}); }
    terminate() { ++stopped; }
  }
  const api = fixture(null, storage, {request:(_, task) => task()},
    {Worker, document:{currentScript:{src:'cod2_fs.js'}}});
  const chunk = 4 * 1024 * 1024;
  const input = [{path:'main/iw_00.iwd', file:new Blob([new Uint8Array(chunk),'A'])},
                 {path:'main/iw_01.iwd', file:new Blob(['ok'])}];
  const installed = await api.cacheFolderFiles(input);
  assert.deepEqual(writes, [chunk, 1, 2]);
  assert.equal(closed, 2);
  assert.equal(workers, 1);
  assert.equal(stopped, 1);
  assert.equal(files.size, 2);
  const key = installed.files[0].storagePath.split('/').pop();
  assert.equal(await files.get(key).slice(-1).text(), 'A');
  await api.cacheFolderFiles(input);
  assert.equal(workers, 1, 'warm import needs no writer');
  files.set(key, new Blob(['damaged']));
  short = true;
  await assert.rejects(api.cacheFolderFiles(input), {name:'QuotaExceededError'});
  assert.equal(closed, 3);
  assert.equal(stopped, 2);
  assert.equal(files.size, 2);
  assert.equal(await files.get(key).text(), 'damaged');
  assert.deepEqual((await api.getCacheMeta()).files, installed.files);
});

test('empty archives cannot qualify a folder or replace a working install', async () => {
  const storage = objectStore();
  const api = fixture(null,storage);
  const empty = {path:'main/IW_00.IWD',file:new Blob()};
  const cfg = {path:'main/empty.cfg',file:new Blob()};
  const good = {path:'main/iw_01.iwd',file:new Blob(['usable'])};
  const select = (...entries) => entries.map(({path,file}) =>
    ({...fileList([path])[0],size:file.size}));
  assert.equal(api.folderFiles(select(empty,cfg)).length,0);
  assert.equal(api.folderFiles(select(empty,{...good,path:'outside.iwd'})).length,0);
  assert.deepEqual(Array.from(api.folderFiles(select(empty,cfg,good)),e=>e.path),[cfg.path,good.path]);
  const prior = await api.cacheFolderFiles([empty,cfg,good]);
  assert.deepEqual(Array.from(prior.files,e=>e.path),[cfg.path,good.path]);
  const writes = storage.writes;
  await assert.rejects(api.cacheFolderFiles([empty,cfg]),/archive|iwd/i);
  assert.equal(storage.writes,writes);
  assert.deepEqual((await api.getCacheMeta()).files,prior.files);
});

test('rejecting an empty IWD leaves the last directory handle intact', async () => {
  const api = fixture();
  const prior = directory(core.map(inMain));
  await api.enumerateInstall(prior);
  const picked = {kind:'directory',name:'main',async *values(){
    yield {kind:'file',name:'map.IWD',getFile:async()=>new Blob()};
  }};
  await assert.rejects(api.enumerateInstall(picked),/iwd/i);
  await assert.rejects(api.ingestHandle(picked),/iwd/i);
  assert.equal(await api.getSavedHandle(),prior);
});

test('old empty archives stay off the mount even when the cache was marked ready', async () => {
  const empty = {path:'main/empty.IWD',size:0};
  const cfg = {path:'main/empty.cfg',size:0};
  const good = {path:'main/iw_00.iwd',size:32};
  const api = fixture({ready:true,files:[empty,cfg,good]});
  assert.deepEqual(Array.from((await api.getCacheMeta()).files,e=>e.path),[cfg.path,good.path]);
  await assert.rejects(api.readCached(empty),{name:'NotFoundError'});
  assert.equal(await fixture({ready:true,files:[empty,cfg]}).getCacheMeta(),null);
});

test('selecting the same folder repairs a damaged archive of the right size', async () => {
  const storage = objectStore();
  const api = fixture(null,storage);
  const {files} = storage;
  const input = [{path:inMain(core[0]),file:new Blob([new Uint8Array(4*1024*1024),'A'])}];
  await api.cacheFolderFiles(input);
  const [key] = files.keys();
  files.set(key,new Blob([new Uint8Array(4*1024*1024),'B']));
  await api.cacheFolderFiles(input);
  assert.equal(await files.get(key).slice(-1).text(),'A');
  assert.equal(storage.writes,2);
  await api.cacheFolderFiles(input);
  assert.equal(storage.writes,2);
});

test('folder import checks distinct missing bytes before writing when space is low', async () => {
  const storage = objectStore();
  let free = 1;
  storage.estimate = async () => ({quota:free+3,usage:3});
  const api = fixture(null,storage);
  const input = ['A','B','B','C'].map((data, i) => ({
    path:'main/part'+i+'.iwd',file:new Blob([data]),
  }));
  const first = await api.cacheFolderFiles(input.slice(0,1));
  assert.equal(storage.writes,1);
  await assert.rejects(api.cacheFolderFiles(input), {
    name: 'InstallSpaceError', message: /browser storage/, need: 2, room: 1,
  });
  assert.equal(storage.writes,1);
  assert.deepEqual((await api.getCacheMeta()).files,first.files);
  free = 2;
  const all = await api.cacheFolderFiles(input);
  assert.equal(all.files.length,4);
  assert.equal(storage.writes,3);
  assert.equal(all.files[1].storagePath,all.files[2].storagePath);
  free = 0;
  await api.cacheFolderFiles(input);
  assert.equal(storage.writes,3);
  storage.files.set(all.files[1].storagePath.split('/').pop(),new Blob(['X']));
  await assert.rejects(api.cacheFolderFiles(input), {
    name: 'InstallSpaceError', message: /browser storage/, need: 1, room: 0,
  });
  assert.equal(storage.writes,3);
});

test('the 2 GiB that Brave tells every site stop no install', async () => {
  const storage = objectStore();
  // Told the same with nothing kept and with more kept than the figure.
  for (const usage of [0, 2 ** 31 - 1, 2 ** 32]) {
    storage.estimate = async () => ({quota:2 ** 31,usage});
    const api = fixture(null,storage);
    await api.cacheFolderFiles([{path:'main/part0.iwd',file:new Blob(['AB' + usage])}]);
  }
  assert.equal(storage.writes,3);
});

test('a quota failure under the install lock rolls back only new objects', async () => {
  const storage = objectStore(2);
  storage.estimate = async () => ({quota:1000,usage:0});
  const locks = {request:async (name, task) => {
    assert.equal(name,'cod2-folder-install');
    return task();
  }};
  const api = fixture(null,storage,locks);
  const input = ['A','B','C'].map((data, i) => ({
    path:'main/part'+i+'.iwd',file:new Blob([data]),
  }));
  const first = await api.cacheFolderFiles(input.slice(0,1));
  const saved = new Map(storage.files);
  await assert.rejects(api.cacheFolderFiles(input),{name:'QuotaExceededError'});
  assert.equal(storage.writes,2);
  assert.deepEqual(storage.files,saved);
  assert.deepEqual((await api.getCacheMeta()).files,first.files);
});

// The import's worker beside the page, with a disk that takes only so many bytes and then cuts a write short.
function stagedStore(room) {
  const files = new Map();
  const handle = name => ({
    name,
    getFile: async () => new Blob([files.get(name)]),
    async createSyncAccessHandle() {
      return {
        truncate() { files.set(name, new Uint8Array()); },
        write(block, {at}) {
          const used = [...files.values()].reduce((sum, {length}) => sum + length, 0);
          const taken = new Uint8Array(block).subarray(0, Math.max(0, room - used));
          const next = new Uint8Array(at + taken.length);
          next.set(files.get(name));
          next.set(taken, at);
          files.set(name, next);
          return taken.length;
        },
        flush() {}, close() {},
      };
    },
    async move(_, target) { files.set(target, files.get(name)); files.delete(name); },
  });
  const disk = {
    getDirectoryHandle: async () => disk,
    async removeEntry(name) { files.delete(name); },
    async getFileHandle(name, {create}) {
      if (!create && !files.has(name)) throw new DOMException('missing', 'NotFoundError');
      if (!files.has(name)) files.set(name, new Uint8Array());
      return handle(name);
    },
  };
  const storage = {getDirectory: async () => disk, estimate: async () => ({quota: 1e12, usage: 0})};
  class Worker {
    constructor(_, {name}) {
      this.scope = {importScripts() {}, name, DOMException, navigator: {storage}, postMessage: data => queueMicrotask(() => this.onmessage({data}))};
      this.scope.globalThis = this.scope;
      runInNewContext(source, this.scope);
    }
    postMessage(data) { this.scope.onmessage({data}); }
    terminate() {}
  }
  const api = fixture(null, storage, {request: (_, task) => task()}, {Worker, document: {currentScript: {src: 'cod2_fs.js'}}});
  return {api, files};
}

test('a write that a full disk cuts short is a full disk, and nothing of the copy stays', async () => {
  const input = ['one', 'two', 'six'].map((data, i) => ({path: 'main/part' + i + '.iwd', file: new Blob([data])}));
  const {api, files} = stagedStore(8);
  const first = await api.cacheFolderFiles(input.slice(0, 1));
  const kept = [...files.keys()];
  assert.equal(kept.length, 1);
  await assert.rejects(api.cacheFolderFiles(input), {name: 'QuotaExceededError'});
  assert.deepEqual([...files.keys()], kept);
  assert.deepEqual((await api.getCacheMeta()).files, first.files);
});

test('a chosen file that can’t be read whole is not called a full disk', async () => {
  const {api} = stagedStore(1000);
  const file = new Blob(['whole']);
  let reads = 0;
  file.slice = () => ({arrayBuffer: async () => new ArrayBuffer(++reads === 1 ? 5 : 2)});
  await assert.rejects(api.cacheFolderFiles([{path: 'main/a.iwd', file}]), {name: 'NotReadableError'});
});

test('first launch checks the browser home even if an old installation has a profile', async () => {
  const html = readFileSync(new URL('../../src/web/shell.html', import.meta.url), 'utf8');
  const code = html.slice(html.indexOf('async function hasActiveProfile()'),html.indexOf('function setupHome()'));
  const existing = new Set(['/install/main/players/active.txt']);
  const hasProfile = runInNewContext(code+'\nhasActiveProfile',{
    FS:{analyzePath:path => ({exists:existing.has(path)})},
    FS_HOMEPATH:'/home', FS_BASEPATH:'/install', opfsHome:null,
  });
  assert.equal(await hasProfile(),false);
  existing.add('/home/main/players/active.txt');
  assert.equal(await hasProfile(),true);
});

test('a pending storage permission does not hold a completed folder import open', async () => {
  let decision = 'unrequested';
  const disk = {
    getDirectoryHandle:async () => disk,
    async getFileHandle(name,{create}) {
      if (!create) throw new DOMException('missing','NotFoundError');
      return {createWritable:async () => new WritableStream()};
    },
  };
  const api = fixture(null,{
    getDirectory:async () => disk,
    persist() {
      decision = 'pending';
      return new Promise(resolve => setImmediate(() => {
        decision = 'declined';
        resolve(false);
      }));
    },
  });
  const input = [{path:inMain(core[0]),file:new Blob(['data'])}];
  const meta = await api.cacheFolderFiles(input);
  assert.equal(decision,'pending');
  assert.equal(meta.ready,true);
  assert.deepEqual((await api.getCacheMeta()).files,meta.files);
});

test('blocked install storage explains how to retry and preserves other database errors', async () => {
  const denied = new DOMException('Access to the database denied', 'SecurityError');
  const read = indexedDB => runInNewContext(source + '\nCod2Fs', {indexedDB}).getCacheMeta();
  const guidance = /Allow site storage .*try again/;
  await assert.rejects(read(undefined), guidance);
  await assert.rejects(read({open() { throw denied; }}), guidance);
  const rejectOpen = error => ({open() {
    const req = {error};
    queueMicrotask(() => req.onerror());
    return req;
  }});
  await assert.rejects(read(rejectOpen(denied)), guidance);
  const full = new DOMException('Storage is full', 'QuotaExceededError');
  await assert.rejects(read(rejectOpen(full)), error => error === full);
});

test('a folder that its check refuses is neither copied nor remembered', async () => {
  const storage = objectStore();
  const api = fixture(null, storage);
  const input = [{path: 'MAIN/iw_00.iwd', file: new Blob(['0'])}, {path: 'main/players/a/config_mp.cfg', file: new Blob(['never'])}];
  const refuse = async files => { throw Error(Array.from(files, ({path}) => path).join()); };
  await assert.rejects(api.cacheFolderFiles(input, null, {check: refuse}), {message: 'MAIN/iw_00.iwd'});
  await assert.rejects(api.enumerateInstall(directory(['main/iw_00.iwd']), {check: refuse}), {message: 'main/iw_00.iwd'});
  await assert.rejects(api.ingestHandle(directory(['main/iw_00.iwd']), null, {check: refuse}), {message: 'main/iw_00.iwd'});
  assert.equal(storage.files.size, 0);
  assert.equal(await api.getCacheMeta(), null);
  assert(!await api.getSavedHandle());
  assert.equal((await api.cacheFolderFiles(input, null, {check: async () => {}})).files.length, 1);
});

test('a cancelled copy takes back what it wrote and keeps the install from before', async () => {
  const storage = objectStore();
  const api = fixture(null, storage, {request: (_, task) => task()});
  const input = ['A', 'B', 'C'].map((data, i) => ({path: 'main/part' + i + '.iwd', file: new Blob([data])}));
  const first = await api.cacheFolderFiles(input.slice(0, 1));
  const saved = new Map(storage.files);
  const stop = new AbortController();
  await assert.rejects(api.cacheFolderFiles(input, ({phase, fileIndex}) => {
    if (phase === 'copy' && fileIndex === 3) stop.abort(new DOMException('Cancelled', 'AbortError'));
  }, {signal: stop.signal}), {name: 'AbortError'});
  assert.deepEqual(storage.files, saved);
  assert.deepEqual((await api.getCacheMeta()).files, first.files);
});

test('a chosen folder opens only while it is there and may be read', async () => {
  const api = fixture(null, {}), gone = new DOMException('Not there', 'NotFoundError');
  const folder = (permission, next) => ({queryPermission: async () => permission, values: () => ({next})});
  assert.equal(await api.folderOpens(folder('granted', async () => ({done: true}))), true);
  assert.equal(await api.folderOpens(folder('prompt', () => assert.fail('read'))), false);
  assert.equal(await api.folderOpens(folder('granted', async () => { throw gone; })), false);
  assert.equal(await api.folderOpens(undefined), false);
});

test('a refused file is a full disk only when a small file cannot be kept either', async () => {
  const refusal = name => { throw new DOMException('Permission denied', name); };
  // What each step answers, as measured in Firefox on a disk with nothing left, after such a disk, and beside another tab.
  for (const [answer, steps] of [
    ['fine', {}],
    ['room', {make: () => refusal('NotAllowedError')}],
    ['room', {write: () => refusal('QuotaExceededError')}],
    ['room', {kept: 0}],
    ['room', {estimate: {quota: 100, usage: 99}}],
    ['fine', {estimate: {}}],
    ['fine', {estimate: {quota: 2 ** 31, usage: 2 ** 32}}],
    ['fine', {estimate: null}],
    ['refused', {open: () => refusal('UnknownError')}],
    ['refused', {root: () => refusal('NotAllowedError')}],
    ['fine', {old: true}],
  ]) {
    const removed = [];
    let bytes = 0;
    const file = {
      getFile: async () => ({size: steps.kept ?? bytes}),
      ...(!steps.old && {createWritable: async () => (steps.open?.(), {
        async write(data) { steps.write?.(); bytes += data.length; }, async close() {},
      })}),
    };
    const root = {getFileHandle: async () => (steps.make?.(), file), removeEntry: async name => { removed.push(name); }};
    const api = fixture(null, {
      getDirectory: async () => (steps.root?.(), root),
      estimate: async () => { if (steps.estimate === null) throw Error('none'); return steps.estimate ?? {quota: 1e9, usage: 0}; },
    });
    assert.equal(await api.tryStorage(), answer, JSON.stringify([answer, Object.keys(steps)]));
    assert(removed.length <= 1 && removed.every(name => name.startsWith('.room-check-')));
  }
  const api = fixture(null, {});
  assert(api.refusedStorage(new DOMException('Permission denied', 'NotAllowedError')));
  assert(!api.refusedStorage(new DOMException('Full', 'QuotaExceededError')) && !api.refusedStorage(Error('x')) && !api.refusedStorage(undefined));
});
