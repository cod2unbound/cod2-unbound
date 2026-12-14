// The game thread blocks on WasmFS while its OPFS worker reads a retail archive.
// Firefox can wait for that same thread when a Blob is read asynchronously.
addToLibrary({
  $archiveReads: {},
  _wasmfs_opfs_read_blob__i53abi: true,
  // Emscripten 4.0.16 also calls stringToUTF8OnStack while enumerating
  // OPFS entries. Keep it linked even in builds without another caller.
  _wasmfs_opfs_read_blob__deps: ['$archiveReads', '$wasmfsOPFSBlobs', '$wasmfsOPFSProxyFinish', '$stringToUTF8OnStack'],
  _wasmfs_opfs_read_blob: async function(ctx, blobID, dest, length, offset, result) {
    var count;
    try {
      var blob = wasmfsOPFSBlobs.get(blobID);
      // A tiny ZIP header read is normally followed by a 1 KiB stdio refill.
      // Keep one small window per immutable Blob. WasmFS reuses numeric IDs.
      var windows = archiveReads.windows || (archiveReads.windows = new WeakMap());
      var cached = windows.get(blob);
      var bytes;
      if (cached && offset >= cached.start && offset + length <= cached.start + cached.bytes.length) {
        bytes = cached.bytes.subarray(offset - cached.start, offset - cached.start + length);
      } else {
        var prefetch = length > 0 && length <= 64 && offset >= 0;
        var slice = blob.slice(offset, offset + (prefetch ? 2048 : length));
        var buffer = typeof FileReaderSync === 'function'
          ? new FileReaderSync().readAsArrayBuffer(slice) : await slice.arrayBuffer();
        bytes = new Uint8Array(buffer);
        if (prefetch) {
          windows.set(blob, {start: offset, bytes: bytes});
          bytes = bytes.subarray(0, length);
        }
      }
      HEAPU8.set(bytes, dest);
      count = bytes.length;
    } catch (error) {
      count = error instanceof RangeError ? -{{{ cDefs.EFAULT }}} : -{{{ cDefs.EIO }}};
    }
    {{{ makeSetValue('result', 0, 'count', 'i32') }}};
    wasmfsOPFSProxyFinish(ctx);
  },
});
