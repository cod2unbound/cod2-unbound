/* One verified archive is staged at a time by the loader. */
let access;
self.onmessage = async ({data}) => {
  try {
    switch (data.operation) {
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
