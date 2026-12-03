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

  async function load(files, mount, progress) {
    const cache = globalThis.caches && await caches.open('cod2-hosted-iwd-v1').catch(() => null);
    const total = files.reduce((sum, file) => sum + file.size, 0);
    let done = 0;
    for (const file of files) {
      const url = new URL(file.sha256, base);
      // Stock and CoD2x launchers on the same origin share the verified bytes.
      // Keep the root launcher's existing keys and read nested legacy entries.
      const key = new URL('/game-data/' + file.sha256, base);
      let hit = cache && await cache.match(key);
      if (!hit && cache && key.href !== url.href) {
        hit = await cache.match(url);
        if (hit) {
          try {
            await cache.put(key, hit.clone());
            await cache.delete(url);
          } catch { /* The legacy entry remains usable when storage is full. */ }
        }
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

  return { manifest, load };
})();
