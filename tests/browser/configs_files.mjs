import {MemoryFiles} from './core_files.mjs';

const missing = () => new DOMException('Not there.', 'NotFoundError');

// The browser's private file system and its locks in memory, for the launcher's own storage code.
export class PrivateFolder {
  kind = 'directory';
  children = new Map();
  constructor(name) { this.name = name; }
  async getDirectoryHandle(name, {create = false} = {}) {
    const found = this.children.get(name);
    if (found?.kind === 'file') throw new DOMException('A file.', 'TypeMismatchError');
    if (!found && !create) throw missing();
    if (!found) this.children.set(name, new PrivateFolder(name));
    return this.children.get(name);
  }
  async getFileHandle(name, {create = false} = {}) {
    const found = this.children.get(name);
    if (found?.kind === 'directory') throw new DOMException('A folder.', 'TypeMismatchError');
    if (!found && !create) throw missing();
    if (create && PrivateFile.refusal) throw new DOMException('Permission denied', PrivateFile.refusal);
    if (!found) this.children.set(name, new PrivateFile(name));
    return this.children.get(name);
  }
  async removeEntry(name, {recursive = false} = {}) {
    const found = this.children.get(name);
    if (!found) throw missing();
    if (found.children?.size && !recursive) throw new DOMException('Not empty.', 'InvalidModificationError');
    this.children.delete(name);
  }
  async *entries() { yield* [...this.children]; }
  async *values() { yield* [...this.children.values()]; }
}

class PrivateFile {
  kind = 'file';
  data = new Uint8Array();
  lastModified = 0;
  constructor(name) { this.name = name; }
  async getFile() { return new File([this.data], this.name, {lastModified: this.lastModified}); }
  async createWritable() {
    const parts = [];
    return {
      write: async part => { if (PrivateFile.full) throw new DOMException('Full.', 'QuotaExceededError'); parts.push(...part instanceof Blob ? await part.bytes() : part); },
      close: async () => { this.data = Uint8Array.from(parts); this.lastModified = Date.now(); },
      abort: async () => {},
    };
  }
}
export const fillDisk = full => { PrivateFile.full = full; };
/** From now on the browser makes and opens no file to write, and calls it by this name. Without a name it does again. */
export const refuseFiles = name => { PrivateFile.refusal = name; };
/** The two questions about a refused file, as src/web/cod2_fs.js answers them. `left` is the answer to the second. */
export const refusals = (left = () => 'fine') => ({
  refusedStorage: error => ['NotAllowedError', 'UnknownError', 'NoModificationAllowedError'].includes(error?.name), tryStorage: async () => left(),
});

// Exclusive locks with the options the launcher uses.
export class Locks {
  #held = new Map();
  async query() { return {held: [...this.#held.keys()].map(name => ({name}))}; }
  async request(name, options, run) {
    if (!run) [options, run] = [{}, options];
    for (;;) {
      const holder = this.#held.get(name);
      if (!holder) break;
      if (options.ifAvailable) return run(null);
      const aborted = options.signal && new Promise((_, reject) => options.signal.addEventListener('abort', () => reject(options.signal.reason), {once: true}));
      await (aborted ? Promise.race([holder, aborted]) : holder);
    }
    const {promise, resolve} = Promise.withResolvers();
    this.#held.set(name, promise);
    try {
      return await run({name});
    } finally {
      this.#held.delete(name);
      resolve();
    }
  }
}

export function browser() {
  const root = new PrivateFolder('');
  const locks = new Locks();
  const page = {
    root, locks,
    /* What a small file says about the disk: 'fine', 'room' or 'refused'. */
    left: 'fine',
    env: {navigator: {locks, storage: {getDirectory: async () => root}}, Cod2Fs: {opfsHomeDir: create => root.getDirectoryHandle('home', {create}), ...refusals(() => page.left)}},
    // A game that runs until the function this returns is called.
    async play() {
      const {promise, resolve} = Promise.withResolvers();
      const started = Promise.withResolvers();
      const over = locks.request('cod2-player-home', async () => { started.resolve(); await promise; });
      await started.promise;
      return async () => { resolve(); await over; };
    },
  };
  return page;
}

export class ConfigsMemory extends MemoryFiles {
  gameIsRunning = false;
  async tidy() {}
}
