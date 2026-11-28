# opencod2 → native macOS arm64, with CoD2x client compatibility

Shared brief for every agent working on this port. Read it fully before starting.

## Goal

The user's goal, in their words: play the latest CoD2 multiplayer with all the
goodies of CoD2x, natively, at the highest framerate (333) on this Mac mini.

So: a native Apple Silicon (arm64, macOS 27) opencod2 multiplayer client with
**full CoD2x 1.4 client feature parity** (everything in `cod2x-compat.md`
except the auto-updater), holding a stable **`com_maxfps 333`** with true raw
mouse input. Note that CoD2x competitive servers (`g_competitive`) cap clients
at 125–250, so 333 applies where the server allows it. Changes should be clean
enough to offer back to opencod2 upstream.

A parallel "play now" track (WS8) runs the real Windows CoD2 + CoD2x under
Wine on this Mac. It is the performance and behaviour baseline the native client
has to beat.

## Phase 2 — Mac-first (decided 2026-10-04)

CoD2 Unbound 0.1.0 is public (`github.com/cod2unbound/cod2-unbound`). The user's
direction for the next phase, in their words: "Mac first 100x including proper
metal and all the latest standards and improve launcher and design", plus
"running dedicated servers on macOS hardware". They explicitly declined using
their Mac mini as a GitHub runner. Decisions:

- **Renderer: native Metal.** Implement a Metal backend behind the existing
  D3D9 shim object contracts in `src/Mac/DirectX_9` (device, swap chain,
  surfaces, textures, buffers, declarations, shaders, fences), so the 277
  engine call sites stay unchanged. Use **Metal 4 on macOS 26+**; keep the
  OpenGL path as the classic fallback on macOS 13–25 and as the visual parity
  reference. Select with a dvar (`r_renderer gl|metal`), default Metal where
  supported.
