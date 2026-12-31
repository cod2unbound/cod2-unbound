(function (global) {
  'use strict';

  var IDB_NAME = 'cod2-web-fs-v1';
  var IDB_STORE = 'kv';
  var KEY_DIR_HANDLE = 'install-directory-handle';
  var KEY_CACHE_META = 'opfs-cache-meta';
  var OPFS_ROOT = 'cod2';

  var WANTED_EXT = ['.iwd', '.cfg', '.dat', '.txt', '.menu', '.so', '.dll',
                    '.bik', '.roq', '.str', '.gsc', '.csc', '.arena'];

  var WANTED_DIRS = ['main', 'zone'];

  function openDb() {
    return new Promise(function (resolve, reject) {
      if (!global.indexedDB) throw new Error('Browser storage is unavailable. Allow site storage or use another browser, then try again.');
      var req = global.indexedDB.open(IDB_NAME, 1);
      req.onupgradeneeded = function () { req.result.createObjectStore(IDB_STORE); };
      req.onsuccess = function () { resolve(req.result); };
      req.onerror = function () { reject(req.error); };
    }).catch(function (error) {
      // Some browsers refuse the open immediately, others reject the request.
      if (error?.name === 'SecurityError' || error?.name === 'NotAllowedError')
        throw new Error('The game cannot open browser storage. Allow site storage in this browser, then try again.');
      throw error;
    });
  }
  function idbGet(key) {
    return openDb().then(function (db) {
      return new Promise(function (resolve, reject) {
        var tx = db.transaction(IDB_STORE, 'readonly');
        var rq = tx.objectStore(IDB_STORE).get(key);
        rq.onsuccess = function () { resolve(rq.result); };
        rq.onerror = function () { reject(rq.error); };
        tx.oncomplete = function () { db.close(); };
      });
    });
  }
  async function idbWrite(update) {
    const db = await openDb();
    try {
      await new Promise((resolve, reject) => {
        const tx = db.transaction(IDB_STORE, 'readwrite');
        tx.oncomplete = resolve;
        tx.onabort = () => reject(tx.error);
        try {
          update(tx.objectStore(IDB_STORE));
        } catch (error) {
          tx.abort();
          reject(error);
        }
      });
    } finally {
      db.close();
    }
  }

  // Keeps one value up to date for as long as this page lives. The last write can come while the page is going away:
  // then there is no time left to open the database, and Chrome drops a change that is not committed at once. So the
  // database stays open from the start.
  function keepValue(key) {
    let db, opening, latest;
    const open = () => opening ??= openDb().then(found => {
      const lost = () => { if (db === found) db = opening = undefined; };
      found.onclose = lost;
      // Another page needs a newer version of it. The next write opens it again.
      found.onversionchange = () => { lost(); found.close(); };
      return db = found;
    }).catch(error => { opening = undefined; throw error; });
    const put = found => new Promise((resolve, reject) => {
      const tx = found.transaction(IDB_STORE, 'readwrite');
      tx.oncomplete = resolve;
      tx.onabort = () => reject(tx.error);
      tx.objectStore(IDB_STORE).put(latest, key);
      tx.commit?.();
    });
    open().catch(() => {});
    return {
      write(value) {
        latest = value;
        return db ? put(db) : open().then(put);
      },
      // What was written before is still stored.
      close() {
        opening?.then(found => found.close(), () => {});
        db = opening = undefined;
      },
    };
  }

  function hasFsAccess() { return typeof global.showDirectoryPicker === 'function'; }
  function hasOpfs() {
    return !!(global.navigator && navigator.storage &&
              typeof navigator.storage.getDirectory === 'function');
  }

  function opfsRoot() { return navigator.storage.getDirectory(); }

  async function opfsDir(root, relPath, create) {
    var dir = root;
    var parts = relPath.split('/').filter(Boolean);
    for (var i = 0; i < parts.length; i++) {
      dir = await dir.getDirectoryHandle(parts[i], { create: !!create });
    }
    return dir;
  }
  async function opfsFileHandle(root, relPath, create) {
    var slash = relPath.lastIndexOf('/');
    var dir = slash >= 0 ? await opfsDir(root, relPath.slice(0, slash), create) : root;
    return dir.getFileHandle(relPath.slice(slash + 1), { create: !!create });
  }
  async function opfsRead(relPath) {
    var root = await opfsRoot();
    var base = await opfsDir(root, OPFS_ROOT, false);
    var fh = await opfsFileHandle(base, relPath, false);
    return fh.getFile();
  }
  async function opfsClearCache() {
    var root = await opfsRoot();
    try { await root.removeEntry(OPFS_ROOT, { recursive: true }); }
    catch (error) { if (error.name !== 'NotFoundError') throw error; }
    await idbWrite(store => store.delete(KEY_CACHE_META));
  }

  // The installation supplies game assets. Player settings come from the
  // separate browser home or a file reviewed in the launcher.
  function isInstallPath(path) {
    return !/(^|\/)players(\/|$)/i.test(path) &&
      !/(^|\/)(config(_mp(_server)?)?|autoexec(_mp)?)\.cfg$/i.test(path);
  }

  // Unfinished archives can appear while a game folder is still copying.
  // Empty config files are valid and must stay in the installation.
  function emptyArchive(path, size) {
    return size === 0 && /\.iwd$/i.test(path);
  }

  function isWantedFile(name) {
    var lower = name.toLowerCase();
    for (var i = 0; i < WANTED_EXT.length; i++) {
      if (lower.endsWith(WANTED_EXT[i])) return true;
    }
    return false;
  }

  // Some servers use a nested fs_game such as mods/league. Only include
  // the directory containing the IWD, not its unrelated siblings.
  function installDirectory(path, directories) {
    var parts = path.toLowerCase().split('/');
    return parts.length === 1 || directories.has(parts[0]) ||
      (parts.length > 2 && directories.has(parts[0] + '/' + parts[1]));
  }

  function folderFiles(files) {
    var entries = Array.from(files, file => ({
      file: file,
      path: file.webkitRelativePath.split('/').slice(1).join('/')
    })).filter(e => isInstallPath(e.path));
    var hasMain = entries.some(e => /^main\//i.test(e.path));
    // Detect main before dropping unfinished files so a root IWD cannot take its place.
    entries = entries.filter(e => !emptyArchive(e.path, e.file.size));
    var directories = new Set(WANTED_DIRS);
    for (var entry of entries) {
      var parts = entry.path.toLowerCase().split('/');
      if ((parts.length === 2 || parts.length === 3) && /\.iwd$/.test(parts.pop()))
        directories.add(parts.join('/'));
    }
    var selected = entries.filter(e => isWantedFile(e.file.name) &&
      (!hasMain || installDirectory(e.path, directories)))
      .map(e => ({file: e.file, path: hasMain ? e.path.replace(/^main\//i, 'main/') : 'main/' + e.path}));
    return looksLikeInstall(selected) ? selected : [];
  }

  async function scanInstall(pickedHandle) {
    var entries = [];
    var children = [];
    for await (var child of pickedHandle.values()) children.push(child);
    var hasMain = children.some(e => e.kind === 'directory' && e.name.toLowerCase() === 'main');

    async function findMod(dir, path, nested) {
      var children = [];
      for await (var item of dir.values()) {
        if (!isInstallPath(path + '/' + item.name)) continue;
        children.push(item);
      }
      if (children.some(item => item.kind === 'file' && /\.iwd$/i.test(item.name))) {
        await walk(children, path + '/');
      } else if (!nested) {
        for (var child of children) {
          if (child.kind === 'directory') await findMod(child, path + '/' + child.name, true);
        }
      }
    }

    async function walk(contents, prefix) {
      for await (var entry of contents) {
        var rel = prefix + entry.name;
        if (!isInstallPath(rel)) continue;
        if (entry.kind === 'file' && isWantedFile(entry.name)) {
          var file = await entry.getFile();
          if (emptyArchive(rel, file.size)) continue;
          entries.push({rel: rel, size: file.size, file: file});
        } else if (entry.kind === 'directory') {
          if (hasMain && !prefix && !WANTED_DIRS.includes(entry.name.toLowerCase())) {
            await findMod(entry, rel, false);
            continue;
          }
          if (hasMain && !prefix && rel.toLowerCase() === 'main') rel = 'main';
          await walk(entry.values(), rel + '/');
        }
      }
    }
    await walk(children, hasMain ? '' : 'main/');
    return entries;
  }

  function looksLikeInstall(entries) {
    return entries.some(e => /^main\/[^/]+\.iwd$/i.test(e.rel || e.path));
  }

  // Hash bounded slices so large mod archives do not need a full-size JS buffer.
  // Fixed chunk boundaries make this key independent of stream scheduling.
  async function objectKey(file, signal) {
    const chunkSize = 4 * 1024 * 1024;
    const hashes = new Uint8Array(32 * Math.ceil(file.size / chunkSize));
    for (let offset = 0; offset < file.size; offset += chunkSize) {
      signal?.throwIfAborted();
      const chunk = await file.slice(offset, offset + chunkSize).arrayBuffer();
      const digest = await crypto.subtle.digest('SHA-256', chunk);
      hashes.set(new Uint8Array(digest), 32 * (offset / chunkSize));
    }
    const key = new Uint8Array(await crypto.subtle.digest('SHA-256', hashes));
    return Array.from(key, byte => byte.toString(16).padStart(2, '0')).join('');
  }

  async function inspectObject(base, entry, seen, signal) {
    const key = await objectKey(entry.file, signal);
    const storagePath = '.objects/' + key;
    // The first occurrence is always installed before later paths use it.
    if (seen.has(key)) return { storagePath, skip: true };
    seen.add(key);
    try {
      const fh = await opfsFileHandle(base, storagePath, false);
      const cached = await fh.getFile();
      // A damaged copy of the right size still needs a replacement.
      if (cached.size === entry.size && (await objectKey(cached, signal)) === key)
        return { storagePath, skip: true };
    } catch (error) {
      if (error.name !== 'NotFoundError') throw error;
      return { storagePath, skip: false, missing: true };
    }
    return { storagePath, skip: false };
  }

  // Brave tells every site the same 2 GiB, so that no player can be known by the figure. It allows far more,
  // and what is used is told truly. Such an answer names no limit.
  const SAME_FOR_ALL = 2 ** 31;
  async function estimate() {
    const space = await navigator.storage.estimate();
    return space?.quota === SAME_FOR_ALL ? {usage: space.usage} : space;
  }

  async function availableSpace() {
    try {
      const space = await estimate();
      if (Number.isFinite(space?.quota) && Number.isFinite(space.usage))
        return Math.max(0, space.quota - space.usage);
    } catch { /* Storage estimates are optional, including in private windows. */ }
    return Infinity;
  }

  function withInstallLock(task) {
    if (!navigator.locks?.request) return task(false);
    return navigator.locks.request('cod2-folder-install', () => task(true));
  }

  // What a browser says when its own storage makes or opens no file. The same
  // names can come from the player's folder, so they are only a reason to ask.
  var REFUSALS = ['NotAllowedError', 'UnknownError', 'NoModificationAllowedError'];

  // Whether a small file can still be kept. On a full disk Firefox makes no file
  // and calls it NotAllowedError, while its estimate still names free space. So
  // the estimate only counts when it says that nothing is left.
  // 'room' is a full disk, 'refused' any other reason, 'fine' a file that was kept.
  async function tryStorage() {
    const size = 65536, name = '.room-check-' + crypto.randomUUID();
    try {
      const {quota, usage} = await estimate();
      if (quota - usage < size) return 'room';
    } catch { /* The file answers it. */ }
    let root;
    try {
      root = await opfsRoot();
      const file = await root.getFileHandle(name, {create: true});
      if (typeof file.createWritable !== 'function') return 'fine';
      const stream = await file.createWritable();
      await stream.write(new Uint8Array(size));
      await stream.close();
      return (await file.getFile()).size === size ? 'fine' : 'room';
    } catch (error) {
      return root && (error?.name === 'QuotaExceededError' || error?.name === 'NotAllowedError') ? 'room' : 'refused';
    } finally {
      await root?.removeEntry(name).catch(() => {});
    }
  }

  // WebKit can retain a full temporary file after createWritable().close().
  // Run this same script in one dedicated worker per import. A sync access
  // handle writes only to a staging file, never to the installed object.
  if (global.importScripts && global.name === 'cod2-folder-writer') {
    global.onmessage = async ({data: {file, pending}}) => {
      try {
        // Safari cannot clone an OPFS handle into the worker.
        const staged = await opfsFileHandle(await opfsRoot(), pending, false);
        if (typeof staged.createSyncAccessHandle !== 'function') {
          global.postMessage({unsupported: true});
          return;
        }
        const access = await staged.createSyncAccessHandle();
        try {
          access.truncate(0);
          const step = 4 * 1024 * 1024;
          for (let at = 0; at < file.size; at += step) {
            const block = await file.slice(at, at + step).arrayBuffer();
            if (block.byteLength !== Math.min(step, file.size - at))
              throw new DOMException('Incomplete folder import.', 'NotReadableError');
            // On a full disk a browser may store part of the block instead of raising an error.
            if (access.write(block, {at}) !== block.byteLength)
              throw new DOMException('No space left for the folder import.', 'QuotaExceededError');
          }
          access.flush();
        } finally {
          access.close();
        }
        global.postMessage({done: true});
      } catch (error) {
        global.postMessage({error: error.message, name: error.name});
      }
    };
    return;
  }

  const folderScript = global.document?.currentScript?.src;
  async function stageObject(worker, directory, path, name, file, signal) {
    // The caller's lock lets a retry reclaim the same interrupted write.
    const pending = '.pending-' + name;
    const staged = await directory.getFileHandle(pending, {create: true});
    try {
      const result = await new Promise((resolve, reject) => {
        worker.onmessage = ({data}) => resolve(data);
        worker.onerror = worker.onmessageerror = () => reject(new Error('Folder import worker failed.'));
        signal?.addEventListener('abort', () => { worker.terminate(); reject(signal.reason); }, {once: true});
        worker.postMessage({pending: path + '/' + pending, file});
      });
      if (result.unsupported) {
        await directory.removeEntry(pending);
        return false;
      }
      if (!result.done) throw new DOMException(result.error, result.name);
      await staged.move(directory, name);
      return true;
    } catch (error) {
      // A worker that was stopped lets go of the file a moment later.
      for (let tries = signal?.aborted ? 20 : 1; tries > 0; tries--) {
        try { await directory.removeEntry(pending); break; }
        catch { if (tries > 1) await new Promise(resolve => setTimeout(resolve, 50)); }
      }
      throw error;
    } finally {
      worker.onmessage = worker.onerror = worker.onmessageerror = null;
    }
  }

  function copyToOpfs(entries, onProgress, installHandle, signal) {
    return withInstallLock(async locked => {
      const created = new Set();
      let worker;
      const writer = locked && folderScript && global.Worker
        ? () => worker ||= new Worker(folderScript, {name: 'cod2-folder-writer'})
        : null;
      try {
        return await importFolder(entries, onProgress, installHandle, created, writer, signal);
      } catch (error) {
        // A browser may report more free space than it permits, and the player can cancel. Only
        // undo new writes made under the lock, never an old install or a repair.
        if (locked && created.size && (error.name === 'QuotaExceededError' || signal?.aborted)) {
          try {
            const previous = await idbGet(KEY_CACHE_META);
            for (const file of previous?.files || []) created.delete(file.storagePath);
            const dir = await opfsDir(await opfsRoot(), OPFS_ROOT + '/.objects', false);
            for (const path of created)
              await dir.removeEntry(path.slice('.objects/'.length)).catch(() => {});
          } catch { /* Preserve the original storage error. */ }
        }
        throw error;
      } finally {
        worker?.terminate();
      }
    });
  }

  async function importFolder(entries, onProgress, installHandle, created, writer, signal) {
    var root = await opfsRoot();
    var base = await opfsDir(root, OPFS_ROOT, true);

    var bytesTotal = 0, bytesDone = 0;
    for (var i = 0; i < entries.length; i++) bytesTotal += entries[i].size;

    // Usually we can hash and write one file at a time. If the whole folder
    // might not fit, count only distinct missing objects before the first write.
    const free = await availableSpace();
    const seen = new Set();
    const plan = [];
    if (bytesTotal > free) {
      let needed = 0;
      for (const entry of entries) {
        if (onProgress) onProgress({phase: 'scan', fileName: entry.rel});
        const item = await inspectObject(base, entry, seen, signal);
        plan.push(item);
        if (!item.skip) needed += entry.size;
      }
      if (needed > free) {
        const mb = 1024 * 1024;
        const error = new Error('Game files need ' + Math.ceil(needed / mb) + ' MiB of browser storage. ' +
          Math.floor(free / mb) + ' MiB available. Free some space and choose the folder again.');
        // Setup needs the distinct missing bytes, not the size of the whole folder.
        throw Object.assign(error, {name: 'InstallSpaceError', need: needed, room: free});
      }
    }

    var meta = { ready: false, files: [] };
    for (var j = 0; j < entries.length; j++) {
      var e = entries[j];
      const { storagePath, skip, missing } = plan[j] || await inspectObject(base, e, seen, signal);
      signal?.throwIfAborted();

      if (onProgress) onProgress({
        phase: skip ? 'skip' : 'copy', fileIndex: j + 1, fileCount: entries.length,
        fileName: e.rel, bytesDone: bytesDone, bytesTotal: bytesTotal
      });

      if (!skip) {
        const fh = await opfsFileHandle(base, storagePath, true);
        if (missing) created.add(storagePath);
        const staged = writer && typeof fh.move === 'function' &&
          await stageObject(writer(), await base.getDirectoryHandle('.objects'), OPFS_ROOT + '/.objects', fh.name, e.file, signal);
        if (!staged) await e.file.stream().pipeTo(await fh.createWritable(), {signal});
      }
      bytesDone += e.size;
      meta.files.push({ path: e.rel, size: e.size, storagePath: storagePath });
      if (onProgress) onProgress({
        phase: 'progress', fileIndex: j + 1, fileCount: entries.length,
        fileName: e.rel, bytesDone: bytesDone, bytesTotal: bytesTotal
      });
    }
    signal?.throwIfAborted();
    meta.ready = true;
    await idbWrite(store => {
      store.put(meta, KEY_CACHE_META);
      if (installHandle) store.put(installHandle, KEY_DIR_HANDLE);
      else store.delete(KEY_DIR_HANDLE);
    });
    if (typeof navigator.storage.persist === 'function') {
      // The cache is committed. Firefox may leave the eviction protection prompt open.
      Promise.resolve().then(() => navigator.storage.persist()).catch(() => {});
    }
    return meta;
  }

  // A download of the player's own copy from Steam is put together here, under the names the files have in the game. It
  // stands in the installation's folder, so whatever clears that also clears a download that was given up.
  const DOWNLOAD = '.steam';
  // How far it got, for the next visit. It goes away with the files it speaks of.
  const DOWNLOAD_NOTE = 'note.json';

  async function downloadDirectory() {
    return opfsDir(await opfsRoot(), OPFS_ROOT + '/' + DOWNLOAD, false);
  }

  // Files that were checked piece by piece become the installation, as if they came from a folder. They are renamed
  // where they are, so no second copy needs room.
  function adoptDownload(files) {
    return withInstallLock(async () => {
      if (!looksLikeInstall(files)) throw new Error('No nonempty main/*.iwd archive found.');
      const base = await opfsDir(await opfsRoot(), OPFS_ROOT, true);
      const objects = await base.getDirectoryHandle('.objects', {create: true});
      const meta = {ready: true, from: 'steam', files: []};
      for (const {path, size} of files) {
        const staged = await opfsFileHandle(base, DOWNLOAD + '/' + path, false);
        const file = await staged.getFile();
        if (file.size !== size) throw new DOMException('Incomplete download.', 'NotReadableError');
        const {storagePath, skip} = await inspectObject(base, {file, size}, new Set());
        const name = storagePath.slice('.objects/'.length);
        if (!skip) {
          const target = await objects.getFileHandle(name, {create: true});
          if (typeof staged.move === 'function') await staged.move(objects, name);
          else await file.stream().pipeTo(await target.createWritable());
        }
        meta.files.push({path, size, storagePath});
      }
      await idbWrite(store => { store.put(meta, KEY_CACHE_META); store.delete(KEY_DIR_HANDLE); });
      await base.removeEntry(DOWNLOAD, {recursive: true}).catch(() => {});
      Promise.resolve().then(() => navigator.storage.persist?.()).catch(() => {});
      return meta;
    });
  }

  // The maps and mods of servers hosted in this browser, and zPAM for them: apart from the installation and from the
  // player's own files. Each file has a name of its own here. A record says which of them stands for which path of a
  // server, so a change is complete or has not happened, and a copied server needs no second copy of its files.
  const HOSTED = 'hosting';
  const HOSTED_RECORD = 'hosted:', HOSTED_LOG = 'hosted-log:';

  async function hostedRecords() {
    const db = await openDb();
    try {
      return await new Promise((resolve, reject) => {
        const found = [];
        const cursor = db.transaction(IDB_STORE, 'readonly').objectStore(IDB_STORE)
          .openCursor(IDBKeyRange.bound(HOSTED_RECORD, 'hosted;', false, true));
        cursor.onerror = () => reject(cursor.error);
        cursor.onsuccess = () => {
          const row = cursor.result;
          if (!row) return resolve(found);
          found.push([row.key.slice(HOSTED_RECORD.length), row.value]);
          row.continue();
        };
      });
    } finally { db.close(); }
  }

  // Runs one change alone, whatever tab it comes from. A file that no record names afterwards is deleted.
  function changeHosted(task) {
    const locked = navigator.locks?.request
      ? run => navigator.locks.request('cod2-hosting-files', () => run(true)) : run => run(false);
    return locked(async alone => {
      const folder = await opfsDir(await opfsRoot(), HOSTED, true);
      let worker;
      try {
        return await task({
          records: hostedRecords,
          // Gives the name to put into a record.
          async add(file) {
            const name = crypto.randomUUID();
            const target = await folder.getFileHandle(name, {create: true});
            const staged = folderScript && global.Worker && typeof target.move === 'function' &&
              await stageObject(worker ||= new Worker(folderScript, {name: 'cod2-folder-writer'}), folder, HOSTED, name, file);
            if (!staged) await file.stream().pipeTo(await target.createWritable());
            const stored = await (await folder.getFileHandle(name)).getFile();
            if (stored.size !== file.size) throw new DOMException('Incomplete copy.', 'NotReadableError');
            return name;
          },
          set: (id, record) => idbWrite(store => store.put(record, HOSTED_RECORD + id)),
          delete: id => idbWrite(store => { store.delete(HOSTED_RECORD + id); store.delete(HOSTED_LOG + id); }),
        });
      } finally {
        worker?.terminate();
        // Without the lock another tab could be in the middle of its own copy.
        if (alone) await sweepHosted(folder).catch(() => {});
      }
    });
  }

  async function sweepHosted(folder) {
    const named = new Set((await hostedRecords()).flatMap(([, record]) => Object.values(record.stored)));
    const unnamed = [];
    for await (const name of folder.keys()) if (!named.has(name)) unnamed.push(name);
    for (const name of unnamed) await folder.removeEntry(name).catch(() => {});
  }

  // export-begin: codx
  // CoD2x's own menus and icons, kept once for the player. CoD2x finds them in the player's main folder; the original
  // game must not. Only a copy that equals the kept one is ever taken away.
  const COD2X_FILES = 'iw_CoD2x_01.iwd', COD2X_KEPT = 'cod2x/' + COD2X_FILES, COD2X_PLACED = 'main/' + COD2X_FILES;

  async function homeFile(home, path) {
    try { return await (await opfsFileHandle(home, path, false)).getFile(); }
    catch (error) { if (error?.name === 'NotFoundError') return null; throw error; }
  }
  async function writeHomeFile(home, path, file) {
    const stream = await (await opfsFileHandle(home, path, true)).createWritable();
    // A copy that stops halfway leaves what was there.
    try { await stream.write(file); await stream.close(); }
    catch (error) { await stream.abort().catch(() => {}); throw error; }
  }
  async function sameFile(left, right) {
    if (!left || !right || left.size !== right.size) return false;
    const [a, b] = (await Promise.all([left.arrayBuffer(), right.arrayBuffer()])).map(data => new Uint8Array(data));
    return a.every((value, index) => value === b[index]);
  }
  // Called only while holding cod2-player-home, before the engine reads the folder.
  async function placeCod2xFiles(home, wanted) {
    const kept = await homeFile(home, COD2X_KEPT);
    if (!kept) return;
    const placed = await sameFile(kept, await homeFile(home, COD2X_PLACED));
    if (wanted && !placed) await writeHomeFile(home, COD2X_PLACED, kept);
    if (!wanted && placed) await (await opfsDir(home, 'main', false)).removeEntry(COD2X_FILES);
  }
  // export-end

  async function queryPerm(handle) {
    if (!handle || typeof handle.queryPermission !== 'function') return 'denied';
    return handle.queryPermission({ mode: 'read' });
  }
  async function requestPerm(handle) {
    if (!handle || typeof handle.requestPermission !== 'function') return 'denied';
    return handle.requestPermission({ mode: 'read' });
  }

  // Whether the folder that the player chose is still there and may be read.
  async function folderOpens(handle) {
    try {
      if (await queryPerm(handle) !== 'granted') return false;
      await handle.values().next();
      return true;
    } catch { return false; }
  }

  async function inspectInstall(handle) {
    var entries = await scanInstall(handle);
    if (!looksLikeInstall(entries)) {
      throw new Error('That folder does not look like a CoD2 install ' +
        '(no main/*.iwd found). Pick the folder that contains "main".');
    }

    var files = entries.map(function (e) {
      return { path: e.rel, file: e.file, size: e.size };
    });
    return { name: handle.name || 'cod2', files: files };
  }

  var OPFS_HOME = 'home';
  async function opfsHomeDir(create) {
    var root = await opfsRoot();
    return opfsDir(root, OPFS_HOME, create !== false);
  }

  // The profiles as the launcher and the game share them. active.txt names the
  // one that the next game plays with.
  const PLAYERS = 'main/players';
  const CONNECTION = '.studio-connection.json';
  const COPY = /^csconn[0-9a-f]{32}$/;
  const WATCHED = 'main/demos/.watching';
  const absent = error => error?.name === 'NotFoundError';

  async function textIn(folder, name) {
    try { return await (await (await folder.getFileHandle(name)).getFile()).text(); }
    catch (error) { if (absent(error)) return null; throw error; }
  }
  async function removeFrom(folder, name, options) {
    try { await folder.removeEntry(name, options); }
    catch (error) { if (!absent(error)) throw error; }
  }
  const profileNamed = text => (text ?? '').trim().replace(/^"(.*)"$/, '$1');
  const sameName = (left, right) => typeof right === 'string' && left.toLowerCase() === right.toLowerCase();

  async function bindsFile(profile) {
    const digest = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(profile.toLowerCase()));
    return 'cs_' + [...new Uint8Array(digest, 0, 20)].map(byte => byte.toString(16).padStart(2, '0')).join('') + '.cfg';
  }

  async function playersIn(home) {
    try { return await opfsDir(home, PLAYERS, false); }
    catch (error) { if (absent(error)) return null; throw error; }
  }

  async function hasConfig(players, profile) {
    if (!profile || /[/\\]/.test(profile)) return false;
    try { return await textIn(await players.getDirectoryHandle(profile), 'config_mp.cfg') !== null; }
    catch (error) { if (absent(error)) return false; throw error; }
  }

  // export-begin: codx
  // The last value a config gives a setting, and where in the text it stands, or null. A bind's own commands don't count.
  function settingIn(config, name) {
    let found = null;
    for (const {0:command, index} of config.matchAll(/(?:"[^"\r\n]*"?|[^";\r\n])+/g)) {
      const match = /^\s*seta?\s+"?(\w+)"?\s+"?([^"\s]*)/i.exec(command);
      if (match?.[1].toLowerCase() === name) found = {value:match[2], at:index + match[0].length - match[2].length};
    }
    return found;
  }

  // The page once started CoD2x without m_rinput, and the game saved its own 0 in every profile it played. The
  // Windows game has no in_rawmouse, so a profile with that on and m_rinput 0 was saved here. Those get 1, once for a
  // player's folder: any later 0 is the player's. A 0 typed in the console before that looks the same and goes too. Called only while holding cod2-player-home, before the engine reads a profile.
  const RAW_MOUSE_SEEN = '.raw-mouse';
  // Whether History says that an import or the player brought the 0. A loadout made by an import starts with an entry
  // whose two sides are the same, and so does a copy, which has the 0 of the one it was made from.
  async function rawMouseChosenOff(profile) {
    let history;
    try { history = await profile.getDirectoryHandle('history'); }
    catch (error) { if (absent(error)) return false; throw error; }
    const isOff = config => settingIn(atob(config), 'm_rinput')?.value === '0';
    for await (const [name] of history.entries()) {
      try {
        const {source, beforeData, data} = JSON.parse(await textIn(history, name));
        if (source !== 'gameSession' && isOff(data) && (!isOff(beforeData) || source === 'import' && beforeData === data)) return true;
      } catch { /* An entry that can't be read says nothing. */ }
    }
    return false;
  }
  async function putRawMouseRight(home) {
    if (await textIn(home, RAW_MOUSE_SEEN) !== null) return;
    const players = await playersIn(home);
    if (players) for await (const [name, profile] of players.entries()) {
      if (profile.kind !== 'directory' || !await hasConfig(players, name)) continue;
      const handle = await profile.getFileHandle('config_mp.cfg');
      const bytes = new Uint8Array(await (await handle.getFile()).arrayBuffer());
      // One letter for each byte, whatever the name in the file is written in.
      const config = new TextDecoder('latin1').decode(bytes), mode = settingIn(config, 'm_rinput');
      if (mode?.value !== '0' || settingIn(config, 'in_rawmouse')?.value !== '1' ||
          await rawMouseChosenOff(profile)) continue;
      bytes[mode.at] = '1'.charCodeAt(0);
      const file = await handle.createWritable();
      try { await file.write(bytes); await file.close(); }
      catch (error) { await file.abort().catch(() => {}); throw error; }
    }
    await home.getFileHandle(RAW_MOUSE_SEEN, {create:true});
  }
  // export-end

  function connectionIn(text) {
    try {
      const {id, before, applied, copy} = JSON.parse(text);
      return {id, before:Uint8Array.from(atob(before), byte => byte.charCodeAt(0)), applied, copy:COPY.test(copy) ? copy : null};
    } catch { return {id:null, before:new Uint8Array(), applied:null, copy:null}; }
  }

  var Cod2Fs = {
    OPFS_ROOT: OPFS_ROOT,
    OPFS_HOME: OPFS_HOME,
    hasFsAccess: hasFsAccess,
    hasOpfs: hasOpfs,
    refusedStorage: function (error) { return REFUSALS.includes(error?.name); },
    tryStorage: tryStorage,

    folderFiles: folderFiles,
    // `check` looks at the files of a folder and refuses it before anything is copied or remembered.
    async cacheFolderFiles(files, onProgress, {check, signal} = {}) {
      const entries = files.filter(e => isInstallPath(e.path) && !emptyArchive(e.path, e.file.size))
        .map(e => ({rel: e.path, file: e.file, size: e.file.size}));
      if (!looksLikeInstall(entries)) throw new Error('No nonempty main/*.iwd archive found.');
      await check?.(entries.map(({rel, file}) => ({path: rel, file})));
      return copyToOpfs(entries, onProgress, undefined, signal);
    },
    inspectInstall,
    async enumerateInstall(handle, {check} = {}) {
      const install = await inspectInstall(handle);
      await check?.(install.files);
      await idbWrite(store => store.put(handle, KEY_DIR_HANDLE));
      return install;
    },
    opfsHomeDir: opfsHomeDir,
    // Called only while holding cod2-player-home, before the engine can write.
    // Older .tmp.XXXXXX names are indistinguishable from user backups.
    async discardAbandonedProfileWrites(home) {
      try {
        const players = await opfsDir(home, 'main/players', false);
        for await (const profile of players.values()) {
          if (profile.kind !== 'directory') continue;
          for await (const file of profile.values()) {
            if (file.kind === 'file' && /^config_mp\.cfg\.tmp\.cod2-[A-Za-z0-9]{6}$/.test(file.name)) {
              await profile.removeEntry(file.name).catch(() => {});
            }
          }
        }
      } catch {
        // A new home has no players yet. Cleanup must never prevent startup.
      }
    },

    // A join can play with another loadout, or with a copy of one that has other
    // values, for that server only. This puts the player's own choice back and
    // removes the copy, unless the choice belongs to the start named by `keep`.
    // Answers whether that one stands. Call it only while holding
    // cod2-player-home. Each step can be repeated, so a tab that is closed in
    // the middle leaves nothing that the next call can't finish.
    async settleConnection(home, keep) {
      const players = await playersIn(home);
      const text = players && await textIn(players, CONNECTION);
      if (!text) return false;
      const connection = connectionIn(text);
      if (keep && connection.id === keep) return true;
      const active = profileNamed(await textIn(players, 'active.txt'));
      // A profile that the player chose in the game since then stays.
      if (active && (sameName(active, connection.applied) || COPY.test(active))) {
        if (await hasConfig(players, profileNamed(new TextDecoder().decode(connection.before)))) {
          const file = await (await players.getFileHandle('active.txt', {create:true})).createWritable();
          await file.write(connection.before);
          await file.close();
        } else await removeFrom(players, 'active.txt');
      }
      if (connection.copy) {
        await removeFrom(players, connection.copy, {recursive:true});
        await removeFrom(await opfsDir(home, 'main', false), await bindsFile(connection.copy));
      }
      await removeFrom(players, CONNECTION);
      return false;
    },

    // A recording whose name the game can't be given is watched from one copy with
    // a place of its own. True while the game that names it may use it; for every
    // other start, and once that game is over, the copy goes. Same lock.
    async settleWatched(home, keep) {
      let place;
      try { place = await opfsDir(home, WATCHED, false); }
      catch (error) { if (absent(error)) return false; throw error; }
      if (keep) {
        try { await place.getFileHandle('recording.dm_1'); return true; }
        catch (error) { if (absent(error)) return false; throw error; }
      }
      await removeFrom(place, 'recording.dm_1');
      // Anything else in there isn't ours: then the folder stays.
      if ((await place.entries().next()).done) await removeFrom(await opfsDir(home, 'main/demos', false), '.watching');
      return false;
    },

    // The file with the advanced binds of the profile in use, or null. The game
    // reads only config_mp.cfg by itself, so this one is run at its start.
    async advancedBinds(home) {
      const players = await playersIn(home);
      const active = players && profileNamed(await textIn(players, 'active.txt'));
      if (!active) return null;
      const name = await bindsFile(active);
      return await textIn(await opfsDir(home, 'main', false), name) === null ? null : name;
    },

    async getCacheMeta() {
      var m = await idbGet(KEY_CACHE_META);
      if (!m || !m.ready) return null;
      // Do not mount player files copied by older versions of the picker.
      const files = m.files.filter(e => isInstallPath(e.path) && !emptyArchive(e.path, e.size));
      return looksLikeInstall(files) ? {...m, files} : null;
    },

    getSavedHandle() { return idbGet(KEY_DIR_HANDLE); },

    queryHandlePermission: queryPerm,
    requestHandlePermission: requestPerm,
    folderOpens: folderOpens,

    async pickDirectory() {
      if (!hasFsAccess()) {
        throw new Error('This browser lacks the File System Access API ' +
          '(Chromium-only). Use Chrome, Edge, or another Chromium browser.');
      }
      return global.showDirectoryPicker({ id: 'cod2', mode: 'read' });
    },

    async ingestHandle(handle, onProgress, {check, signal} = {}) {
      if (onProgress) onProgress({ phase: 'scan' });
      var entries = await scanInstall(handle);
      if (!looksLikeInstall(entries)) {
        throw new Error('That folder does not look like a CoD2 install ' +
          '(no main/*.iwd found). Pick the folder that contains "main".');
      }
      await check?.(entries.map(({rel, file}) => ({path: rel, file})));
      var meta = await copyToOpfs(entries, onProgress, handle, signal);
      if (onProgress) onProgress({ phase: 'done', fileCount: entries.length });
      return meta;
    },

    async readCached(file) {
      // Older records use the original on-disk path.
      const record = typeof file === 'string'
        ? (await this.getCacheMeta())?.files.find(entry => entry.path === file)
        : file;
      if (!record || !isInstallPath(record.path) || emptyArchive(record.path, record.size))
        throw new DOMException('File is absent from the cached installation', 'NotFoundError');
      return opfsRead(record.storagePath || record.path);
    },

    download: {
      directory: OPFS_ROOT + '/' + DOWNLOAD,
      // The folder import's own choice of files.
      wanted: path => /^main\//i.test(path) && isInstallPath(path) && isWantedFile(path),
      adopt: adoptDownload,
      async note() {
        try {
          const kept = await (await downloadDirectory()).getFileHandle(DOWNLOAD_NOTE);
          return JSON.parse(await (await kept.getFile()).text());
        } catch { return null; }
      },
      // Without a file of the download there is nothing to note, so this never makes the folder.
      async keepNote(note) {
        const writer = await (await (await downloadDirectory()).getFileHandle(DOWNLOAD_NOTE, {create: true})).createWritable();
        await writer.write(JSON.stringify(note));
        await writer.close();
      },
      async discard() {
        try { await (await opfsDir(await opfsRoot(), OPFS_ROOT, false)).removeEntry(DOWNLOAD, {recursive: true}); }
        catch (error) { if (error?.name !== 'NotFoundError') throw error; }
      },
    },

    hosted: {
      directory: HOSTED,
      space: availableSpace,
      records: hostedRecords,
      change: changeHosted,
      async read(name) {
        return (await (await opfsDir(await opfsRoot(), HOSTED, false)).getFileHandle(name)).getFile();
      },
      log: id => idbGet(HOSTED_LOG + id),
      keepLog: id => keepValue(HOSTED_LOG + id),
    },

    // export-begin: codx
    putRawMouseRight,
    // What a start of CoD2x sets m_rinput to, or null when the loadout says it. CoD2x registers it as 0, and then takes
    // the mouse with the system's acceleration. The rule is the desktop launcher's: raw, unless the loadout turned the
    // game's own switch off. `imported` is a config that the game reads after the loadout.
    async rawMouse(home, imported = '') {
      const players = home && await playersIn(home);
      const active = players && profileNamed(await textIn(players, 'active.txt'));
      const loadout = active && await hasConfig(players, active)
        ? await textIn(await players.getDirectoryHandle(active), 'config_mp.cfg') : '';
      const said = name => settingIn(imported, name) ?? settingIn(loadout, name);
      return said('m_rinput') ? null : said('in_rawmouse')?.value === '0' ? '0' : '1';
    },
    cod2xFiles: {
      // Where the game finds them in the player's folder, or null.
      async placed(home) { return await homeFile(home, COD2X_PLACED) && COD2X_PLACED; },
      async read() {
        try { return await homeFile(await opfsHomeDir(false), COD2X_KEPT); }
        catch (error) { if (error?.name === 'NotFoundError') return null; throw error; }
      },
      async keep(file) { await writeHomeFile(await opfsHomeDir(true), COD2X_KEPT, file); },
      // False while the game has the player's folder.
      remove() {
        return navigator.locks.request('cod2-player-home', {ifAvailable: true}, async lock => {
          if (!lock) return false;
          const home = await opfsHomeDir(true);
          await placeCod2xFiles(home, false);
          try { await (await opfsDir(home, 'cod2x', false)).removeEntry(COD2X_FILES); }
          catch (error) { if (error?.name !== 'NotFoundError') throw error; }
          return true;
        });
      },
      place: placeCod2xFiles,
      isIn: files => files.some(({path}) => path.toLowerCase() === COD2X_PLACED.toLowerCase()),
    },
    // export-end

    clearCache() { return withInstallLock(opfsClearCache); },
    forgetHandle() { return idbWrite(store => store.delete(KEY_DIR_HANDLE)); }
  };

  global.Cod2Fs = Cod2Fs;
})(typeof window !== 'undefined' ? window : this);
