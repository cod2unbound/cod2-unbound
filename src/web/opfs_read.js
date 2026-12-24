// The game thread blocks on WasmFS while its OPFS worker reads a retail archive.
// Firefox can wait for that same thread when a Blob is read asynchronously.
addToLibrary({
  $archiveReads: {},
  // The installed and hosted stores name immutable objects by a hex digest.
  // Leave writable files and downloads on the normal WasmFS Blob path.
  _wasmfs_opfs_open_blob__deps: ['$wasmfsOPFSFileHandles', '$wasmfsOPFSBlobs', '$wasmfsOPFSProxyFinish'],
  _wasmfs_opfs_open_blob: async function(ctx, fileID, idPtr) {
    var file = wasmfsOPFSFileHandles.get(fileID);
    var id;
    try {
      var blob = await file.getFile();
      // Older implementations can ignore the mode option and take an
      // exclusive lock. Only request a handle when its mode is observable.
      if (/^[0-9a-f]{64}$/.test(file.name) &&
          typeof FileSystemSyncAccessHandle !== 'undefined' &&
          'mode' in FileSystemSyncAccessHandle.prototype) {
        try {
          var reader = await file.createSyncAccessHandle({mode: 'read-only'});
          if (reader.mode === 'read-only') {
            blob = {size: blob.size, reader: reader};
          } else {
            reader.close();
          }
        } catch {
          // A busy file can still be read using the snapshot above.
        }
      }
      id = wasmfsOPFSBlobs.allocate(blob);
    } catch (error) {
      id = error.name === 'NotAllowedError' ? -{{{ cDefs.EACCES }}} : -{{{ cDefs.EIO }}};
    }
    {{{ makeSetValue('idPtr', 0, 'id', 'i32') }}};
    wasmfsOPFSProxyFinish(ctx);
  },
  _wasmfs_opfs_close_blob__deps: ['$wasmfsOPFSBlobs'],
  _wasmfs_opfs_close_blob: function(blobID) {
    var blob = wasmfsOPFSBlobs.get(blobID);
    try {
      if (blob.reader) blob.reader.close();
    } finally {
      wasmfsOPFSBlobs.free(blobID);
    }
  },
  _wasmfs_opfs_read_blob__i53abi: true,
  // Emscripten 4.0.16 also calls stringToUTF8OnStack while enumerating
  // OPFS entries. Keep it linked even in builds without another caller.
  _wasmfs_opfs_read_blob__deps: ['$archiveReads', '$wasmfsOPFSBlobs', '$wasmfsOPFSProxyFinish', '$stringToUTF8OnStack'],
  _wasmfs_opfs_read_blob: async function(ctx, blobID, dest, length, offset, result) {
    var count;
    try {
      var blob = wasmfsOPFSBlobs.get(blobID);
      if (blob.reader) {
        count = blob.reader.read(HEAPU8.subarray(dest, dest + length), {at: offset});
      } else {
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
      }
    } catch (error) {
      count = error instanceof RangeError ? -{{{ cDefs.EFAULT }}} : -{{{ cDefs.EIO }}};
    }
    {{{ makeSetValue('result', 0, 'count', 'i32') }}};
    wasmfsOPFSProxyFinish(ctx);
  },
  _wasmfs_opfs_write_access__i53abi: true,
  _wasmfs_opfs_write_access__deps: ['$wasmfsOPFSAccessHandles'],
  _wasmfs_opfs_write_access: function(accessID, bufPtr, len, pos) {
    try {
      var written = wasmfsOPFSAccessHandles.get(accessID).write(HEAPU8.subarray(bufPtr, bufPtr + len), {at: pos});
      // On a full disk a browser may store less than asked without raising an
      // error. Firefox even counts one byte that it did not store. The C
      // library asks again for the rest, so it would go on byte by byte.
      return written < len ? -{{{ cDefs.EIO }}} : written;
    } catch (error) {
      return error.name === 'TypeError' ? -{{{ cDefs.EINVAL }}} : -{{{ cDefs.EIO }}};
    }
  },
});