- **Shaders:** translate the original ARB vertex/fragment programs (the
  834-file cache the app extracts from the player's own Mac binary) to MSL
  locally on first run, like extraction. Translations of original shaders are
  derived content: never commit or bundle them. Cache compiled pipelines
  (binary archives / Metal 4 pipeline datasets) so no shader compiles during
  play.
- **Presentation and pacing:** `CAMetalLayer` + `CAMetalDisplayLink`, a 3 ms
  client frame loop that never blocks on the compositor, low-latency present,
  native fullscreen Spaces so Game Mode can engage, optional EDR/HDR output,
  ProMotion/VRR awareness.
- **Modern options, always with a faithful classic mode and respecting server
  policy:** render scale with MetalFX upscaling, supersampling/MSAA,
  anisotropic filtering, correct widescreen FOV and HUD scaling for 4K–6K. No
  frame interpolation in competitive play (it adds latency).
- **Launcher and design:** a native SwiftUI front end in the app bundle:
  onboarding (game data, CD key, shaders), server browser (master servers for
  protocols 118/120, direct connect, favorites, ping), settings (display,
  graphics, input, audio, fps cap), demos/screenshots and updates. Current
  macOS design language (Liquid Glass on macOS 26+, graceful on 13+), original
  artwork only.
- **Dedicated servers on Mac hardware:** a native headless arm64
  `cod2_macos_ded`, runnable as a launchd service on any Apple silicon Mac,
  then a server manager UI. Fuzz and harden network/file parsing before
  recommending internet exposure. CoD2x server-side features come later.
- **Infrastructure:** no self-hosted runner. The local merge gate stays the
  authority; add GL-versus-Metal golden-image parity tests.

## Machine

Mac mini, Apple M6 (12 cores), 24 GB, macOS 27.0.1, Xcode 27 / Apple clang 21,
CMake, SDL3 with `sdl2-config` (sdl2-compat) from Homebrew. Rosetta 2 is
installed (2026-10-03, for the WS8 Wine baseline only). Docker, QEMU and Ninja were absent in the October 3 inventory. The arm64 Mac needs an emulator or compatible guest environment to execute 32-bit x86 programs.

## Facts established on 2026-10-03

- **opencod2** (upstream `opencod2/opencod2`, base commit `410342a`) is a
  source-level reconstruction of the CoD2 MP 1.3 engine, rebuilt from the
  Aspyr/i5works Mac binary (it carries the Mac platform layer in `src/Mac` and
  the Mac D3D9-on-OpenGL renderer in `src/Mac/DirectX_9`). It builds and boots
  as a 32-bit (ILP32) program on Linux, Windows (MinGW/MSVC) and WebAssembly.
  It is work in progress and still crashes on its own platforms.
- At the upstream baseline the LP64 path was compile-only. This port now
  builds native clients and dedicated servers with `COD2_X64=ON`; see
  [CONTRIBUTING.md](../../CONTRIBUTING.md) for current targets and commands.
- **Data blobs** still encode the 32-bit layout: `src/blobs/data.S` (3,068
  `.long <symbol>` pointer relocations), `src/blobs/data.c` (byte arrays that
  embed raw addresses, e.g. `___progname`), `literals.S`, `import_pointers.*`,
  plus generated `build/native_gen/data32.c` and `literals32.c`.
- **arm64 compile probe** (`clang -arch arm64 -fsyntax-only -DCOD2_X64=1`):
  2,678 errors, almost all from `src/headers/cod2_defs.h` redefining Darwin SDK
  types (`_opaque_pthread_*`, `__darwin_*`, `rlimit`, `rlim_t` — they came from
  the Mac binary's STABS) and from x86-only `regparm`. Guarding those dropped it
  to 413, led by 300 × "field has incomplete type". The real LP64 problems sit
  underneath and have not been inventoried yet.
- **OpenGL on the M6**: the legacy 2.1 profile ("2.1 Metal - 91.7") supports
  every extension the renderer uses — `ARB_vertex_program`,
  `ARB_fragment_program`, `APPLE_fence`, `APPLE_vertex_array_object`,
  `EXT_texture_compression_s3tc`, `EXT_blend_func_separate`,
  `EXT_framebuffer_object`, `ARB_multitexture`, `ARB_texture_env_combine` —
  except `APPLE_vertex_array_range` (one call, `glVertexArrayParameteriAPPLE`;
  stub it).
- **Float semantics**: the Mac i386 original used SSE scalar math (the Darwin
  i386 default), not x87. arm64 IEEE single/double matches that as long as FP
  contraction is off. Build with `-ffp-contract=off`; never assume x87 extended
  precision.
- **Inline x86 asm**: about 32 sites in the engine (`src/PC/script/scr_compiler.c`,
  `scr_vm.c` incl. `rdtsc`, `src/PC/universal/com_sndalias_load_obj.c`, label
  emitters in `sv_client_mp.c`, `sv_main_mp.c`, `g_main_mp.c`).

## Status (2026-10-03, afternoon)

`port/main` builds a native arm64 `cod2_macos` that reaches the main menu,
loads Toujane in a local listen server, and supports moving, firing,
reloading and aiming (WS11). Merged so far: WS1–WS6, WS8 (Wine baseline:
22–25 fps at best, so native is the only route to 333), WS9, WS11, WS12.
`tools/abi/check.sh` must stay at 0 mismatches. The user's CoD2 CD key is
stored locally in `~/.cod2/preferences` (`codkey=`); never print or commit it.

Open problems (see `reports/WS11-bringup.md`): listen-server shutdown hangs in
script cleanup (`VM_TrimStack -> Scr_KillThread -> MakeVariableExternal`),
FX emitters reject their `flags` key, white sky and imperfect lighting from the
generic ARB shader fallbacks, repeated HUD speaker icons, frame rate not yet
measured, online play not yet tried.

## Game data (local, never commit)

The user's licensed Steam copy (Windows depots 2631–2634, downloaded 2026-10-03)
is at `~/Games/CoD2`. Use `+set fs_basepath ~/Games/CoD2` (expanded); `main/`
holds `iw_00`–`iw_15.iwd` and `localized_english_iw00`–`iw11.iwd`. Treat it as
read-only: point `fs_homepath` somewhere else for configs and logs.

## Reference material (read-only) — `~/Projects/cod2-native-refs/`

- `CoD2x/` — the CoD2x patch source (v1.4.6.8). `src/shared` is server/client
  shared code and shows exactly what a CoD2x 1.4 server expects; `src/mss32` is
  the Windows client hook. Servers reject clients without a 32-char HWID2.
  CoD2x clients connect to 1.3 (protocol 118) and 1.4 (protocol 120) servers.
  `src/other/Call_of_Duty_2_Multiplayer_MAC_1.3.c` is a symbolized decompile.
- `macbin/cod2mp_mac_1.3_i386` — the Mac MP 1.3 binary, i386 slice, with full
  STABS debug info (≈397k stab entries, 465 source files, 6,511 functions,
  global variable types). Inspect with `nm -a`, `otool`, `llvm-objdump`.
- `CoD2rev_Server/` — callofduty2x fork of voron00's reversed dedicated server
  (shallow, May x64 work + CoD2x protocol; lacks voron00's September LP64 fixes).
  Prefer the full upstream clone in `research-clones/CoD2rev_Server-voron00`
  (AGPL-3.0, Linux 1.0/protocol 115, 64-bit by default since 30 Sep 2026; its
  LP64 approach: pointer-width script values, 32-bit bytecode offsets,
  `offsetof`/`ptrdiff_t` field tables). Its `-mfpmath=387` (added 3 Oct) is for
  x87 Linux parity and does not apply to us: the Mac original is SSE.
- `research-clones/cod2engine` — nawaftahir's byte-identical rebuild of the
  Linux dedicated server 1.0/1.2c/1.3 (server, game, bgame, script, qcommon,
  xanim, EffectsCore; the published archives also include Windows MP client targets), names from the Mac 1.3 STABS. Its
  1.3 target is the same `cod2_lnxded` CoD2x ships. **Use it as the reference
  for server/game/script behaviour**: compare, then settle disagreements against
  the corresponding retail disassembly. For reuse of the published author's work
  and for third-party provenance, see [CREDITS.md](../../CREDITS.md).
- `research-clones/KisakCOD` — SwagSoftware's fully buildable, readable
  reimplementation of **Call of Duty 4** (GPL-3.0, Windows/MSVC, active). CoD4's
  IW3 engine descends directly from CoD2's, so its renderer (`gfx_d3d/r_shade.cpp`
  code constants, `r_sky.cpp`, `r_light.cpp`, `r_model_lighting.cpp`) and script
  VM (`script/scr_variable.cpp`, `scr_vm.cpp`) explain how the equivalent CoD2
  systems are meant to work. It's a different game and version, so use it to
  understand intent, verify against the Mac 1.3 binary, and never paste code
  (GPL-3.0).
- `research/` — in-depth reports on related projects
  (`engine-server-reconstructions.md`, `mac-client-reconstructions.md`,
  `tools-ecosystem.md`).
- `xtnded-cod2/` — an older reconstruction from the Mac STABS; useful for types.

## Known upstream opencod2 issues (verified against the Mac 1.3 disassembly)

From `research/engine-server-reconstructions.md`; cod2engine matches the Mac
binary in each case.

- `SV_SendClientSnapshot` never sends download data to active clients (Mac
  0x1964eb does).
- The overflow-recovery size check uses `+5` where the original uses strlen+6.
- The switch compiler has an extra `value != 0` test, so it accepts two
  `default:` labels that stock 1.3 rejects.
- Debug instrumentation in hot paths: `G_RunFrame` prints five `[ckpt]` lines
  and calls `getenv` twice per server frame; the script VM runs a debug check on
  every opcode; `BG_EvaluateTrajectory` hides bad trajectory types. Together they
  mask an unresolved corruption of entity 439. Gate this before any 250 fps or
  parity measurement.
- Seven places hand-declare `qsort`/`memcpy`/`memset`/`malloc` with 32-bit size
  parameters; use the system headers on LP64.
- Good news: all six network field tables and the Huffman table match 1.3.

From `research/mac-client-reconstructions.md`:

- **opencod2 was reconstructed from the Mac MP 1.0 binary** ("CoD2 MP 1.0
  build crc6_v1 MacOSXS-i386 Apr 18 2006", 19,086,892 bytes, SHA-256
  `eaf7fbc3…dc38`, `__cstring` at 0x002157b8, `__data` at 0x00308000,
  protocol 115), with 1.3 behaviour added by hand. 1,804 of 1,824 `str_`
  literals and 3,006 of 3,068 `data.S` relocations match it. Our 1.3 binaries
  don't match its addresses, but constants are identical across builds, so the
  Steam 1.3 binary recovers almost every false-relocation value; only genuine
  pointers move. We do not have a licensed 1.0 binary (it shipped on the 2006
  Aspyr retail DVD; Steam is 1.3 only). Don't fetch it from third-party git
  history without the user's decision.
- **Receive buffer**: `src/Mac/Main/mac_main.c` still calls
  `MSG_Init(&netmsg, sys_packetReceived, 0x4000)` (1.0); the 1.3 Mac binary
  uses 0x20000. Gamestates over 16 KB from 1.3/CoD2x servers will likely be
  dropped. Other 1.0-sized storage (`svs`, `sys_packetReceived`,
  `g_largeLocalBuf`, `cls`, `ucmds`) needs the same check against 1.3.
- `cl_keys_mp.c`: 20 non-ASCII key names were garbled during extraction.
  `cg_shock_dvar_names` has an inserted entry that no 1.3 binary contains.

## Ecosystem facts that affect testing (from `research/tools-ecosystem.md`)

- **Test server binary**: the `cod2_lnxded` in the CoD2x 1.4.6.8 Linux zip is
  official 1.3 (`pc_1.3_1_1 Jun 23 2006`, needs `libstdc++.so.5`), byte-identical
  to zk_libcod's and the bgauduch Docker copy, and the file cod2engine rebuilds.
  Also run it without `LD_PRELOAD` as a stock-1.3 control. Don't use Killtube's
  patched variants under libCoD2x.
- **CoD2x behaviour beyond `cod2x-compat.md`**:
  - Clients and servers extract `iw_CoD2x_01.iwd` and treat it as a stock IWD,
    which may matter on pure servers. The file comes from the user's own CoD2x
    download; never commit it.
  - Since 1.4.6.4, `fs_game` restricts file loading to that folder.
  - Rate limiting on getinfo, getstatus and getchallenge.
  - `sv_master3` is free for a local test master.
  - Protocol 119 is the Game Pass 1.3 client: never advertise it.
- **Asset formats**: the engine's on-disk BSP structs keep their sizes on arm64
  (25 structs plus the 320-byte header, checked). All 54 stock maps pass a
  lump-size audit. No community parser decodes wavelet IWIs (formats 6 and 7,
  25 stock images, some on the menu path), so validate that decoder by i386
  vs arm64 comparison. Check `Material_Marshal32To64` against all 3,535 binary
  materials.
- **Cross-references**: CoD2x `src/mss32/symbols_*.h` maps 1,242 Windows exe
  functions (531 named as in opencod2) and 305 renderer DLL functions. The
  renderer DLL is identical to the user's Steam copy.

## Working with this plan

This plan records the original Mac port workstreams. Use the current
[contributor guide](../../CONTRIBUTING.md) for platform guards, local
verification and handling licensed data. Keep comparable benchmark conditions
and record the active display mode, screen lock state and competing workloads.

## Workstreams

| ID | Branch | Wave | Scope |
|----|--------|------|-------|
| WS1 | `port/macos-build` | 1 | Whole source set compiles for `arm64-apple-macos` with `COD2_X64=ON`; CMake macOS target; header hygiene; inline x86 asm gated with portable C; LP64 warning inventory by subsystem. |
| WS2 | `port/datagen` | 1 | Generator that turns the data blobs into typed, architecture-neutral C using the Mac binary's STABS, with an i386 round-trip test. |
| WS4 | `port/cod2x` | 1 | CoD2x client compatibility in source, behind a feature gate. |
| WS5 | `port/verify` | 1 | Verification harness: x86 reference CI, smoke and parity tests, Mac benchmark scripts. |
| WS3 | `port/platform` | 2 | macOS platform layer: SDL window and GL 2.1 legacy context, raw mouse, audio, UDP, paths. |
| WS6 | `port/lp64-*` | 2 | LP64 runtime fixes, fanned out by subsystem, driven by the WS1 inventory and WS2 output. |

The orchestrator merges finished branches into `port/main`, resolves conflicts
and runs the integrated build.

## Definition of done (whole project)

1. `cod2_macos` (arm64) launches from a CoD2 install on this Mac, reaches the
   menu and loads a map.
2. It connects to a stock 1.3 server and to a CoD2x 1.4 server and plays a full
   round without desync or crashes.
3. It holds `com_maxfps 333` with a stable frame time on the M6 (timedemo plus
   live play), and beats the WS8 Wine baseline.
4. Raw mouse input bypasses macOS pointer acceleration.
5. With `COD2_X64=OFF` the 32-bit Linux and Windows builds still build unchanged.
