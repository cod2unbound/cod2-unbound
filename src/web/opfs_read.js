// The game thread blocks on WasmFS while its OPFS worker reads a retail archive.
// Firefox can wait for that same thread when a Blob is read asynchronously.
addToLibrary({
  _wasmfs_opfs_read_blob__i53abi: true,
  _wasmfs_opfs_read_blob__deps: ['$wasmfsOPFSBlobs', '$wasmfsOPFSProxyFinish'],
  _wasmfs_opfs_read_blob: async function(ctx, blobID, dest, length, offset, result) {
    var count;
    try {
      var slice = wasmfsOPFSBlobs.get(blobID).slice(offset, offset + length);
      var buffer = typeof FileReaderSync === 'function'
        ? new FileReaderSync().readAsArrayBuffer(slice) : await slice.arrayBuffer();
      HEAPU8.set(new Uint8Array(buffer), dest);
      count = buffer.byteLength;
    } catch (error) {
      count = error instanceof RangeError ? -{{{ cDefs.EFAULT }}} : -{{{ cDefs.EIO }}};
    }
    {{{ makeSetValue('result', 0, 'count', 'i32') }}};
    wasmfsOPFSProxyFinish(ctx);
  },
});
