// The WasmFS file table is shared. Each JS worker also needs its own
// references to the immutable File objects, before the game thread starts.
(() => {
  const windowSize = 16 * 1024;
  function install(backend, files) {
    const windows = new WeakMap();
    let reader;
    wasmFS$backends[backend] = {
      allocFile(id) { files.set(id, this.next); },
      freeFile(id) { files.delete(id); },
      getSize(id) { return files.get(id).size; },
      read(id, dest, length, offset) {
        try {
          const file = files.get(id);
          if (!length || offset >= file.size) return 0;
          let cached = windows.get(file);
          if (!cached || offset < cached.start || offset + length > cached.start + cached.bytes.length) {
            reader ??= new FileReaderSync();
            const end = offset + Math.max(length, windowSize);
            const bytes = new Uint8Array(reader.readAsArrayBuffer(file.slice(offset, end)));
            cached = {start: offset, bytes};
            if (length <= windowSize) windows.set(file, cached);
          }
          const begin = offset - cached.start;
          const part = cached.bytes.subarray(begin, begin + length);
          HEAPU8.set(part, dest);
          return part.length;
        } catch {
          return -29; // WASI EIO
        }
      }
    };
  }
  if (ENVIRONMENT_IS_PTHREAD) {
    self.addEventListener('message', event => {
      if (!event.data?.cod2PickedFiles) return;
      event.stopImmediatePropagation();
      install(event.data.backend, event.data.files);
    }, true);
    return;
  }
  Module['mountPickedFiles'] = (root, entries) => {
    const files = new Map();
    const backend = Module['_wasmfs_create_js_file_backend']();
    install(backend, files);
    for (const {path, file} of entries) {
      const full = root + '/' + path;
      FS.mkdirTree(full.slice(0, full.lastIndexOf('/')));
      wasmFS$backends[backend].next = file;
      const fd = Module.ccall('wasmfs_create_file', 'number',
        ['string','number','number'], [full, 0o444, backend]);
      if (fd < 0) throw new Error('Could not mount selected file (' + fd + ').');
      Module['_close'](fd);
      delete wasmFS$backends[backend].next;
    }
    // The pool is loaded before the picker opens. FIFO delivery installs
    // these references before a pooled thread receives the game entry point.
    for (const worker of [...PThread.unusedWorkers, ...PThread.runningWorkers])
      worker.postMessage({cod2PickedFiles:true, backend, files});
  };
})();
