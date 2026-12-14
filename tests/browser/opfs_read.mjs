import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const source = readFileSync(new URL('../../src/web/opfs_read.js', import.meta.url), 'utf8')
  .replace('{{{ cDefs.EFAULT }}}', '21').replace('{{{ cDefs.EIO }}}', '29')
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
  const scope = {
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
  return {calls, files, open, read};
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
