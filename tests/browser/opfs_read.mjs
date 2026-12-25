import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const source = readFileSync(new URL('../../src/web/opfs_read.js', import.meta.url), 'utf8')
  .replaceAll('{{{ cDefs.EFAULT }}}', '21').replaceAll('{{{ cDefs.EIO }}}', '29')
  .replaceAll('{{{ cDefs.EACCES }}}', '2').replaceAll('{{{ cDefs.EINVAL }}}', '28')
  .replace("{{{ makeSetValue('idPtr', 0, 'id', 'i32') }}}", 'idPtr.id = id')
  .replace("{{{ makeSetValue('result', 0, 'count', 'i32') }}}", 'result.count = count');

function fixture(sync) {
  const calls = [];
  const files = new Map();
  function open(id, bytes) {
    files.set(id, {
      size: bytes.length,
      slice(start, end) {
        calls.push([start, end]);
        const data = bytes.slice(start, end).buffer;
        return {data, arrayBuffer: async () => data};
      },
    });
  }
  const handles = new Map();
  files.allocate = blob => {
    assert.equal(files.has(1), false);
    files.set(1, blob);
    return 1;
  };
  files.free = id => assert(files.delete(id));
  const scope = {
    wasmfsOPFSFileHandles: handles,
    HEAPU8: new Uint8Array(8192),
    wasmfsOPFSBlobs: files,
    wasmfsOPFSProxyFinish(ctx) { ctx.finished++; },
    addToLibrary(lib) { scope.archiveReads = lib.$archiveReads; scope.lib = lib; },
  };
  if (sync) scope.FileReaderSync = class { readAsArrayBuffer(slice) { return slice.data; } };
  runInNewContext(source, scope);
  async function read(id, start, length, expected) {
    scope.HEAPU8.fill(0xa5);
    const result = {finished: 0};
    await scope.lib._wasmfs_opfs_read_blob(result, id, 4, length, start, result);
    assert.equal(result.finished, 1);
    if (typeof expected === 'number') return assert.equal(result.count, expected);
    assert.equal(result.count, expected.length);
    assert.deepEqual(scope.HEAPU8.slice(4, 4 + expected.length), expected);
    assert.equal(scope.HEAPU8[4 + expected.length], 0xa5);
  }
  async function mount(file) {
    handles.set(7, file);
    const result = {finished: 0};
    await scope.lib._wasmfs_opfs_open_blob(result, 7, result);
    assert.equal(result.finished, 1);
    return result.id;
  }
  function close(id) { scope.lib._wasmfs_opfs_close_blob(id); }
  return {calls, files, open, read, mount, close, scope};
}

for (const sync of [true, false]) {
  test('Archive header, following stdio refill and entry share one read (' +
      (sync ? 'worker' : 'async') + ')', async () => {
    const {open, read, calls} = fixture(sync);
    const bytes = Uint8Array.from({length: 16384}, (_, i) => i * 7);
    open(3, bytes);
    for (const [pos, size] of [[100, 3], [103, 1024], [151, 73], [224, 1024]]) {
      await read(3, pos, size, bytes.slice(pos, pos + size));
    }
    assert.deepEqual(calls, [[100, 2148]]);
    await read(3, 900, 4096, bytes.slice(900, 4996));
    assert.deepEqual(calls.at(-1), [900, 4996]);
    await read(3, 2147, 2, bytes.slice(2147, 2149));
    await read(3, 16381, 10, bytes.slice(16381));
    await read(3, 16384, 1024, new Uint8Array());
    open(3, new Uint8Array(16384).fill(77));
    await read(3, 16381, 3, new Uint8Array(3).fill(77));
  });
}

test('A failed archive read completes once and the next request can retry', async () => {
  const {files, open, read} = fixture(false);
  files.set(1, {slice() { throw new Error('unavailable'); }});
  await read(1, 0, 3, -29);
  open(1, new Uint8Array([4, 5, 6]));
  await read(1, 0, 3, new Uint8Array([4, 5, 6]));
});

