// Saved files in memory, for the launcher's rules that read and write through src/web/launcher/src/core/saved-files.ts.
export class MemoryFiles {
  entries = new Map();
  failAt = null;
  #last = Promise.resolve();

  exclusive(run) {
    const result = this.#last.then(run);
    this.#last = result.catch(() => {});
    return result;
  }
  async read(path) {
    return this.entries.get(path) ?? null;
  }
  async write(path, data) {
    if (path === this.failAt) {
      this.failAt = null;
      throw Error('The disk is full.');
    }
    this.entries.set(path, data);
  }
  async remove(path) {
    this.entries.delete(path);
  }
  async folders(path) {
    return [...new Set(this.#below(path).filter(name => name.includes('/')).map(name => name.split('/')[0]))];
  }
  async files(path) {
    return this.#below(path).filter(name => !name.includes('/'));
  }
  async moveFolder(from, to) {
    if (this.#below(to).length) throw Error('The folder is already there.');
    for (const name of this.#below(from)) this.entries.set(`${to}/${name}`, this.entries.get(`${from}/${name}`));
    await this.removeFolder(from);
  }
  async removeFolder(path) {
    for (const name of this.#below(path)) this.entries.delete(`${path}/${name}`);
  }
  #below(path) {
    return [...this.entries.keys()].filter(key => key.startsWith(path + '/')).map(key => key.slice(path.length + 1));
  }
}
