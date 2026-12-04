// Run only in a freshly created checker profile. The marker cannot be a retail key.
export async function checkKeyStorage() {
  const marker = 'storage-check!' + crypto.randomUUID();
  const result = await new PlayerKeyStore().load();
  if (result) throw Error('Key storage verification requires an empty test profile');
  const vault = new PlayerKeyStore();
  await vault.save(marker);
  try {
    if (await new PlayerKeyStore().load() !== marker) throw Error('Encrypted value did not round-trip');
    const record = await vault.transact('readonly', store => store.get('player'));
    if (record.key.extractable || record.key.algorithm.name !== 'AES-GCM' ||
        record.iv.byteLength !== 12 || !record.ciphertext.byteLength)
      throw Error('Wrong at-rest encryption parameters');

    const decoder = new TextDecoder('latin1');
    function inspect(text) {
      if (text.includes(marker)) throw Error('Plaintext test marker found in persistent storage');
    }
    async function scan(stream) {
      const reader = stream.getReader();
      let prefix = '';
      for (;;) {
        const {value, done} = await reader.read();
        if (done) return;
        const text = prefix + decoder.decode(value);
        inspect(text);
        prefix = text.slice(1 - marker.length);
      }
    }
    async function inspectValue(value) {
      if (typeof value === 'string') inspect(value);
      else if (value instanceof Blob) await scan(value.stream());
      else if (ArrayBuffer.isView(value) || value instanceof ArrayBuffer) inspect(decoder.decode(value));
      else if (value && typeof value === 'object')
        for (const [k,v] of Object.entries(value)) { inspect(k); await inspectValue(v); }
    }
    for (const storage of [localStorage, sessionStorage]) {
      for (let i=0; i<storage.length; ++i) {
        const key = storage.key(i);
        inspect(key); inspect(storage.getItem(key));
      }
    }
    async function files(dir) {
      for await (const item of dir.values()) {
        inspect(item.name);
        if (item.kind === 'directory') await files(item);
        else await scan((await item.getFile()).stream());
      }
    }
    if (navigator.storage.getDirectory) await files(await navigator.storage.getDirectory());
    for (const name of await caches.keys()) {
      inspect(name);
      const cache = await caches.open(name);
      for (const request of await cache.keys()) {
        inspect(request.url);
        const response = await cache.match(request);
        if (response.body) await scan(response.body);
      }
    }
    for (const {name} of await indexedDB.databases()) {
      const db = await new Promise((resolve,reject) => {
        const req = indexedDB.open(name);
        req.onsuccess = () => resolve(req.result);
        req.onerror = () => reject(req.error);
      });
      try {
        for (const store of db.objectStoreNames) {
          let key;
          for (;;) {
            const row = await new Promise((resolve,reject) => {
              const range = key === undefined ? undefined : IDBKeyRange.lowerBound(key, true);
              const req = db.transaction(store).objectStore(store).openCursor(range);
              req.onsuccess = () => resolve(req.result && [req.result.key, req.result.value]);
              req.onerror = () => reject(req.error);
            });
            if (!row) break;
            key = row[0];
            await inspectValue(row);
          }
        }
      } finally { db.close(); }
    }
  } finally { await vault.forget(); }
  if (await vault.load()) throw Error('Forgotten value survived');
  return true;
}
