# Web Build

This target builds the port with Emscripten, SDL2, WASM, and WebGL2. With the
[Emscripten SDK](https://emscripten.org) active (`emcc` on PATH):

```sh
emcmake cmake -S . -B build-web
cmake --build build-web -j
```

Serve the entire `build-web/` directory on localhost or HTTPS. The site
root opens the launcher. **Launch** starts the multiplayer menu. The direct
entry `cod2.html` still starts the game immediately. The game asks for the
folder containing `main/` when files are needed.

The build keeps no extra state; Emscripten's cache lives under the ignored
build directory.

The target requests a WebGL2/ES3 context with:

```text
-sUSE_SDL=2 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sFULL_ES3=1
```

## Asset loading (point the browser at your CoD2 install)

The page never bundles game assets. On first run it shows a landing screen with
**"Select your Call of Duty 2 folder"**. The loader (`src/web/cod2_fs.js`) then:

1. **Picks the folder** with the File System Access API
   (`showDirectoryPicker`, Chromium-only). Pick either the install root (the
   folder that contains `main/`) or `main/` itself. The folder is validated to
   look like a CoD2 install (it must contain `main/*.iwd`).
   The picker skips `players/` directories and loose `config.cfg`, `config_mp.cfg`,
   `config_mp_server.cfg`, `autoexec.cfg` and `autoexec_mp.cfg` files. Earlier
   copies of these files are excluded from the mounted game. They stay in
   the cache until you clear it. To bring settings over, use
   [Load Config](launcher/README.md#import-a-multiplayer-config).
2. **Caches assets into OPFS** (Origin Private File System) — the iwd archives
   plus loose `*.cfg` / localization / config files the engine reads off disk.
   OPFS is disk-backed and persistent, so the data survives reloads and is never
   uploaded. The importer hashes file contents in 4 MiB chunks and reuses
   matching files. The selected installation becomes available after every
   file has been stored. **Clear cache** frees space used by earlier imports.
   `navigator.storage.persist()` is requested so the cache is not evicted.
   Progress (per file and total MB) is shown.
3. **Remembers the folder**: the `FileSystemDirectoryHandle` is stored in
   IndexedDB. On reload the handle is read back and `queryPermission({mode:'read'})`
   is checked — if `granted`, the game resumes silently; if `prompt`, a
   **"Resume from …"** button calls `requestPermission`. If the disk handle is
   gone or permission is refused, the game boots straight from the OPFS cache
   (**"Play from cached assets"**). **Change folder** re-runs the picker;
   **Clear cache** removes imported files and the saved folder handle.
4. **Mounts the assets into the engine FS** and launches with
   `+set fs_basepath /cod2 +set fs_homepath /cod2home`, so `FS_Startup` finds
   `/cod2/main/*.iwd` and config/savegames persist under `/cod2home`.

Non-Chromium browsers (no File System Access API) fall back to a
`<input webkitdirectory>` picker that streams the selected assets straight into
the engine FS for that session (no folder memory — that needs Chromium).

### Reading a selected folder directly

Build with `-DCOD2_WEB_WORKERFS=ON` in a fresh CMake build directory.
Leave `COD2_WEB_WASMFS` off in the cache. Enabling it explicitly selects
the disk-backed installation described below.

For a local folder the page enumerates the selected files, creates read-only
WasmFS entries at `/install` and passes the File references to the pthread
pool before starting the game. The worker reads slices with FileReaderSync
and keeps a 16 KiB window per file for nearby ZIP reads. Larger requests
read the requested range. No full IWD is staged in the browser file store.
Profiles, saves and downloaded mods use the writable `/opfs/home` tree.
A hosted manifest still selects the hosted asset loader.

The option retains its historical name. Emscripten's JS WORKERFS mount
requires a worker even for setup, while the folder picker runs on the page.
The direct build uses the WasmFS JavaScript file backend instead. It needs
a cross-origin isolated page, browser storage and OffscreenCanvas.

### Other filesystem options

* **Default `make web` — legacy MEMFS.** On boot the OPFS-cached files are
  streamed once into the in-memory FS at `/cod2`. Works on **any** static
  server (no special headers). Trade-off: the assets occupy wasm heap RAM
  (`-sALLOW_MEMORY_GROWTH=1` covers it), so trim to the maps you need.

* **`make web WASMFS=1` — WASMFS + OPFS backend.** The C filesystem is backed by
  WASMFS. Imported files appear under their game paths at `/install`, linked
  to disk-backed data under `/opfs/cod2`. The engine reads IWDs on demand.
  This is the preferred architecture for full installs. It adds `-sWASMFS`,
  `-DWEB_WASMFS` (activates `cod2_mount_opfs()` in
  `src/web/cod2_wasmfs_mount.c`),
  and **`-pthread`** (the OPFS backend proxies blocking I/O to a dedicated
  worker). Because of `-pthread`, the page **must be served cross-origin
  isolated** — the server has to send:

  ```text
  Cross-Origin-Opener-Policy: same-origin
  Cross-Origin-Embedder-Policy: require-corp
  ```

  Without those headers a `-pthread` build will not start. `make web-serve`
  (Python's `http.server`) does **not** send them, so for the WASMFS variant use
  a server that does (e.g. `emrun --no_browser` or a small static server that
  adds the COOP/COEP headers).

## Manual browser test (requires a real browser — cannot be run here)

1. Build and serve:
   ```sh
   source /tmp/emsdk/emsdk_env.sh
   EM_CACHE=/tmp/emscripten_cache TMPDIR=/tmp make web
   make web-serve        # serves build/web/ on http://localhost:8000
   ```
2. Open `http://localhost:8000/cod2.html` in **Chrome or Edge**.
3. Click **"Select your Call of Duty 2 folder"** and choose your CoD2 install
   (the folder containing `main/`). Approve the read permission.
4. Watch the copy progress (per-file + total MB). When it finishes the canvas
   appears and the game starts with `fs_basepath=/cod2`.
5. **Reload the page.** It should resume **without re-picking** — either silently
   (permission still granted) or via the **"Resume from …"** button. Disconnect
   the drive / move the folder and reload: it should offer **"Play from cached
   assets"** and boot from OPFS.
6. Use **Clear cache** to reset, and **Change folder** to point at a different
   install.
7. (Optional) Verify the OPFS cache exists: DevTools → Application → Storage →
   *Origin Private File System* should show imported files in `cod2/.objects/`.
8. For the WASMFS on-demand variant: `make web WASMFS=1`, serve with COOP/COEP
   headers, and confirm it boots without copying the iwds into RAM.

### Manual browser test for a local folder

1. Build with the project's Emscripten SDK and generated web inputs.

   ```sh
   emcmake cmake -S . -B build/direct -DCMAKE_BUILD_TYPE=Release -DCOD2_WEB_WORKERFS=ON
   cmake --build build/direct
   ```

2. Serve `build/direct/` over HTTP with COOP/COEP headers (plain `http.server`
   will not work — pthreads need cross-origin isolation). For example a tiny
   Python server that adds:
   ```text
   Cross-Origin-Opener-Policy: same-origin
   Cross-Origin-Embedder-Policy: require-corp
   ```
3. Open `http://localhost:PORT/cod2.html` in **Chrome or Edge**. Confirm the
   console shows the runtime initializing on a worker (PROXY_TO_PTHREAD).
4. Click **"Select your Call of Duty 2 folder"** and pick
   your Call of Duty 2 install directory (the folder containing `main/`). Grant
   read permission.
   It should say "Reading your install…" then "Mounting N files (read-only, no
   copy)…" and start — **with NO copy progress bar**, because nothing is copied.
5. Verify zero-copy: DevTools → Application → Storage → *Origin Private File
   System* should contain **only `home/`** (config/saves) and **NO `cod2/`**
   asset cache. The wasm heap should not balloon by the size of the iwds.
6. **Reload the page.** It resumes from the remembered handle — silently if
   permission is still `granted`, or via **"Resume from …"** (one click) if
   `prompt`. **No re-pick, no copy.**
7. **Change folder** re-runs the picker and re-mounts. **Clear cache** forgets
   the handle. Player profiles are stored separately under `home/`.

## Preloading (alternative)

To package assets into Emscripten's virtual filesystem at build time instead,
pass paths through `WEB_PRELOAD`:

```sh
make web WEB_PRELOAD="main"
```

Preloading the full `main` directory is large; for iteration, prefer a trimmed
asset directory.
