/* One verified archive is staged at a time by the loader. */
let access;
let readBuffer;

// Verification runs in its own worker, separate from pending writes.
// Reuse the same 4 MiB across every archive in this launch.
async function verify({handle, size, blocks}) {
  const reader = await handle.createSyncAccessHandle({mode:'read-only'});
  try {
    if (reader.getSize() !== size) return false;
    readBuffer ||= new Uint8Array(4 * 1024 * 1024);
    let at = 0;
    for (const expected of blocks) {
      const bytes = readBuffer.subarray(0, Math.min(size - at, readBuffer.length));
      if (reader.read(bytes, {at}) !== bytes.length) throw Error('Short archive read.');
      const hash = new Uint8Array(await crypto.subtle.digest('SHA-256', bytes));
      if (Array.from(hash, b => b.toString(16).padStart(2, '0')).join('') !== expected) return false;
      at += bytes.length;
      self.postMessage({progress:at});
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
        self.postMessage({valid:await verify(data)});
        return;
      case 'open': {
        const root = await navigator.storage.getDirectory();
        const directory = await root.getDirectoryHandle(data.directory);
        const handle = await directory.getFileHandle(data.name);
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
          throw new Error('Incomplete archive write.');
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
    self.postMessage({error: error.message || String(error)});
  }
};
