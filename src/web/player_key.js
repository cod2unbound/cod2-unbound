/* Each write atomically replaces both the wrapping key and the encrypted value. */
class SecretStore {
  constructor(database) {
    this.database = database;
    this.pending = Promise.resolve();
  }

  async transact(mode, operation) {
    const db = await new Promise((resolve, reject) => {
      const open = indexedDB.open(this.database, 1);
      open.onupgradeneeded = () => open.result.createObjectStore('vault');
      open.onsuccess = () => resolve(open.result);
      open.onerror = () => reject(open.error);
    });
    try {
      return await new Promise((resolve, reject) => {
        const tx = db.transaction('vault', mode);
        const request = operation(tx.objectStore('vault'));
        tx.oncomplete = () => resolve(request.result);
        tx.onabort = () => reject(tx.error || Error('Encrypted storage unavailable'));
      });
    } finally { db.close(); }
  }

  change(action) {
    const operation = this.pending.then(action);
    this.pending = operation.catch(() => {});
    return operation;
  }

  put(name, text, more) {
    return this.change(async () => {
      const key = await crypto.subtle.generateKey({name:'AES-GCM', length:256}, false, ['encrypt','decrypt']);
      const iv = crypto.getRandomValues(new Uint8Array(12));
      const bytes = new TextEncoder().encode(text);
      try {
        const ciphertext = await crypto.subtle.encrypt({name:'AES-GCM', iv}, key, bytes);
        await this.transact('readwrite', store => store.put({key, iv, ciphertext, saved:Date.now(), ...more}, name));
      } finally { bytes.fill(0); }
    });
  }

  async get(name) {
    await this.pending;
    const record = await this.transact('readonly', store => store.get(name));
    if (!record) return '';
    const bytes = new Uint8Array(await crypto.subtle.decrypt({name:'AES-GCM', iv:record.iv},
                                                             record.key, record.ciphertext));
    try { return new TextDecoder().decode(bytes); } finally { bytes.fill(0); }
  }

  remove(name) {
    return this.change(() => this.transact('readwrite', store => store.delete(name)));
  }
}

class PlayerKeyStore extends SecretStore {
  constructor() { super('cod2-player-key'); }
  save(text) { return this.put('player', text); }
  load() { return this.get('player'); }
  forget() { return this.remove('player'); }
}

/* Server passwords the player chose to keep, by address, and the one that a
 * single start carries from the launcher to the game page. Neither is ever part
 * of a link, the address bar, the launch request or the game's command line. */
class ServerPasswords extends SecretStore {
  constructor() { super('cod2-server-passwords'); }
  save(address, password) { return this.put(address, password); }
  load(address) { return this.get(address); }
  forget(address) { return this.remove(address); }

  /* `keep` says that the player wants it kept, once the server has let them in. */
  async hand(password, keep = false) {
    const id = crypto.randomUUID();
    // A start that was cancelled leaves its own behind.
    await this.change(() => this.transact('readwrite', store => {
      const cursor = store.openCursor(IDBKeyRange.bound('start:', 'start;', false, true));
      cursor.onsuccess = () => {
        const row = cursor.result;
        if (!row) return;
        if (!(Date.now() - row.value.saved < 3600000)) row.delete();
        row.continue();
      };
      return cursor;
    }));
    await this.put('start:' + id, password, {keep});
    return id;
  }
  async take(id) {
    const password = await this.get('start:' + id);
    await this.remove('start:' + id);
    return password;
  }
  async takeJoin(id) {
    const row = await this.transact('readonly', store => store.get('start:' + id));
    return {password:await this.take(id), keep:row?.keep === true};
  }
  /* The server's answer to a password: kept once it was right, and one kept before is forgotten when it was not. */
  async answered(address, {password, keep}, right) {
    if (right) { if (keep) await this.save(address, password); }
    else if (await this.load(address) === password) await this.forget(address);
  }
}

/* The two passwords of each server saved in Servers > Hosting, by the server's
 * id. The saved list itself, in plain storage, only says that there are some. */
class HostedPasswords extends SecretStore {
  constructor() { super('cod2-hosted-passwords'); }
  save(id, {join, admin}) { return this.put(id, JSON.stringify({join, admin})); }
  async load(id) {
    const text = await this.get(id);
    return text ? JSON.parse(text) : null;
  }
  forget(id) { return this.remove(id); }
}
