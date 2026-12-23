import {readFileSync} from 'node:fs';
import {runInNewContext} from 'node:vm';

// One browser's storage in memory, under the page's own src/web/cod2_fs.js, for the tests of Servers > Hosting.
const root = new URL('../../', import.meta.url);
const source = readFileSync(new URL('src/web/cod2_fs.js', root), 'utf8');
const {zipFile} = await import(new URL('src/web/launcher/src/core/zip.ts', root));

/** A game archive with these files. */
export const iwd = async files => new Blob([await zipFile(Object.entries(files).map(([name, text]) => ({name, data: new TextEncoder().encode(text), modified: new Date(2020, 1, 1)})))]);
export const mapPack = (...maps) => iwd(Object.fromEntries(maps.map(map => [`maps/mp/${map}.d3dbsp`, 'x'])));

export class BrowserStorage {
  files = new Map();
  values = new Map();
  quota = 1e9;
  /* A test can fail or hold the next copy. */
  copying = async () => {};
  #locks = new Map();
  held = new Set();

  tab() {
    const folder = {
      getDirectoryHandle: async () => folder,
      getFileHandle: async (name, {create} = {}) => {
        if (!this.files.has(name)) {
          if (!create) throw new DOMException('missing', 'NotFoundError');
          this.files.set(name, new Blob());
        }
        return {
          getFile: async () => this.files.get(name),
          createWritable: async () => {
            const chunks = [], {files, copying} = this;
            return new WritableStream({
              write: async chunk => { await copying(name); chunks.push(chunk); },
              close() { files.set(name, Object.assign(new Blob(chunks), {lastModified: Date.UTC(2026, 0, 2)})); },
            });
          },
        };
      },
      removeEntry: async name => { this.files.delete(name); },
      keys: () => [...this.files.keys()],
    };
    const request = result => {
      const done = {result};
      queueMicrotask(() => done.onsuccess?.());
      return done;
    };
    const store = {
      get: key => request(this.values.get(key)),
      put: (value, key) => this.values.set(key, structuredClone(value)),
      delete: key => this.values.delete(key),
      openCursor: ({from, to}) => {
        const keys = [...this.values.keys()].filter(key => key >= from && key < to).sort(), cursor = {};
        const step = () => queueMicrotask(() => {
          const key = keys.shift();
          cursor.result = key === undefined ? null : {key, value: structuredClone(this.values.get(key)), continue: step};
          cursor.onsuccess();
        });
        step();
        return cursor;
      },
    };
    const db = {close() {}, transaction() {
      const work = {objectStore: () => store};
      setImmediate(() => work.oncomplete?.());
      return work;
    }};
    const locks = {
      request: (name, options, task = options) => {
        const run = (this.#locks.get(name) ?? Promise.resolve()).then(() => task({name}));
        this.#locks.set(name, run.catch(() => {}));
        return run;
      },
      query: async () => ({held: [...this.held].map(name => ({name}))}),
    };
    const used = () => [...this.files.values()].reduce((sum, file) => sum + file.size, 0);
    const navigator = {locks, storage: {getDirectory: async () => folder, estimate: async () => ({quota: this.quota, usage: used()})}};
    const page = runInNewContext(source + '\nCod2Fs', {indexedDB: {open: () => request(db)}, IDBKeyRange: {bound: (from, to) => ({from, to})},
      navigator, crypto, DOMException, Uint8Array});
    return {Cod2Fs: page, navigator};
  }
}
