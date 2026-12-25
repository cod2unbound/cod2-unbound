/* Operator-provisioned stock archives and local player mods. Cache keys are immutable content hashes. */
const HostedAssets = (() => {
  const base = new URL('game-data/', document.baseURI);
  async function download(url, options = {cache:'no-store'}) {
    const response = await fetch(url, options);
    if (response.status === 429)
      throw new Error('The game host is receiving too many requests. Wait a moment, then reload.');
    return response;
  }

  // Keep the launcher's request with this list, even if a second manifest
  // is fetched before the first one has finished loading.
  const pacedLists = new WeakSet();
  async function manifest(directory = base) {
    const url = new URL('manifest.json', directory);
    const response = await download(url);
    if (response.status === 404) return null;
    if (!response.ok) throw new Error('Could not read the multiplayer file list (HTTP ' + response.status + ').');
    const data = await response.json();
    // Only the local launcher can include a player's maps and mod folders. Keep
    // remote manifests restricted to the stock game directory.
    const local = base.hostname === '127.0.0.1' && url.origin === base.origin &&
      location.origin === base.origin && !response.redirected;
    const stock = /^main\/[\w.-]+\.iwd$/i;
    const localMap = /^main\/(?!\.)(?!.*\.\.)[\w!+().~\[\]-]+\.iwd$/i;
    const mod = /^(?!main\/)(?!.*\.\.)(?:(?!players\/)[\w-][\w.-]*\/){1,2}[\w!+().~\[\]-]+\.iwd$/i;
    const seen = new Set();
    if (!data || data.version !== 1 || !Array.isArray(data.files) || !data.files.length ||
        !data.files.every(f => {
          if (!f || typeof f.path !== 'string' || !(stock.test(f.path) || (local && (localMap.test(f.path) || mod.test(f.path)))) ||
              !/^[a-f0-9]{64}$/.test(f.sha256) ||
              !Number.isSafeInteger(f.size) || f.size <= 0 || seen.has(f.path.toLowerCase())) return false;
          seen.add(f.path.toLowerCase());
          return true;
        }) || !data.files.some(f => stock.test(f.path))) throw new Error('Invalid multiplayer file list.');
    if (local && data.paceArchiveReads === true) pacedLists.add(data.files);
    return data;
  }

  // The disk build exposes verified blobs under these immutable names. Each
  // launch links only the archives in its own manifest into the game directory.
  const diskDirectory = 'hosted-iwd-v1';

  class ArchiveIntegrityError extends Error {}

  // Some browsers retain a full temporary copy after a writable stream closes.
  // Write into an unpublished sibling and move it into place after verification.
  async function archiveWriter(disk, handle) {
    const name = '.pending-' + handle.name;
    const staged = await disk.getFileHandle(name, {create:true});
    let worker, offset = 0, workerError;
    function request(operation, payload = {}, transfer = []) {
      return new Promise((resolve, reject) => {
        worker.onerror = worker.onmessageerror = event => {
          workerError = new Error(event.message || 'Archive worker failed.');
          reject(workerError);
        };
        worker.onmessage = ({data}) => data.error ?
          reject(Object.assign(new Error(data.error), data.name && {name:data.name})) : resolve(data);
        if (workerError) reject(workerError);
        else worker.postMessage({operation, ...payload}, transfer);
      });
    }
    async function abort() {
      try { if (worker) await request('abort'); }
      finally {
        worker?.terminate();
        await disk.removeEntry(name);
      }
    }
    try {
      worker = new Worker(new URL('../archive_writer.js', base));
      const {unsupported} = await request('open', {directory:disk.name, name});
      if (unsupported) {
        await abort();
        return handle.createWritable();
      }
    } catch (error) {
      await abort().catch(() => {});
      throw error;
    }
    return {
      async write(bytes) {
        const size = bytes.byteLength;
        const reply = await request('write', {bytes, offset}, [bytes]);
        offset += size;
        // A cached older worker acknowledges the write without returning storage.
        return reply.bytes ?? new ArrayBuffer(size);
      },
      async close() {
        await request('close');
        await staged.move(disk, handle.name);
        worker.terminate();
      },
      abort
    };
  }

  // Downloads and cached files without a block index use the whole-file hash.
  async function verifyStream(file, body, progress, disk, handle) {
    // A default fetch reader can hand us most of an archive in one chunk.
    // Ask byte streams to fill our verification block directly instead.
    let reader, byob = false;
    try {
      reader = body.getReader({mode: 'byob'});
      byob = true;
    } catch (error) {
      if (!(error instanceof TypeError)) throw error;
      reader = body.getReader();
    }
    let block = new Uint8Array(256 * 1024);
    let used = 0, offset = 0, writer, hash;
    try {
      if (handle) writer = disk ? await archiveWriter(disk, handle) : await handle.createWritable();
      hash = Module._cod2_archive_hash_begin();
      if (!hash) throw new Error('Insufficient memory to verify ' + file.path);
      async function flush() {
        const bytes = block.subarray(0, used);
        Module.ccall('cod2_archive_hash_update', null, ['number', 'array', 'number'], [hash, bytes, used]);
        // Safari writes the entire backing buffer for a shorter typed-array view.
        const returned = await writer?.write(used === block.length ? block.buffer : block.buffer.slice(0, used));
        if (returned) block = new Uint8Array(returned);
        used = 0;
      }
      for (;;) {
        // Safari rejects a minimum read larger than the queued tail of a
        // closed byte stream. Let short reads fill the same bounded block.
        const chunk = byob ? await reader.read(block.subarray(used)) : await reader.read();
        // A short final BYOB read can return bytes and done together. Record
        // their length before the worker takes ownership of the buffer.
        if (byob && chunk.value) block = new Uint8Array(chunk.value.buffer);
        const length = chunk.value?.byteLength ?? 0;
        if (length > file.size - offset)
          throw new ArchiveIntegrityError('Unexpected archive size for ' + file.path);
        for (let cursor = 0; cursor < length;) {
          const n = Math.min(block.length - used, length - cursor);
          if (!byob) block.set(chunk.value.subarray(cursor, cursor + n), used);
          cursor += n;
          used += n;
          if (used === block.length) await flush();
        }
        offset += length;
        if (length) progress(offset);
        if (chunk.done) break;
      }
      if (offset !== file.size) throw new ArchiveIntegrityError('Incomplete download of ' + file.path);
      if (used) await flush();
      if (hash) {
        const matches = Module.ccall('cod2_archive_hash_end', 'number', ['number', 'string'], [hash, file.sha256]);
        hash = 0;
        if (!matches) throw new ArchiveIntegrityError('Checksum mismatch for ' + file.path);
      }
      await writer?.close();
    } catch (error) {
      if (hash) Module._cod2_archive_hash_end(hash, 0);
      if (writer) await writer.abort().catch(() => {});
      await reader.cancel().catch(() => {});
      throw error;
    } finally { reader.releaseLock(); }
  }

  async function matchesDigest(bytes, expected) {
    const hash = new Uint8Array(await crypto.subtle.digest('SHA-256', bytes));
    return Array.from(hash, b => b.toString(16).padStart(2, '0')).join('') === expected;
  }

  // A fresh ArrayBuffer for every range can leave hundreds of MiB waiting
  // for collection. Share a reader across the serial checks in one load.
  function archiveReader(paceReads) {
    let worker, openByName = false, disabled = typeof Worker !== 'function';
    function stop() {
      worker?.terminate();
      worker = undefined;
      disabled = true;
    }
    async function check(handle, size, blocks, report) {
      if (disabled) return;
      try {
        worker ||= new Worker(new URL('../archive_writer.js', base));
        const result = await new Promise((resolve, reject) => {
          worker.onerror = worker.onmessageerror = reject;
          worker.onmessage = ({data}) => {
            if (data.progress !== undefined) report(data.progress);
            else resolve(data);
          };
          const request = {operation:'verify', size, blocks, paceReads};
          if (!openByName) {
            try { return worker.postMessage({...request, handle}); }
            catch (error) {
              if (error.name !== 'DataCloneError') throw error;
              // Safari can open OPFS files in a worker but cannot clone the handle.
              openByName = true;
            }
          }
          worker.postMessage({...request, directory:diskDirectory, name:handle.name});
        });
        if (typeof result.valid === 'boolean') return result.valid;
        // A busy handle affects this file only. Keep the worker and its
        // reusable buffer available for the next archive.
        if (result.error) return;
      } catch {
        // A failed worker can still be replaced by range reads.
      }
      // Older cached workers acknowledge unknown operations with {}.
      stop();
    }
    return {check, stop, paceReads};
  }

  async function validOnDisk(file, handle, report, reader) {
    const stored = await handle.getFile();
    if (stored.size !== file.size) return false;
    // Chrome can stall on the first stream read after an interrupted install.
    // Read each indexed range directly, including the short final block.
    const stride = 4 * 1024 * 1024;
    const blocks = file.sha256_4mib;
    if (Array.isArray(blocks) && blocks.length === Math.ceil(file.size / stride) &&
        blocks.every(value => /^[a-f0-9]{64}$/.test(value)) && crypto.subtle) {
      const valid = await reader.check(handle, file.size, blocks, report);
      if (valid !== undefined) return valid;
      // Apply the same 32 MiB / 100 ms limit as archive_writer.js when
      // synchronous reads are unavailable. Count hashing time as well.
      let startTime = reader.paceReads ? performance.now() : 0;
      for (let i = 0; i < blocks.length; ++i) {
        const start = i * stride, end = Math.min(file.size, start + stride);
        if (reader.paceReads && start && start % (32 * 1024 * 1024) === 0) {
          const delay = 100 - (performance.now() - startTime);
          if (delay > 0) await new Promise(resolve => setTimeout(resolve, delay));
          startTime = performance.now();
        }
        const bytes = await stored.slice(start, end).arrayBuffer();
        if (bytes.byteLength !== end - start || !await matchesDigest(bytes, blocks[i])) return false;
        report(end);
      }
      return true;
    }
    try {
      await verifyStream(file, stored.stream(), report);
      return true;
    } catch (error) {
      if (error instanceof ArchiveIntegrityError) return false;
      throw error;
    }
  }

  // Check only files still needed in OPFS. The same content can be mounted
  // under multiple paths and a second edition can reuse an existing install.
  async function checkSpace(files, disk) {
    let estimate;
    try { estimate = await navigator.storage.estimate(); }
    catch { return; } // Some private browsing modes cannot report a quota.
    // 2 GiB is what Brave tells every site, whatever it allows (cod2_fs.js).
    if (!Number.isFinite(estimate?.quota) || !Number.isFinite(estimate.usage) || estimate.quota === 2 ** 31) return;
    const free = Math.max(0, estimate.quota - estimate.usage);
    const sizes = new Map(files.map(file => [file.sha256, file.size]));
    if ([...sizes.values()].reduce((sum, size) => sum + size, 0) <= free) return;
    let needed = 0;
    for (const [hash, size] of sizes) {
      try {
        const handle = await disk.getFileHandle(hash);
        if ((await handle.getFile()).size === size) continue;
      } catch (error) {
        if (error.name !== 'NotFoundError') throw error;
      }
      needed += size;
    }
    if (needed > free) {
      const mb = 1024 * 1024;
      throw new Error('Game files need ' + Math.ceil(needed / mb) + ' MiB of browser storage. ' +
        Math.floor(free / mb) + ' MiB available. Free some space, then reload.');
    }
  }

  async function load(files, mount, progress, diskBacked = false) {
    const disk = diskBacked && await (await navigator.storage.getDirectory())
      .getDirectoryHandle(diskDirectory, {create: true});
    if (disk) await checkSpace(files, disk);
    const cache = globalThis.caches && await caches.open('cod2-hosted-iwd-v1').catch(() => null);
    const total = files.reduce((sum, file) => sum + file.size, 0);
    let done = 0;
    const reader = archiveReader(pacedLists.has(files));
    async function loadFile(file, staging) {
      // A bad block can restart the same file from byte zero. Keep the
      // overall bar steady while the replacement catches up.
      let furthest = 0, repairing = false;
      function report(offset) {
        if (offset < furthest) repairing = true;
        furthest = Math.max(furthest, offset);
        const label = repairing ?
          'Repairing ' + file.path + ' · ' + Math.floor(100 * offset / file.size) + '%' : file.path;
        progress(done + furthest, total, label);
      }
      let handle;
      if (disk) {
        handle = await disk.getFileHandle(file.sha256, {create: true});
        if (await validOnDisk(file, handle, report, reader)) {
          await mount(file);
          done += file.size;
          progress(done, total, file.path);
          return;
        }
      }
      const url = new URL(file.sha256, base);
      // Launchers on the same origin share the verified bytes.
      // Keep the root launcher's existing keys and read nested legacy entries.
      const key = new URL('/game-data/' + file.sha256, base);
      let hit = cache && await cache.match(key);
      if (!hit && cache && key.href !== url.href) {
        hit = await cache.match(url);
        if (hit && !disk) {
          try {
            await cache.put(key, hit.clone());
            await cache.delete(url);
          } catch { /* The legacy entry remains usable when storage is full. */ }
        }
      }
      if (disk) {
        if (hit) {
          try { await verifyStream(file, hit.body, report, staging, handle); }
          catch (error) {
            if (!(error instanceof ArchiveIntegrityError)) throw error;
            hit = null;
          }
        }
        if (!hit) {
          const response = await download(url);
          if (!response.ok) throw new Error('Download failed for ' + file.path + ' (HTTP ' + response.status + ').');
          await verifyStream(file, response.body, report, staging, handle);
        }
        await mount(file);
        done += file.size;
        progress(done, total, file.path);
        return;
      }
      let bytes;
      if (hit) bytes = new Uint8Array(await hit.arrayBuffer());
      if (!bytes || bytes.length !== file.size || !await matchesDigest(bytes, file.sha256)) {
        const response = await download(url);
        if (!response.ok) throw new Error('Download failed for ' + file.path + ' (HTTP ' + response.status + ').');
        bytes = new Uint8Array(file.size);
        let offset = 0;
        const reader = response.body.getReader();
        try {
          for (;;) {
            const chunk = await reader.read();
            if (chunk.done) break;
            if (chunk.value.length > bytes.length - offset) throw new Error('Unexpected archive size for ' + file.path);
            bytes.set(chunk.value, offset);
            offset += chunk.value.length;
            progress(done + offset, total, file.path);
          }
        } finally { reader.releaseLock(); }
        if (offset !== file.size) throw new Error('Incomplete download of ' + file.path);
        if (!await matchesDigest(bytes, file.sha256))
          throw new Error('Checksum mismatch for ' + file.path);
        if (cache) await cache.put(key, new Response(bytes)).catch(() => {});
      }
      await mount(file, bytes);
      done += bytes.length;
      progress(done, total, file.path);
    }
    try {
      for (const file of files) {
        if (disk && typeof FileSystemFileHandle.prototype.move === 'function' && navigator.locks) {
          // Check the cache under the same lock as publication. Competing tabs reuse
          // the winner's file. A retry truncates a staging file left by a closed tab.
          await navigator.locks.request(diskDirectory + '/' + file.sha256, () => loadFile(file, disk));
        } else {
          await loadFile(file, null);
        }
      }
    } finally {
      reader.stop();
    }
  }

  return { manifest, load, diskDirectory, download };
})();
