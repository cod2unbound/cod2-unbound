# CoD2 Unbound 0.4.7 verification

Recorded on 10 December 2026 on an Apple M6 Mac mini running macOS 27.0.1
with the macOS 27.2 SDK. The package source is `10aaa4a7`. The
[release notes](../../CHANGELOG.md#047---2026-12-10) describe the shader
choice and the Windows declaration changes.

## What was run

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
- The Original 1.3 engine's Apple-event registration function returns
  immediately in both builds. The launcher uses that event for Join. This
  makes Original 1.3 Join a priority for the supervised live check.

## What was not run

- **Display checks on the work Mac.** The owner was using the display. Home
  Launch and Join for each edition, renderer and shader setting, Hosting's
  client, cold and warm URL handoffs, the Finder demo and config workflows,
  update relaunch, and standalone Finder starts in 0.4.6 and 0.4.7 are still
  owed as interactive checks. The setup question, approximate fullscreen
  comparison and Metal play with the bundled library are also owed.
- **The real-app and capture suites.** The three tests in
  `tests/launcher/real_app.sh` require display access. The launcher capture
  suite was outside this release's scope. The four graphics clients in
  `tests/packaging/release_smoke.py`, a client match and the visual demo
  replay comparison also require the display.
- **Public multiplayer and the live update download.** This run used
  local data, loopback and private homes. The 0.4.6 verification records
  the broader two-edition coverage of the match, sanitizers and visual
  comparisons. That record is evidence for 0.4.6.
