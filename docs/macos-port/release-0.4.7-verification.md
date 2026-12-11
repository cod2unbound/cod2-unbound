# CoD2 Unbound 0.4.7 verification

Recorded on 10 December 2026 on an Apple M6 Mac mini running macOS 27.0.1
with the macOS 27.2 SDK. The first candidate used source `10aaa4a7`.
The release notes describe the Original 1.3 Join fix, the shader choice
and the Windows declaration changes. [0.4.7 release notes](../../CHANGELOG.md#047---2026-12-10)

## First candidate

- Both editions opened from the packaged launcher with prepared OpenGL
  shaders. CoD2x reached a local map through a cold or warm server link on
  OpenGL, and a warm link on Metal. Original 1.3 stayed at its menu on a
  cold or warm OpenGL link and on a cold Metal link. The local server saw
  no Original 1.3 client. The kept 0.4.6 build reproduced the two OpenGL
  link failures.
- Deliberate approximate OpenGL runs showed the title suffix in both
  editions and the generic-shader line in their logs. CoD2x joined with
  approximate OpenGL on cold and warm links, opened a demo, and ran in
  fullscreen. The approximate-mode Metal selection still compiled the
  original game shaders in process. A separate setup run reached the
  two-button alert before any game window.
- Opening the game helper by itself brought up an error window in 0.4.6.
  The first 0.4.7 helper stopped before rendering and printed the
  shader-choice message, with no window. The packaged lifecycle and cold
  URL fixtures passed. The real-engine hand-off timed out at its
  frontmost-game check.
- The release smoke check reached Toujane in both editions with the
  prepared OpenGL shader cache.

### Headless and package checks

- **The startup guard in a command-line fixture.** A fixture linked to the
  release startup objects returned 78 and printed the shader-choice message
  for a bare OpenGL start in both editions. It returned 0 for a named cache,
  explicit approximate choice and `+set dedicated 1` or `2`. Both Metal
  startup objects returned 0 without a shader choice. The renderer option
  fixture also passed with AddressSanitizer and UndefinedBehaviorSanitizer.
  These fixtures stop after argument handling and draw nothing.
- **The two dedicated binaries.** Both binaries from the staged signed app
  answered on loopback with Toujane loaded in dedicated modes 1 and 2. Mode 2
  used loopback addresses for all master slots and quit with exit 0. These
  binaries have no renderer.
- **A local match and command replay.** Headless CoD2x loaded two test players
  on Toujane, completed the deathmatch, answered on Carentan and quit with
  exit 0. A two-player command recording from the 0.4.7 Original 1.3
  dedicated build replayed against the kept 0.4.6 dedicated binary. All 600
  simulation steps, player fields and the final entity dump matched byte for
  byte. These runs had no renderer.
- **The input checks with sanitizers.** The Original 1.3 release build passed
  all eleven hardening fixtures and loaded all 54 stock maps.
- **Shader setup and test tools.** The 81 tools tests and 11 game-window helper
  tests passed. The app's own setup code and packaged generator prepared the
  original shader cache from licensed game data in an isolated home. The two
  Metal tools passed: 417 programs translated, and the provider loaded all
  417 runtime libraries and hit its pipeline archive in a fresh process.
  These were offscreen tests. The optional private Toujane state capture was
  absent, so the state test used its synthetic fixtures.
- **The launcher and catalogue.** The launcher core tests passed, including
  the 0.4.7 Home news check and the update fixtures. The catalogue matched
  673 Original 1.3 settings and 851 CoD2x settings with zero differences.
- **Engine machine code.** The two dedicated binaries' instruction sections
  matched 0.4.6 byte for byte. With the new build flags held fixed, the
  comparison of 32 affected client objects found changes in the Objective-C
  startup and setup object, the legacy shader compiler's diagnostic and the
  OpenGL window-creation object. The Windows declaration changes produced
  no Mac object differences. Metal retains the common setup and legacy
  diagnostic changes, with the startup refusal and title mark compiled out.
  Linked client disassembly also reflects relocated instructions, stubs and
  build layout.
- **The package.** Apple accepted the signed app and disk image submissions
  (`71269164-2ba6-48b1-9518-54bc2c10048e` and
  `beca3501-d8a6-428c-a5ef-ede07902ef41`). Both tickets validated. The apps
  from the disk image and update ZIP passed deep signature verification,
  Gatekeeper assessment and the bundle audit, and report version 0.4.7.
  Checksums matched. The app, update ZIP and disk image held 41, 42 and 47
  components respectively, with zero unexpected and zero missing in each.

## What was reviewed in code

- Home Launch, Join, a confirmed cold link, hosting's joining client and a
  Finder demo all reach the same direct Swift `Process` launch of the
  nested game. The launcher names the cache for prepared OpenGL or omits
  it in approximate mode. The game recognizes its app's launcher as the
  parent. An existing game receives a warm join through an Apple event.
  Opening a config goes to import review. The updater's shell helper opens
  the replacement launcher after the old one exits.
- Both packaged versions configure the nested game helper with automatic
  setup disabled and no game-directory setting. On its own, the helper
  would fall back to the process working directory to find required game
  files. In 0.4.7 a direct OpenGL start with no shader choice stops during
  argument processing, before the game reaches that fallback.
- The interactive shader question still has the same two choices, **Choose
  Mac Game Folder** and **Use Approximate Shaders**, and runs before the
  guard in automatic setup. The current build records the approximate
  choice for the engine when setup cannot prepare the original shaders.
- Mod and renderer restarts run inside the multiplayer process. On the Mac,
  `Sys_StartProcess` is implemented for handoff to a separate installed game
  app. The multiplayer code calls it from the single-player menu command.
  The CoD2x in-game update prompt opens the release page.
- The OpenGL title change runs at window creation and leaves the fullscreen
  mode selection and shader compilation call in place. The packaged Metal
  targets compile out the refusal and the title mark.
- In 0.3.0 through the first 0.4.7 candidate, the launcher sent joins for
  both editions as Apple events. Original 1.3 had no game handler for that
  event. The pre-release launcher previously passed a cold Original 1.3
  Join to the game on the command line.

## Final game binaries

The window checks used the signed Join candidate built from `5b2232bf`.
Each successful join below put the named player into active play on
Toujane. The dedicated server logged the transition to `CS_ACTIVE`, and
the client logged the map load and `CL_InitCGame`. Each run used a private
home and a loopback server with two bots.

| Edition and renderer | Results |
| --- | --- |
| Original 1.3, OpenGL with the prepared cache | Home Join with the game closed and at its menu, a confirmed cold `cod2://` link, a passworded join and an unattended warm link all reached Toujane. The warm interactive link opened a disabled confirmation. Seventeen rejected links and the legacy CoD2x syntax left the game at its menu. All eight cases passed the evidence check after a targeted rerun of the legacy syntax case. |
| CoD2x, OpenGL with the prepared cache | Home Join with the game closed and at its menu, a confirmed cold `cod2://` link, a passworded join, an unattended warm link and the legacy CoD2x syntax all reached Toujane. The warm interactive link opened a disabled confirmation. |
| Original 1.3 and CoD2x, Metal with original shaders compiled in process | In each edition, Home Join with the game closed and at its menu, a confirmed cold `cod2://` link and a passworded join reached Toujane. The logs identified the Metal backend and contained no approximate-shader diagnostic. |

- **Warm interactive link.** Both editions showed Connect to Address with
  Join unavailable while the game was running. The sheet's button and
  action both require `model.canNavigate`, which is false while a game is
  running. Issue 839 tracks the launcher change. Home Join still works.
  The Servers row action also calls the shared join path, but it was
  reviewed in code only. Navigation to Servers is disabled during play.
- **Standalone helper.** The photographed alert read “Open CoD2 Unbound
  to play” and “This is the game program that CoD2 Unbound starts. It
  cannot start by itself.” It had one OK button. The shader guard logged
  its refusal before renderer initialization, and the test ended the
  helper. The bare Original 1.3 binary on a terminal and the helper in
  noninteractive mode printed the refusal and returned 78.
- **Packaged launcher tests.** Lifecycle and cold URL passed. The first
  real-engine hand-off received an Original 1.3 connection request on
  loopback and saw the game become frontmost, then timed out waiting for
  the cursor record. The Original 1.3 test executable still carried its
  hardened release signature. After signing that executable ad hoc in
  the test copy, one complete `real_app.sh` cycle passed all eight real
  routes. Each edition passed cold and unattended warm URL delivery,
  Play, and the Launch menu action, with the original OpenGL cache,
  correct cursor capture and return to the launcher. Cold and warm URL
  cases each sent a real connection request on loopback.
- **Headless checks.** The launcher core tests, 81 tools tests, 11
  game-window tests, 11 hardening fixtures and all 54 map loads passed.
  The native URL parser and queue tests passed with sanitizers. Both
  editions finished a two-bot match and rotated to Carentan. A 600-step
  Original 1.3 replay against 0.4.6 matched the state hashes, players and
  entities byte for byte.
- **Source export and build boundaries.** The 1,507-file plain export
  matched the export before the Join change with zero differences.
  `cod2x_url.c` and its header are excluded. The 1,627-file CoD2x export
  passed its drift check. The archived catalogue matched 673 Original
  1.3 and 851 CoD2x settings, and all 34 catalogue tests passed. Both
  packaged Original 1.3 clients contain the launcher URL parser. Neither
  dedicated binary has the parser or command builder symbols. Build-file
  review confirmed the Original 1.3 source is enabled only in the Mac app
  block and adds no source to Linux, MinGW or MSVC builds.

## Final package

The launcher was rebuilt from `5d200f32` for the corrected What's New
text. Its core tests passed, and the new summary and version 0.4.7 are
embedded in the launcher. The final package's nested game bundle is
byte-for-byte identical to the signed stage used for the live checks.

Apple accepted the app and disk image submissions
(`9d223656-2b6c-4c91-b040-815c534de47a` and
`f9701e25-c69a-4d20-92f8-84bf8b38f664`). Both tickets validated. The
apps extracted from the update ZIP and mounted disk image passed strict
deep signature verification, Gatekeeper and the launcher bundle audit.
The ZIP contains the stapled app.

| Artifact | Found | Unexpected | Missing |
| --- | ---: | ---: | ---: |
| App before stapling | 41 | 0 | 0 |
| Update ZIP | 42 | 0 | 0 |
| Disk image | 47 | 0 | 0 |

The release-content gate passed on the 89 files in the ZIP and disk
image. Both artifacts matched `SHA256SUMS` before and after the
package was moved into the release distribution directory.

## Second check of the final package

A second, independent pass ran against the notarized disk image
after packaging, on the same Mac, with original shaders unless named:

| Check | Result |
| --- | --- |
| Original 1.3, OpenGL, Join on Home, game closed and game at its menu | The server logged the client both times and the client reached the map. |
| CoD2x, the same two joins | Both reached the map. |
| Original 1.3, Metal, Join with the game closed | Reached the map. |
| A server link with the game closed, Original 1.3 | Connect to Address opened with the address filled in; Join started the game and it reached the map. |
| Three hostile links to a running Original 1.3 game, through the launcher | Turned away by the launcher; the game stayed up, connected nowhere and ran nothing. The engine's own refusal was not exercised in this pass. |
| Approximate mode, Original 1.3, game closed and open | Both reached the map, with the title marked. |
| The game helper opened by itself | The "Open CoD2 Unbound to play" alert appeared. A bare engine start in a terminal printed the refusal and exited 78 with no alert. |
| Servers page while a game runs | Not available: the launcher returns to Home and turns Servers off while a game runs, so only Join on Home hands a server to a running game. The notes were corrected to say so. |

## Limits

The final window checks used the launcher from before the release-copy
edit. The first candidate supplied the deliberate approximate-shader,
setup question, fullscreen, demo and release smoke checks listed above.
The interactive shader question was left unanswered. The launcher
capture suite, a visual replay comparison, config import, updater
relaunch, a live update download and public multiplayer were outside
the verification run.
