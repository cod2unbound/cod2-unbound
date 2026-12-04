/* Each write atomically replaces both the wrapping key and the encrypted player key. */
class PlayerKeyStore {
  constructor() {
    this.pending = Promise.resolve();
  }

  async transact(mode, operation) {
    const db = await new Promise((resolve, reject) => {
      const open = indexedDB.open('cod2-player-key', 1);
      open.onupgradeneeded = () => open.result.createObjectStore('vault');
      open.onsuccess = () => resolve(open.result);
      open.onerror = () => reject(open.error);
    });
    try {
      return await new Promise((resolve, reject) => {
        const tx = db.transaction('vault', mode);
        const request = operation(tx.objectStore('vault'));
        tx.oncomplete = () => resolve(request.result);
        tx.onabort = () => reject(tx.error || Error('Player key storage unavailable'));
      });
    } finally { db.close(); }
  }

  change(action) {
    const operation = this.pending.then(action);
    this.pending = operation.catch(() => {});
    return operation;
  }

  save(text) {
    return this.change(async () => {
      const key = await crypto.subtle.generateKey({name:'AES-GCM', length:256}, false, ['encrypt','decrypt']);
      const iv = crypto.getRandomValues(new Uint8Array(12));
      const bytes = new TextEncoder().encode(text);
      try {
        const ciphertext = await crypto.subtle.encrypt({name:'AES-GCM', iv}, key, bytes);
        await this.transact('readwrite', store => store.put({key, iv, ciphertext}, 'player'));
      } finally { bytes.fill(0); }
    });
  }

  async load() {
    await this.pending;
    const record = await this.transact('readonly', store => store.get('player'));
    if (!record) return '';
    const bytes = new Uint8Array(await crypto.subtle.decrypt({name:'AES-GCM', iv:record.iv},
                                                             record.key, record.ciphertext));
    try { return new TextDecoder().decode(bytes); } finally { bytes.fill(0); }
  }

  forget() {
    return this.change(() => this.transact('readwrite', store => store.delete('player')));
  }
}
