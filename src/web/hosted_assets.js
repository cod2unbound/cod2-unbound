/* Operator-provisioned stock archives. Cache keys are immutable content hashes. */
const HostedAssets = (() => {
  const base = new URL('game-data/', document.baseURI);
  async function manifest() {
    const response = await fetch(new URL('manifest.json', base), { cache: 'no-store' });
    if (response.status === 404) return null;
    if (!response.ok) throw new Error('Could not read the multiplayer file list (HTTP ' + response.status + ').');
    const data = await response.json();
    const seen = new Set();
    if (!data || data.version !== 1 || !Array.isArray(data.files) || !data.files.length ||
        !data.files.every(f => {
          if (!f || typeof f.path !== 'string' || !/^main\/[\w.-]+\.iwd$/i.test(f.path) || !/^[a-f0-9]{64}$/.test(f.sha256) ||
              !Number.isSafeInteger(f.size) || f.size <= 0 || seen.has(f.path.toLowerCase())) return false;
          seen.add(f.path.toLowerCase());
          return true;
        })) throw new Error('Invalid multiplayer file list.');
    return data;
  }

  // The disk build exposes verified blobs under these immutable names. Each
  // launch links only the archives in its own manifest into the game directory.
  const diskDirectory = 'hosted-iwd-v1';

  class ArchiveIntegrityError extends Error {}

  // OPFS publishes the new file on close. A failed transfer leaves the prior
  // file intact and never exposes a partially verified archive to the engine.
  async function streamToDisk(file, response, handle, progress) {
    const reader = response.body.getReader();
    const block = new Uint8Array(256 * 1024);
    let used = 0, offset = 0, writer, hash;
    try {
      writer = await handle.createWritable();
      hash = Module._cod2_archive_hash_begin();
      if (!hash) throw new Error('Insufficient memory to verify ' + file.path);
      async function flush() {
        const bytes = block.subarray(0, used);
        Module.ccall('cod2_archive_hash_update', null, ['number', 'array', 'number'], [hash, bytes, used]);
        // Safari writes the entire backing buffer for a shorter typed-array view.
        await writer.write(used === block.length ? block.buffer : block.buffer.slice(0, used));
        used = 0;
      }
      for (;;) {
        const chunk = await reader.read();
        if (chunk.done) break;
        if (chunk.value.length > file.size - offset)
          throw new ArchiveIntegrityError('Unexpected archive size for ' + file.path);
        for (let cursor = 0; cursor < chunk.value.length;) {
          const n = Math.min(block.length - used, chunk.value.length - cursor);
          block.set(chunk.value.subarray(cursor, cursor + n), used);
          cursor += n;
          used += n;
          if (used === block.length) await flush();
        }
        offset += chunk.value.length;
        progress(offset);
      }
      if (offset !== file.size) throw new ArchiveIntegrityError('Incomplete download of ' + file.path);
      if (used) await flush();
      const matches = Module.ccall('cod2_archive_hash_end', 'number', ['number', 'string'], [hash, file.sha256]);
      hash = 0;
      if (!matches) throw new ArchiveIntegrityError('Checksum mismatch for ' + file.path);
      await writer.close();
    } catch (error) {
      if (hash) Module._cod2_archive_hash_end(hash, 0);
      if (writer) await writer.abort().catch(() => {});
      await reader.cancel().catch(() => {});
      throw error;
    } finally { reader.releaseLock(); }
  }

  async function load(files, mount, progress, diskBacked = false) {
    const disk = diskBacked && await (await navigator.storage.getDirectory())
      .getDirectoryHandle(diskDirectory, {create: true});
    const cache = globalThis.caches && await caches.open('cod2-hosted-iwd-v1').catch(() => null);
    const total = files.reduce((sum, file) => sum + file.size, 0);
    let done = 0;
    for (const file of files) {
      let handle;
      if (disk) {
        handle = await disk.getFileHandle(file.sha256, {create: true});
        if ((await handle.getFile()).size === file.size) {
          await mount(file);
          done += file.size;
          progress(done, total, file.path);
          continue;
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
        const report = offset => progress(done + offset, total, file.path);
        if (hit) {
          try { await streamToDisk(file, hit, handle, report); }
          catch (error) {
            if (!(error instanceof ArchiveIntegrityError)) throw error;
            hit = null;
          }
        }
        if (!hit) {
          const response = await fetch(url, { cache: 'no-store' });
          if (!response.ok) throw new Error('Download failed for ' + file.path + ' (HTTP ' + response.status + ').');
          await streamToDisk(file, response, handle, report);
        }
        await mount(file);
        done += file.size;
        progress(done, total, file.path);
        continue;
      }
      let bytes;
      if (hit) bytes = new Uint8Array(await hit.arrayBuffer());
      if (!bytes || bytes.length !== file.size) {
        const response = await fetch(url, { cache: 'no-store' });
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
        const hash = new Uint8Array(await crypto.subtle.digest('SHA-256', bytes));
        if (Array.from(hash, b => b.toString(16).padStart(2, '0')).join('') !== file.sha256)
          throw new Error('Checksum mismatch for ' + file.path);
        if (cache) await cache.put(key, new Response(bytes)).catch(() => {});
      }
      await mount(file, bytes);
      done += bytes.length;
      progress(done, total, file.path);
    }
  }

  return { manifest, load, diskDirectory };
})();
