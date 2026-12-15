import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const source = readFileSync(new URL('../../src/web/direct_files.js', import.meta.url), 'utf8');

test('local installs pass File references to the pool and read bounded ranges on the worker', () => {
  const heap = new Uint8Array(65536);
  const reads = [];
  const backends = {};
  let deliver;
  runInNewContext(source, {
    ENVIRONMENT_IS_PTHREAD:true, wasmFS$backends:backends, HEAPU8:heap,
    self:{addEventListener(type, cb) { assert.equal(type, 'message'); deliver = cb; }},
    FileReaderSync:class {
      readAsArrayBuffer(bytes) { reads.push(bytes.length); return bytes; }
    }
  });
  const worker = {postMessage(data) { deliver({data, stopImmediatePropagation() {}}); }};
  const page = {};
  const paths = [];
  const Module = {
    _wasmfs_create_js_file_backend:() => 5,
    ccall(fn, result, types, [path, mode, backend]) {
      assert.equal(fn, 'wasmfs_create_file');
      assert.equal(mode, 0o444);
      paths.push(path);
      page[backend].allocFile(paths.length);
      return 8;
    },
    _close(fd) { assert.equal(fd, 8); }
  };
  runInNewContext(source, {
    ENVIRONMENT_IS_PTHREAD:false, wasmFS$backends:page, Module, FS:{mkdirTree() {}},
    PThread:{runningWorkers:[], unusedWorkers:[worker]}
  });
  const archive = Uint8Array.from({length:200000}, (_, i) => i % 251);
  Module.mountPickedFiles('/install', [
    {path:'main/map.iwd', file:{size:archive.length, slice:(a,b) => archive.slice(a,b)}},
    {path:'mod/map.iwd', file:{size:3, slice:() => Uint8Array.of(7,8,9)}}
  ]);
  assert.deepEqual(paths, ['/install/main/map.iwd','/install/mod/map.iwd']);
  assert.deepEqual(reads, []);
  const fs = backends[5];
  assert.equal(fs.getSize(1), archive.length);
  assert.equal(fs.read(1, 0, 4, 17), 4);
  assert.equal(fs.read(1, 4, 15, 21), 15);
  assert.deepEqual(heap.slice(0,19), archive.slice(17,36));
  assert.equal(reads.length, 1);
  assert.equal(fs.read(2, 0, 3, 0), 3);
  assert.deepEqual([...heap.slice(0,3)], [7,8,9]);
  assert.equal(fs.read(1, 0, 16385, 100000), 16385);
  assert.deepEqual(heap.slice(0,16385), archive.slice(100000,116385));
  assert.equal(fs.read(1, 0, 100, archive.length-2), 2);
  assert.deepEqual(heap.slice(0,2), archive.slice(-2));
  assert.equal(fs.read(1, 0, 1, archive.length), 0);
  assert.ok(Math.max(...reads) <= 16385);
});
