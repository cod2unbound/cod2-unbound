# Testing multiplayer in a browser

Serve the Emscripten output directory on localhost. The launcher, JavaScript,
Wasm, stylesheet and map image must come from the same build. Choose a licensed
installation containing the multiplayer IWD archives.

Browsers connect through a WebSocket relay. Each connection owns a UDP socket
connected to the dedicated server selected by the operator. Install the Python
`aiohttp` package in a virtual environment. For a local
server listening on UDP port 28979 and a client served on port 18743, run

```sh
python tools/web/game_relay.py --server 127.0.0.1 --port 28979 --listen 18745 --origin http://127.0.0.1:18743
```

Open [the multiplayer launcher](http://127.0.0.1:18743/cod2.html?relay=ws://127.0.0.1:18745/game).
Enter the multiplayer key in the launcher. It is held in memory for the session.
For an internet server, set `--server` and `--port` to its advertised UDP
address and restart the relay. Run the relay on the player's machine and open
the launcher on `127.0.0.1` for retail CD-key authorization. The local relay
forwards authorization packets to `cod2master.activision.com:20700` through
a separate WebSocket. The game server receives the normal game handshake. For modded servers, pass
`--download-base` with the server’s advertised HTTP(S) IWD directory and its
trailing slash. The relay streams archives from that directory to browsers
when the file host does not supply cross-origin headers. A remote
HTTPS deployment needs a same-host WSS endpoint forwarding to the relay.

### Host a stock multiplayer match

A browser can run the game server and play in the match. The relay binds
a UDP port for incoming players. For a loopback match with both the hosting
browser and a joining browser on the same machine, run

```sh
python tools/web/game_relay.py --host-port 28991 --server 127.0.0.1 --port 28991 --listen 18745 --origin http://127.0.0.1:18743
```

Open [the host launcher](http://127.0.0.1:18743/cod2.html?hostRelay=ws://127.0.0.1:18745/host),
choose **Host stock game**, then select a starting map and game type.
Set the time limit in minutes and the score limit for that game type, or leave either field empty to use the game setting. Zero disables that limit.
Search and Destroy also supports a round limit, round length, grace period, and bomb timer. The stock script raises the round length to the grace period if needed.
Under **Map rotation**, use **Add map** for each subsequent map in play order.
After the last map, the match returns to the starting map and the cycle repeats.
Leave the list empty to use the game's own rotation configuration.
Press **Play multiplayer** and keep the host tab open.
Native players connect to the relay's UDP port. Browser players choose
**Join server** with a game relay targeting that same UDP address.
Set `--host-relay ws://127.0.0.1:18745/host` when provisioning to make the
game's **Start New Server** menu and the launcher's host selection use this relay.
Disconnecting from a game hosted through the in-game menu releases the UDP port.
For a LAN match, set `--host-bind` to the relay machine's LAN address and
use that address for joining players. Host control stays on loopback.

On a LAN, a native client can use the console command
`connect <relay-lan-ip>:<host-port>`. With the disk-backed build, a hidden
hosting tab continues processing native players' packets at the stock server
tick rate while the browser allows the page to run. Closing the host tab ends
the match. Internet players need a reachable UDP port on the relay.

A provisioned site loads its archives and opens the game’s multiplayer main menu on the first visit. Run this with Python 3.11 or newer, using an installation whose archives
you are authorized to serve. For example, on the loopback test host:

```sh
python3 tools/web/provision_host.py "/path/to/CoD2" build/web/release --relay ws://127.0.0.1:18745/game
```

To offer a server picker, pass one `--server "Server name" ws://host:port/game`
per join relay. Start each relay with the upstream address for that server.
The first entry is selected by default unless `--relay` specifies another.
A direct link with `?relay=...` selects its own endpoint.

Serve the resulting directory over HTTPS or loopback HTTP. Open `cod2.html`
on the origin allowed by the relay. The provisioner writes a manifest and
content-addressed copies of stock IWDs under `game-data/`. Original filenames
and contents are restored in the game's filesystem for stock pure checks.
Use the same command after an archive update. Clients verify new downloads by
SHA-256 before caching. The game still asks for the player's multiplayer key.


The stock release and the CoD2x protocol build use separate output directories.
With an activated Emscripten SDK, build each from the repository root:

```sh
emcmake cmake -S . -B build/web/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/web/release --parallel
emcmake cmake -S . -B build/web/cod2x-release -DCMAKE_BUILD_TYPE=Release -DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1
cmake --build build/web/cod2x-release --parallel
```

For a full install on a memory-constrained machine, build with
`-DCOD2_WEB_WASMFS=ON` in a separate build directory. Use Emscripten 4.0.15
or later for the [OPFS worker startup fix](https://github.com/emscripten-core/emscripten/pull/25114).
Serve the build with `Cross-Origin-Opener-Policy: same-origin` and
`Cross-Origin-Embedder-Policy: require-corp` over HTTPS or loopback HTTP.
Selecting a game folder streams the archives to browser storage. The engine
reads them from disk during play, and stores player files under its writable
home directory. Hosted installations store each verified archive once on disk.
The stock and CoD2x launchers share those archives on the same origin and
load the files listed in their respective manifests.

Open the host root for the in-game menu. Use `?setup` for the configured relay join and host controls. Add `?perf` to display submitted FPS and p95
frame time. Stock 1.3 gameplay has been verified on local and public dedicated servers.
The CoD2x build supports native identity on loopback with the helper below.
Both renderer modes apply the archived CoD2x `r_filmTweak*` controls to the
scene before drawing the HUD. Identity settings skip the framebuffer copy and
shader pass.

### Local CoD2x multiplayer on macOS

For a browser running on the player’s Mac, compile the identity helper against
the same implementation as the native client. Configure the
CoD2x site's asset manifest to use this relay when provisioning the site.

```sh
clang -O2 -DCOD2_CODX=1 -DCOD2_X64=1 tools/web/local_cod2x_identity.c src/PC/qcommon/cod2x_identity.c -framework CoreFoundation -framework IOKit -o build/web/local-cod2x-identity
python3 tools/web/game_relay.py --server 127.0.0.1 --port 28980 --listen 18749 --origin http://127.0.0.1:18747 --local-cod2x-identity build/web/local-cod2x-identity
```

The relay negotiates a local CoD2x WebSocket subprotocol with the CoD2x client.
It transmits the native identity digest in memory before forwarding game
datagrams. Keep the launcher origin and relay listener on loopback. The relay
uses the one dedicated server supplied with `--server` and `--port`. For a LAN
or internet match, use that server’s address there. Every player runs their
own helper and relay. Public CoD2x 1.4.6.8 gameplay has been verified with
zPAM and server-provided map archives.

### Verify in-game menu navigation

With an isolated Chrome profile listening on a loopback DevTools port, run the following against each provisioned site. Pass `--edition cod2x` for the CoD2x build. The check clicks the retail menu, visits the settings screens, and compares captured game frames when returning to the main menu. Browser exceptions and blank screens fail the run.

```sh
node tools/web/check_menu_navigation.mjs --port 9222 --site http://127.0.0.1:18747/
```

On a site provisioned with a host relay, add `--host-port <udp-port>` to test
starting and disconnecting a server from the in-game menu. Use the relay's
configured UDP port and a fresh browser profile.

### Compare the browser with a native Mac replay

Use the same multiplayer demo and camera configuration for both clients.
The Mac launcher supplies the original shader cache to the game. When running
the Mac game helper directly, verify the installed cache and pass it to the
helper in its environment before recording the DX9 reference.

```sh
export COD2_MAC_SHADER_CACHE="$HOME/Library/Application Support/CoD2 Unbound/shaders"
python3 tools/macos-port/extract_shaders.py --verify /dev/null "$COD2_MAC_SHADER_CACHE"
```

A native log reporting `Using generic shaders` invalidates that run as a DX9
visual reference, even if the renderer initialization reports Direct3D 9.

Run the menu, profile and replay checks together with `tools/web/check_browser.py`.
Stage both editions under a private site root as `stock/` and `cod2x/`, each
with its local test manifest and archives. Stage the same binaries without a
manifest under `stock-picker/` and `cod2x-picker/`. Supply an archive-only
game install to the folder picker.

```sh
python3 tools/web/check_browser.py --root /path/to/private-sites \
  --install /path/to/test-install --browser /path/to/chrome \
  --demo /path/to/vis_toujane.dm_1 --config /path/to/play.cfg \
  --output /path/to/new-receipts --build "$tested_revision"
```

The kit serves only on loopback and uses a fresh browser profile for each
step. The output directory must be new. Each step records pass, fail or skip,
the checker log when run, and the hashes of the game binaries. A nonzero
exit means at least one check failed or could not run. Replay success means
the renderer completed the requested captures. Compare those frames with
their matching native references before drawing a visual parity conclusion.

Start Chrome with remote debugging on loopback using a dedicated test profile.
The capture tool opens a fresh tab, waits for the selected renderer and the
timedemo to finish, and saves each named camera frame as a 1920 × 1080 PNG.
The replay starts offline and needs no player key.

```sh
node tools/web/compare_replay.mjs --site http://127.0.0.1:18747/ --port 9222 \
  --renderer dx9 --demo /path/to/vis_toujane.dm_1 --config /path/to/play.cfg \
  --output /tmp/browser-toujane-dx9
```

Repeat with `--renderer dx7` and a separate output directory. In ImageMagick,
the following reports the full-frame mean absolute RGB error on a 0–255 scale.

```sh
magick native/toujane_gun.tga /tmp/browser-toujane-dx9/toujane_gun.png \
  -compose difference -composite -format '%[fx:255*mean]\n' info:
```

For the upstream Linux CoD2x 1.4.6.8 server, pass its
`iw_CoD2x_01.iwd` to `provision_host.py --cod2x-iwd` when provisioning the
CoD2x launcher. The server extracts this file from its own release. Keep its
original name and bytes so the browser uses the same menus and radar assets
as the server. The renderer selector applies to stock and CoD2x alike.

### Verify browser player settings

Serve the build output on loopback without a hosted game-data manifest. With
Chrome remote debugging enabled, run the following against an installation
containing the multiplayer archives. The check opens a temporary browser
profile, uses the folder input, saves settings through the game's config
writer, reloads the page and applies a video restart. It also checks native
device-pixel resolution, fullscreen entry and exit, and 4:3 presentation in a
widescreen window. Run it against each build with the desired renderer.
For a disk-backed build, launch Chrome with a fresh temporary user-data
directory and pass `--use-test-profile` to exercise persistent OPFS storage
in that profile across both launches.

```sh
node tools/web/check_player_settings.mjs --port 9222 --site http://127.0.0.1:18743/cod2.html \
  --install /path/to/CoD2 --renderer dx9
```
