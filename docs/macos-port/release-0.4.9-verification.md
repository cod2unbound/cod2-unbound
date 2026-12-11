# CoD2 Unbound 0.4.9 verification

Recorded on 11 December 2026 on an Apple silicon Mac running macOS
27.0.1 with the macOS 27.2 SDK. The replacement package uses the release
sources at `be5500dd`. See the [release notes](../../CHANGELOG.md#049---2026-12-11).

Setup asks you to move or copy the game folder to a shorter path when its path is too long for the game.

The first candidate saved a complete CrossOver copy at a 218-byte path.
Launch then failed while looking up `main/localizedstrings/pc_patch_1_1.str`,
which took the full path to 257 bytes, two over the engine’s limit.

## Package

- Apple accepted the app (submission `ec1eeb42-1659-4a34-a9b3-401e65227b35`)
  and the disk image (submission `e75b7fae-05ea-42f0-b62d-e080ab9f5d28`).
  Both were stapled. The app from each archive passed the strict signature,
  Gatekeeper, staple and bundle checks. The launcher, its embedded metadata
  and the game helper report 0.4.9.
- The four clients, two dedicated servers and shader generator were reused
  from the first candidate. Their files match byte for byte in the two packages.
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

- Setup showed all 16 archives for a complete CrossOver copy at 218 bytes
  and displayed the shorter-path message. Continue was disabled. Setup
  saved neither a folder nor a completion marker.
- Setup saved a CrossOver copy at the new 160-byte limit and a Wine copy
  in `~/.wine` at 144 bytes. Both finished Setup and opened the Original 1.3
  menu with original OpenGL shaders. Their CD key fields started empty.
- Launch with an already saved 218-byte folder showed the same message
  and offered Choose Folder… before starting the game.
- In the earlier candidate, with a complete copy only under the Whisky
  container path, Setup stayed at Find your game data and offered no folder.
  The automatic scan skips that container. A manually chosen game folder
  remains the route for protected or custom bottle locations.

The replacement package repeated these routes from the 160-byte folder.

| Edition and renderer | Window title | Home Launch | Servers Join | Shaders |
| --- | --- | --- | --- | --- |
| Original 1.3, Metal | CoD2 Unbound | Game menu | Connected on Toujane | Original Metal, game HLSL compiled in process |
| CoD2x, OpenGL | Call of Duty 2x Multiplayer | Game menu | Connected on Toujane | Original OpenGL, prepared cache |

For each Join, the dedicated server logged the named client entering
its active state. For each Home Launch, the server was on Toujane with
no client connected. Screenshots, shader logs and server receipts were
kept for all four routes. The earlier candidate also exercised Original
1.3 on OpenGL and CoD2x on Metal through Launch and Join.

## Saved folders in the final candidate

The final candidate uses launcher commit `ce0705fa`. Setup and Settings
accept a new game-folder path through 160 UTF-8 bytes. Launch, Join,
hosting and Set Up Again keep using a previously saved folder through
198 bytes. The release is held because loading Toujane after Join failed
at a saved 190-byte path.

- In the notarized, read-only disk image, Home Launch reached the menu at
  198 bytes in Original 1.3 and CoD2x with original OpenGL shaders. At
  199 bytes, Home Launch displayed the shorter-path message and Choose
  Folder… before starting a game process.
- At 190 bytes, Set Up Again offered the saved folder and Continue reached
  the CD key step. Cancel kept the saved folder. Home Launch reached both
  editions’ menus with original OpenGL shaders. During Join, both loopback
  servers accepted the connection and put the client in the primed state.
  Both clients then reported `FS_BuildOSPath: os path length exceeded`
  while loading the collision map. Toujane did not load in either client.
- With no saved folder, Setup refused an automatically found 161-byte
  folder and accepted a 160-byte folder. Launch from the accepted folder
  reached the Original 1.3 menu with original OpenGL shaders.
- The package smoke used a shorter game folder. All four clients reached
  their menus, showed their edition’s window title, loaded Toujane with
  original shaders and quit with code 0. Both dedicated servers answered
  loopback status on Toujane and stopped.
- The private-home launcher flow test exercised a hosted server start
  with a loopback stand-in at 198 bytes and refused a saved 199-byte path.
  The same packaged dedicated binaries answered loopback status at
  198 bytes during earlier checks of both editions.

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
- Launcher flow tests accepted a complete folder at 160 UTF-8 bytes and
  refused one at 161 bytes. They also checked automatic discovery, settings
  persistence after refusal and Launch from an older saved long path.

## Launcher captures

The focused retake from `fed2248e` covered Privacy, its contacts
disclosure, Updates and its three hosted-update states, and the Setup
game-folder step. It produced 22 images at standard size and 22 at
minimum size, in dark and light appearances. Both phases checked 104
shapes with zero findings. The privacy disclosure also passed its
accessibility tree check. These are launcher windows and use no game shaders.

The game-folder path error was captured again from `be5500dd` in dark
and light at 1440 × 900 points and at the 1100 × 760 minimum. The
message and disabled Continue button were visible in all four captures.
The shape audit checked 12 shapes at each size and reported zero findings.

## Limits

The evidence uses local windowed runs. Public server refresh, the live
catalogue and a live in-app update were outside the packaged tests.
Fullscreen, external server links and Finder import were outside this
release check.
