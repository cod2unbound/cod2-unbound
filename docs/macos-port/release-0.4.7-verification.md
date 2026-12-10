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

## Limits

The launcher capture suite, public multiplayer and a live update download
were outside this verification run. The interactive shader question was
observed with both choices visible and left unanswered. The first
candidate's checks did not cover config import or updater relaunch.

## Join candidate

The revised app was built from `5b2232bf` and signed. Its app audit found 41
components, zero unexpected and zero missing. The first candidate remains
the only notarized package.

- **Original 1.3 on OpenGL.** Home Join with the game closed, Home Join
  with the game at its menu, a cold `cod2://` link and a passworded join
  reached Toujane. The local servers logged the test player and each
  client logged map load and game initialization. The app verified the
  original shader cache in each run. A handoff through the launcher's
  unattended warm-link path reached Toujane with the same cache.
- **Warm `cod2://` blocker.** The interactive link reached Connect to an
  Address. Its Join button was disabled while the game was running. The
  confirmation and its action both require the launcher to be navigable,
  which excludes a running game. Completing that route requires a
  launcher change. The release was held at the signed app stage.
- **Invalid inputs.** The native parser and queue checks passed with
  sanitizers. The live Original 1.3 game stayed at its menu after the 17
  existing rejected-link fixtures and the legacy CoD2x syntax case. Its
  session log redacted 17 and one post-menu lines respectively, and the
  server received no client.
- **Terminal and unattended helper.** The bare Original 1.3 binary on a
  terminal and the packaged helper in noninteractive mode each printed the
  shader refusal and returned status 78 before graphics initialization.
- **Headless checks.** The launcher core tests, 81 tools tests, 11
  game-window tests, 11 hardening fixtures and all 54 map loads passed.
  Both editions finished a two-bot match and rotated to Carentan. A
  600-step Original 1.3 replay against 0.4.6 matched the state hashes,
  players and entities byte for byte. The plain source export passed
  its neutrality and drift checks. The archived catalogue matched 673
  Original 1.3 settings and 851 CoD2x settings.

The final Metal client checks, the final CoD2x Join matrix, the standalone
alert capture and the updated real-app suite were pending when the release
was held. The first candidate's CoD2x and Metal results apply to that
candidate.
