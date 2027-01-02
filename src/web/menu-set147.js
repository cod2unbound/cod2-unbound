// The switched-on launcher and both game pages share the same private menu set.
// No file name in the DLL becomes a path. Only known digests may be installed or removed.
(function (fs) {
  'use strict';
  const pins = [
    ['iw_CoD2x_01.iwd', 11907, 'fcb20f972cea3ed57eb2479976626fbe34bc1a58cea2d626135e379b51c2fa16'],
    ['iw_CoD2x_02.iwd', 576953, '6744682e5e2a03c9dc2c290c9650f4d03fe23966b6fc0c72acc39ba2ac19210c'],
    ['localized_CoD2x_01.iwd', 2118222, 'df720c0d8c64cd0ecfd291703a8d332e3ef347c61b49c5b4bd5de387241400ff'],
  ];
  const badSet = () => Error('These files don’t match this version of CoD2x.');
  async function matches(file, [, size, expected]) {
    if (!file || file.size !== size) return false;
    const hash = new Uint8Array(await crypto.subtle.digest('SHA-256', await file.arrayBuffer()));
    return Array.from(hash, byte => byte.toString(16).padStart(2, '0')).join('') === expected;
  }

  async function extract(dll) {
    if (dll.size < 64 || dll.size > 256 * 1024 * 1024) throw badSet();
    const bytes = new Uint8Array(await dll.arrayBuffer());
    const view = new DataView(bytes.buffer);
    const word = i => view.getUint16(i, true), dword = i => view.getUint32(i, true);
    const pe = dword(60);
    if (word(0) !== 0x5a4d || pe > dll.size - 4 || dword(pe) !== 0x4550) throw badSet();
    let budget = 64 * 1024 * 1024;
    const files = pins.map(() => null);
    for (let i = bytes.indexOf(0x50); i >= 0 && i <= dll.size - 22; i = bytes.indexOf(0x50, i+1)) {
      if (dword(i) !== 0x06054b50) continue;
      const start = i - dword(i+12) - dword(i+16), end = i + 22 + word(i+20);
      if (start < 0 || end > dll.size || dword(start) !== 0x04034b50) continue;
      for (const [j, pin] of pins.entries()) {
        if (pin[1] !== end - start) continue;
        budget -= pin[1];
        if (budget < 0) throw badSet();
        const archive = dll.slice(start, end);
        if (!await matches(archive, pin)) continue;
        if (files[j]) throw badSet();
        files[j] = archive;
        break;
      }
    }
    if (!files.every(Boolean)) throw badSet();
    return files;
  }

  async function optional(read) {
    try { return await read(); }
    catch (error) { if (error?.name === 'NotFoundError') return null; throw error; }
  }
  const fileAt = (folder, name) => optional(async () => (await folder.getFileHandle(name)).getFile());
  async function load(home, path) {
    if (!home) return null;
    const dir = await optional(() => home.getDirectoryHandle(path));
    if (!dir) return null;
    const result = [];
    for (const pin of pins) {
      const file = await fileAt(dir, pin[0]);
      if (!await matches(file, pin)) return null;
      result.push(file);
    }
    return result;
  }

  async function clear(home, path) {
    const dir = await optional(() => home.getDirectoryHandle(path));
    if (!dir) return;
    for (const pin of pins) {
      if (await matches(await fileAt(dir, pin[0]), pin)) await dir.removeEntry(pin[0]);
    }
  }

  // The caller holds cod2-player-home. Keep matching files, refuse other contents,
  // and roll back just the files created here if the browser runs out of space.
  async function publish(home, path, files, signal) {
    const dir = await home.getDirectoryHandle(path, {create: true}), missing = [], created = [];
    for (const [i, pin] of pins.entries()) {
      const old = await fileAt(dir, pin[0]);
      if (!old) missing.push(i);
      else if (!await matches(old, pin)) throw badSet();
    }
    try {
      for (const i of missing) {
        signal?.throwIfAborted();
        const name = pins[i][0];
        const handle = await dir.getFileHandle(name, {create: true});
        created.push(name);
        const writer = await handle.createWritable();
        try {
          await writer.write(files[i]);
          signal?.throwIfAborted();
          await writer.close();
        } catch (error) { await writer.abort().catch(() => {}); throw error; }
      }
    } catch (error) {
      for (const name of created) await dir.removeEntry(name).catch(() => {});
      throw error;
    }
  }

  fs.cod2xFiles = {
    async read() {
      const home = await optional(() => fs.opfsHomeDir(false));
      return (await load(home, 'cod2x'))?.[0] ?? null;
    },
    async keep(dll, signal) {
      const files = await extract(dll);
      signal?.throwIfAborted();
      return navigator.locks.request('cod2-player-home', {ifAvailable:true}, async lock => {
        if (!lock) throw Error('The game is running in another tab. Close it, then try again.');
        await publish(await fs.opfsHomeDir(true), 'cod2x', files, signal);
      });
    },
    remove() {
      return navigator.locks.request('cod2-player-home', {ifAvailable:true}, async lock => {
        if (!lock) return false;
        const home = await fs.opfsHomeDir(true);
        await clear(home, 'main');
        await clear(home, 'cod2x');
        return true;
      });
    },
    async place(home, wanted) {
      const kept = wanted && await load(home, 'cod2x');
      if (kept) await publish(home, 'main', kept);
      else await clear(home, 'main');
    },
    get menuPaths() {
      return pins.map(([name]) => 'main/' + name);
    },
    async placed(home) {
      return await load(home, 'main') && this.menuPaths[0];
    },
    isIn(files) {
      return pins.every(([name]) => files.some(({path}) => path.toLowerCase() === 'main/' + name.toLowerCase()));
    },
  };
})(globalThis.Cod2Fs);
