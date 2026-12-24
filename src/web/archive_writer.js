/* One verified archive is staged at a time by the loader. */
let access;
let readBuffer;

async function cachedFile({directory, name}) {
  const root = await navigator.storage.getDirectory();
  const disk = await root.getDirectoryHandle(directory);
  return disk.getFileHandle(name);
}

// Verification runs in its own worker, separate from pending writes.
// Reuse the same 4 MiB across every archive in this launch.
async function verify({handle, size, blocks, paceReads}) {
  const reader = await handle.createSyncAccessHandle({mode:'read-only'});
  try {
    if (reader.getSize() !== size) return false;
    readBuffer ||= new Uint8Array(4 * 1024 * 1024);
    let at = 0;
    let burst = 0, start = paceReads ? performance.now() : 0;
    for (const expected of blocks) {
      const bytes = readBuffer.subarray(0, Math.min(size - at, readBuffer.length));
      if (reader.read(bytes, {at}) !== bytes.length) throw Error('Short archive read.');
      const hash = new Uint8Array(await crypto.subtle.digest('SHA-256', bytes));
      if (Array.from(hash, b => b.toString(16).padStart(2, '0')).join('') !== expected) return false;
      at += bytes.length;
      self.postMessage({progress:at});
      // Limit bursts of file cache activity on a memory-constrained local host.
      // Reading and hashing count toward the 100 ms budget per 32 MiB.
      burst += bytes.length;
      if (paceReads && burst >= 32 * 1024 * 1024) {
        const delay = 100 - (performance.now() - start);
        if (delay > 0) await new Promise(resolve => setTimeout(resolve, delay));
        start = performance.now();
        burst = 0;
      }
    }
    return at === size;
  } finally {
    reader.close();
  }
}

self.onmessage = async ({data}) => {
  try {
    switch (data.operation) {
      case 'verify':
        data.handle ??= await cachedFile(data);
        self.postMessage({valid:await verify(data)});
        return;
      case 'open': {
        const handle = await cachedFile(data);
        if (typeof handle.createSyncAccessHandle !== 'function') {
          self.postMessage({unsupported:true});
          return;
        }
        access = await handle.createSyncAccessHandle();
        access.truncate(0);
        break;
      }
      case 'write':
        if (access.write(data.bytes, {at:data.offset}) !== data.bytes.byteLength)
          // On a full disk a browser may store part of the block instead of raising an error.
          throw new DOMException('No space left for the archive.', 'QuotaExceededError');
        // The synchronous write is finished. Give the loader its block back.
        self.postMessage({bytes: data.bytes}, [data.bytes]);
        return;
      case 'close':
        access.flush();
        access.close();
        access = undefined;
        break;
      case 'abort':
        access?.close();
        access = undefined;
        break;
    }
    self.postMessage({});
  } catch (error) {
    self.postMessage({error: error.message || String(error), name: error.name});
  }
};