test('Installed objects use shared read-only access and release it before ID reuse', async () => {
  const {mount, close, files, read, scope} = fixture(false);
  let closed = 0;
  scope.FileSystemSyncAccessHandle = class {
    get mode() { return 'read-only'; }
    read(data, {at}) {
      assert.equal(closed, 0);
      assert.equal(data.buffer, scope.HEAPU8.buffer);
      if (at === 0) throw new Error("read failed");
      assert.equal(at, 1);
      data.set([23, 45]);
      return 2;
    }
    close() { closed++; }
  };
  const id = await mount({
    name: 'b'.repeat(64),
    async getFile() { return {size: 3}; },
    async createSyncAccessHandle({mode}) {
      assert.equal(mode, 'read-only');
      return new scope.FileSystemSyncAccessHandle();
    },
  });
  assert.equal(files.get(id).size, 3);
  await read(id, 0, 3, -29);
  await read(id, 1, 8, new Uint8Array([23, 45]));
  close(id);
  assert.equal(closed, 1);
  assert.equal(files.size, 0);
  const next = await mount({name: 'new.iwd', async getFile() { return new Blob(['a']); }});
  assert.equal(next, id);
  await read(next, 0, 1, new Uint8Array([97]));
  close(next);
});

test('Leave ordinary files and unsupported or unavailable handles on Blob reads', async () => {
  const {mount, close, read, scope} = fixture(false);
  let attempts = 0, closed = 0;
  const file = {
    name: 'a'.repeat(64),
    async getFile() { return new Blob(['abc']); },
    async createSyncAccessHandle() {
      attempts++;
      if (attempts === 1) throw Error('busy');
      return {mode: 'readwrite', close() { closed++; }};
    },
  };
  async function check(entry) {
    const id = await mount(entry);
    await read(id, 1, 2, new Uint8Array([98, 99]));
    close(id);
  }
  await check(file);
  scope.FileSystemSyncAccessHandle = class {};
  await check(file);
  scope.FileSystemSyncAccessHandle = class { get mode() { return 'read-only'; } };
  for (const name of ['profile.cfg', 'map.iwd', 'a'.repeat(63), 'x'.repeat(64)])
    await check({...file, name});
  assert.equal(attempts, 0);
  await check(file);
  await check(file);
  assert.equal(attempts, 2);
  assert.equal(closed, 1);
});

test('A denied or failed open returns the WasmFS error without allocating a file', async () => {
  const {mount, files} = fixture(true);
  for (const [name, code] of [['NotAllowedError', -2], ['NotFoundError', -29]]) {
    assert.equal(await mount({async getFile() { throw {name}; }}), code);
    assert.equal(files.size, 0);
  }
});

test('A write that stores less than asked on a full disk is an error, never a count to go on from', () => {
  const {scope} = fixture(false);
  let room = 6;
  const stored = [];
  scope.wasmfsOPFSAccessHandles = new Map([[3, {write(data, {at}) {
    if (at < 0) throw new TypeError('at');
    if (at > 1000) throw new DOMException('full', 'QuotaExceededError');
    const taken = data.slice(0, room);
    room -= taken.length;
    if (taken.length) stored.push([at, ...taken]);
    // Firefox counts one byte when it stored none.
    return taken.length || (at > 500 && data.length ? 1 : 0);
  }}]]);
  scope.HEAPU8.set([1, 2, 3, 4], 16);
  const write = (length, at) => scope.lib._wasmfs_opfs_write_access(3, 16, length, at);
  assert.equal(write(4, 0), 4);
  assert.equal(write(4, 4), -29, 'half of it is not enough');
  assert.equal(write(4, 6), -29);
  assert.equal(write(0, 6), 0, 'nothing asked for is no error');
  assert.equal(write(4, 600), -29, 'a byte that was only counted');
  assert.equal(write(4, 2000), -29);
  assert.equal(write(4, -1), -28);
  assert.deepEqual(stored, [[0, 1, 2, 3, 4], [4, 1, 2]]);
});
