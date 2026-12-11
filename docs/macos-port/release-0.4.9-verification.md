# CoD2 Unbound 0.4.9 verification

Recorded on 11 December 2026 on an Apple silicon Mac running macOS
27.0.1 with the macOS 27.2 SDK. The package uses the release sources at
`cea0d93a`. See the [release notes](../../CHANGELOG.md#049---2026-12-11).

The candidate is held. Setup offered and saved a complete CrossOver
copy in a 218-byte game-folder path, and the launcher verified the
original shader cache. Launch then failed with
`FS_BuildOSPath: os path length exceeded`. The engine counts each
full game file path against a 255-byte limit. The failure reproduced
with all 16 numbered archives and all 12 English localization archives.

## Package

- Apple accepted the app (submission `bc0514aa-0c90-4b34-9b76-628a714fb61f`)
  and the disk image (submission `180987c2-203d-4e9b-a163-3e65e93cd166`).
  Both were stapled. The app from each archive passed the strict signature,
  Gatekeeper, staple and bundle checks. The launcher, its embedded metadata
  and the game helper report 0.4.9.
- Both archives match `SHA256SUMS`. The app before stapling had 41
  components, the ZIP had 42 and the disk image had 47, with zero
  unexpected or missing components. The final content check passed for 89
  files.
- Both dedicated servers from the read-only disk image answered a status
  request on loopback with Toujane loaded, then stopped.
- The package's shader generator built a private OpenGL cache from owned
  game archives and verified 834 shader and constant files with SHA-256.
  The four packaged client smoke checks opened a menu, showed the expected
  title, loaded Toujane with original shaders and quit with code 0.

## Packaged app

The app ran from the notarized, read-only disk image. Each run used a
private home. Launch and Join used loopback servers on Toujane. Setup
runtimes used copy-on-write clones of the owned game archives.

- Setup offered a CrossOver copy in a standard bottle path and a Wine
  copy in `~/.wine` in separate private homes. Both finished Setup and
  opened the menu with original OpenGL shaders at the shorter tested
  folder lengths of 192 and 144 bytes, respectively. Their CD key fields
  started empty. Setup offered no profiles from either bottle.
- With a complete copy only under the Whisky container path, Setup stayed
  at Find your game data and offered no folder. The automatic scan skips
  that container. A manually chosen game folder remains the route for
  protected or custom bottle locations.

| Edition and renderer | Window title | Home Launch | Servers Join | Shaders |
| --- | --- | --- | --- | --- |
| Original 1.3, OpenGL | CoD2 Unbound | Game menu | Connected on Toujane | Original OpenGL, prepared cache |
| Original 1.3, Metal | CoD2 Unbound | Game menu | Connected on Toujane | Original Metal, game HLSL compiled in process |
| CoD2x, OpenGL | Call of Duty 2x Multiplayer | Game menu | Connected on Toujane | Original OpenGL, prepared cache |
| CoD2x, Metal | Call of Duty 2x Multiplayer | Game menu | Connected on Toujane | Original Metal, game HLSL compiled in process |

For each Join, the dedicated server logged the named client entering
its active state. For each Home Launch, the server was on Toujane with
no client connected. Screenshots, shader logs and server receipts were
kept for all eight checks. The engine logs recorded original shaders
for each completed start.

## Debug harness

- **Player Setups fallback.** With the primary fixture endpoint
  unavailable, the launcher fetcher retrieved a signed index and signature
  from the loopback stand-in for cod2unbound.com and loaded the entry.
  It accepted signed mirrored popularity data and refused tampered files
  and older revisions. The shipping host and pinned key are fixed in the
  packaged app.
- **Update while hosting.** A loopback release feed offered an update
  while a dedicated server reported players. The launcher named the server
  and explained the disconnect. Cancel kept the server running.
  Confirmation released the port before the first asset request. One
  empty server and two empty servers both showed “Nobody is playing right
  now.” The packaged app uses its production feed and the read-only
  image cannot replace its own app.
- **Refresh order.** With 24 controlled loopback addresses, half silent,
  the launcher asked addresses that had replied before the silent group
  on the next public refresh. Both passes sent 48 queries. The harness
  also covered cancelled refreshes, a persisted report of silent addresses,
  deduplication and recovery when an address started answering. The
  packaged public refresh uses live master servers.
- The launcher core tests passed, including the bundled 0.4.9 release
  news. Eleven game-window helper tests and eleven capture-runner tests
  passed. The settings catalogue matched both engines, with 673 settings
  in Original 1.3 and 851 in CoD2x. Fresh plain and CoD2x source exports
  each passed a zero-drift check.

## Launcher captures

The focused retake from `fed2248e` covered Privacy, its contacts
disclosure, Updates and its three hosted-update states, and the Setup
game-folder step. It produced 22 images at standard size and 22 at
minimum size, in dark and light appearances. Both phases checked 104
shapes with zero findings. The privacy disclosure also passed its
accessibility tree check. These are launcher windows and use no game shaders.

## Limits

The evidence uses local windowed runs. Public server refresh, the live
catalogue and a live in-app update were outside the packaged tests.
Fullscreen, external server links and Finder import were outside this
release check. The long-path launch failure remains open.
