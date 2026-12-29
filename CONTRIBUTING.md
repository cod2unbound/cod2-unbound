# Contributing to CoD2 Unbound

Start with the [player README](README.md), [roadmap](docs/ROADMAP.md) and
[development log](docs/macos-port/README.md). Report a reproducible problem or
propose a focused change. Follow the [Code of Conduct](CODE_OF_CONDUCT.md).
Report vulnerabilities privately as described in [SECURITY.md](SECURITY.md).

## Preserve the original build

With **`COD2_X64=OFF`, preserve the i386 build** at `410342a`.
The [intended differences](docs/macos-port/intended-differences.md) record
what may differ. The include-free source check and Linux multilib object
comparison check different parts of this contract. Do not alter original
data blobs, legacy flags or shared layouts to make arm64 compile.

- Put code that exists because of a platform behind its value-tested guard.
  Use `#if COD2_X64` for native pointer-width or layout changes,
  `#if COD2_APPLE_SDK` for SDK-dependent code, `#if COD2_MAC_D3D9` for the
  Metal renderer, and the appropriate value-tested Windows guard for
  Windows-specific code. Use `#if` or `#if !` to test numeric switches.
  `COD2_APPLE_SDK` is always defined as 0 or 1. CMake still omits
  `COD2_X64` when disabled because existing code tests for its presence.
- `COD2_APPLE_SDK` selects SDK-backed declarations for native Apple and Linux
  builds with `COD2_X64`, and for native Windows. Legacy builds use the
  reconstructed STABS declarations.
- Fix bugs in shared code for every build, unguarded, when the upstream code
  is wrong on any system. Examples include a crash, lost input or an operation
  on the wrong row. Record the upstream behavior, the correction, the player
  impact and the evidence in the intended-differences file.
- Use `__APPLE__` and `__aarch64__` / `__arm64__` where a change depends on the
  compiler's platform or instruction set. CoD2x hooks need both native and
  `COD2_CODX` gates.
- Keep `-ffp-contract=off`: the Mac i386 reference used SSE scalar semantics,
  not x87 extended precision. Preserve fixed-width disk/wire records and
  handle/bytecode offsets; widening every integer is not an LP64 fix.

Run `python3 tests/fixes13/legacy.py --base main` to check for new
inactive-branch differences. It reports exact restorations at their upstream
positions. Run the same command with `--base 410342a` to check the record
against upstream. It reports intended differences and fails on unlisted or
stale ones. It also fails on every source the browser alone changes, in lines
that end in `wasm 0` or `wasm 1`. The record reviews those against the last
release, so only the first command accepts them. Any other line is a finding.

That check compares text without its `#include` lines.
`python3 tools/ci/check-32bit-compile.py` asks clang whether the original's
32-bit builds still compile. It needs no 32-bit system and takes seconds.

Verify behavior against actual commands, code and the original reference.
Use reference implementations and retail behavior to check changes. cod2engine
and CoD2rev_Server are AGPL-3.0: read them to learn what the game does, and
write the change yourself. Copy no code from any version of either into this
project. The author of cod2engine gave an earlier permission to reuse it, but
[has since said](https://github.com/nawaftahir/cod2engine/issues/3) that most of
it came from CoD2rev_Server and should have carried that license from the
start. Check other third-party material against its own terms.
Record evidence and uncertainties. Preserve third-party notices.

## Keep private and proprietary material out

Never commit game data/IWDs, Activision binaries, extracted shaders or shader
caches, demos, screenshots containing game content, CD keys, key digests,
HWIDs, credentials, tokens or decompiler dumps. Keep them outside the repo;
`.gitignore` is a convenience, not permission to add them. Generated
game-derived data also stays local. Redact logs before sharing.

Use your own licensed install as a read-only `fs_basepath` and a separate
writable `fs_homepath`. Prefer project-local tools for missing dependencies. Coordinate system-wide
changes with the machine owner. Use isolated branches/worktrees
and never touch another contributor's checkout. Publication/push authority
belongs to the maintainer/orchestrator.

## Style and commits

Use the repository's [.clang-format](.clang-format): four spaces, no tabs,
function braces on their own line, attached control-flow braces, pointer stars
beside the name, no automatic line wrapping or include sorting. Match nearby
names and comment density. Avoid drive-by reformatting and unrelated changes
to shared headers or the top-level CMake file.

Make small commits with an imperative description of the concrete change,
for example `Fix native snapshot pointer width`. Explain why in the body and
include verification when it helps review. Every contribution needs a
[DCO 1.1](DCO.txt) sign-off:

```sh
git commit -s
```

This adds `Signed-off-by: Your Name <your-email>` and certifies your right to
submit the contribution. AI assistance does not replace that responsibility:
review the output, verify it and describe substantial AI use in the PR.

GitHub Actions are switched off for this repository at the moment, so no
check runs on a pull request by itself. Run the local checks below that exercise the change and record what you ran.
Run the launcher capture suite when the change affects the Mac launcher.

The optional x86 comparison (`tools/ci/compare-x86.sh`) checks the compiled
Linux i386 differences against the same record. Upstream `410342a` still
fails to compile in seven files with GCC 14, so the script reports the
available objects and marks the link check incomplete. See
[the i386 check results and remaining requirements](docs/macos-port/i386-checks.md).
To run it on a Mac, use Docker with `--platform linux/amd64`, an `ubuntu:24.04`
image with the packages from the `x86-reference` job in
`.github/workflows/ci.yml`, and `bash tools/ci/compare-x86.sh` inside it; see
[the tracking issue](https://github.com/cod2unbound/cod2-unbound/issues/10).

## Native builds and merge gate

Target Apple silicon on macOS 26 or later. Use Xcode 26 or later with the macOS 26+ SDK, CMake, Python 3.9+ and SDL2-compatible headers/
libraries; development used SDL3 + sdl2-compat (`scripts/build-sdl.sh` builds
the pinned release versions without Homebrew). A clean checkout needs no
proprietary input: arm64 builds compile the committed typed-data snapshot in
`build/lp64_gen/`. If both reference binaries described in
[tools/datagen/README.md](tools/datagen/README.md) are present, CMake
regenerates the data and fails if it differs from the snapshot. Refresh the
snapshot only with `-DCOD2_UPDATE_TYPED_SNAPSHOT=ON`, and commit the result
with the change that required it.

Run from the repository root. On a shared benchmarking Mac, prefix builds
and fixture compilation with `taskpolicy -b nice -n 19`. Do not run competing
game/benchmark processes.

```sh
cmake -S . -B build-macos -DCOD2_X64=ON -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build-macos --target cod2_macos --parallel 3
cmake -S . -B build-macos-codx -DCOD2_X64=ON -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1
cmake --build build-macos-codx --target cod2_macos --parallel 3

# Keep a copy of the actual engine compile database. Source fixtures inherit
# these flags, so enable their assertions after the Release build is complete.
python3 - <<'PYTHON'
import json
from pathlib import Path
for build in ['build-macos', 'build-macos-codx']:
    path = Path(build) / 'compile_commands.json'
    path.with_name('compile_commands.engine.json').write_bytes(path.read_bytes())
    rows = json.loads(path.read_text())
    for row in rows:
        if 'command' in row:
            row['command'] = row['command'].replace(' -DNDEBUG', ' -UNDEBUG')
        if 'arguments' in row:
            row['arguments'] = ['-UNDEBUG' if x == '-DNDEBUG' else x for x in row['arguments']]
    path.write_text(json.dumps(rows))
PYTHON

python3 -m unittest discover -s tools/tests -v
python3 -m unittest discover -s tools/fidelity -v
python3 tools/fidelity/audit.py --compile-commands build-macos/compile_commands.engine.json \
  --output "$HOME/Library/Application Support/CoD2-native/fidelity-stub-stock.json" \
  --stub-gate tools/fidelity/stub-baseline.json
python3 tools/fidelity/audit.py --compile-commands build-macos-codx/compile_commands.engine.json \
  --output "$HOME/Library/Application Support/CoD2-native/fidelity-stub-codx.json" \
  --stub-gate tools/fidelity/stub-baseline.json
python3 -m unittest discover -s tools/datagen -p test_datagen.py -v
python3 tools/abi/test_audit.py
python3 tools/abi/test_imports.py
python3 tools/abi/test_raw_offsets.py
python3 tools/abi/test_bit_conversions.py
python3 tools/check_trace_guards.py
python3 tools/ci/check-platform-guards.py
python3 tools/ci/check-web-separation.py
python3 tools/check_cod2x_standin.py
python3 tests/rendering/shader_setup.py
python3 -m unittest discover -s tests/lp64/renderer -p test_wine_draw_trace.py -v
COD2X_SANITIZERS=1 sh tests/cod2x/run_full.sh
sh tests/cod2x/run_native.sh
sh tests/online/sdk_identity.sh
python3 tests/online/run.py build-macos/compile_commands.json
python3 tests/online/run.py build-macos-codx/compile_commands.json
python3 tests/fixes13/run.py --build build-macos
python3 tests/fixes13/run.py --build build-macos-codx
python3 tests/movement/run.py --build build-macos
python3 tests/movement/run.py --build build-macos-codx
python3 tests/movement/weapons.py --build build-macos
python3 tests/movement/weapons.py --build build-macos-codx
python3 tests/audio/run.py --build build-macos
python3 tests/audio/run.py --build build-macos-codx
python3 tests/fidelity/run.py --build build-macos
python3 tests/fidelity/run.py --build build-macos-codx
python3 tests/collision/run.py --build build-macos
python3 tests/collision/run.py --build build-macos-codx
python3 tests/cod2x/run_mouse_sensitivity.py \
  --compile-db build-macos/compile_commands.engine.json \
  --output "$HOME/Library/Application Support/CoD2-native/mouse-stock"
python3 tests/cod2x/run_mouse_sensitivity.py \
  --compile-db build-macos-codx/compile_commands.engine.json \
  --output "$HOME/Library/Application Support/CoD2-native/mouse-codx"
python3 tests/camera/run.py --compile-commands build-macos/compile_commands.engine.json \
  --output "$HOME/Library/Application Support/CoD2-native/camera-stock"
python3 tests/camera/run.py --compile-commands build-macos-codx/compile_commands.engine.json \
  --output "$HOME/Library/Application Support/CoD2-native/camera-codx"
for mode in stock codx; do
  if [ "$mode" = stock ]; then build=build-macos; else build=build-macos-codx; fi
  for fixture in animation_stance run_player_broadcast; do
    python3 "tests/cod2x/$fixture.py" --compile-db "$build/compile_commands.engine.json" \
      --output "$HOME/Library/Application Support/CoD2-native/$fixture-$mode"
  done
  for fixture in host_lifecycle run_host_protocol run_shotgun_spread; do
    python3 "tests/cod2x/$fixture.py" --compile-db "$build/compile_commands.engine.json" \
      --output "$HOME/Library/Application Support/CoD2-native/$fixture-$mode"
  done
  python3 tests/cod2x/host_lifecycle.py --dedicated \
    --compile-db "$build/compile_commands.engine.json" \
    --output "$HOME/Library/Application Support/CoD2-native/host-lifecycle-dedicated-$mode"
  for fixture in stop_gametype udp_operations; do
    python3 "tests/cod2x/$fixture.py" --compile-db "$build/compile_commands.engine.json" \
      --output "$HOME/Library/Application Support/CoD2-native/$fixture-$mode"
  done
  python3 tests/cod2x/stop_gametype.py --dedicated \
    --compile-db "$build/compile_commands.engine.json" \
    --output "$HOME/Library/Application Support/CoD2-native/stop-gametype-dedicated-$mode"
  for target in cod2_macos cod2_macos_ded; do
    python3 tests/lp64/script/compiler_checks.py --target "$target" \
      --compile-db "$build/compile_commands.engine.json" \
      --output "$HOME/Library/Application Support/CoD2-native/compiler-$mode-$target"
  done
  python3 tests/lp64/script/identity_methods.py --parser-ubsan \
    --compile-db "$build/compile_commands.engine.json" \
    --output "$HOME/Library/Application Support/CoD2-native/identity-$mode"
  python3 tests/hud/ownerdraw.py --compile-commands "$build/compile_commands.engine.json" \
    --output "$HOME/Library/Application Support/CoD2-native/ownerdraw-$mode"
  for fixture in run weapons; do
    python3 "tests/movement/$fixture.py" --revision-matrix \
      --compile-db "$build/compile_commands.engine.json" \
      --output "$HOME/Library/Application Support/CoD2-native/matrix-$fixture-$mode"
  done
  python3 tests/cod2x/animation_stance.py --revision-matrix \
    --compile-db "$build/compile_commands.engine.json" \
    --output "$HOME/Library/Application Support/CoD2-native/matrix-animation-$mode"
  python3 tests/hud/run.py --compile-commands "$build/compile_commands.engine.json" \
    --output "$HOME/Library/Application Support/CoD2-native/hud-$mode"
  python3 tests/lp64/renderer/run_player_skeleton.py \
    --compile-db "$build/compile_commands.engine.json" \
    --output "$HOME/Library/Application Support/CoD2-native/player-skeleton-$mode"
  python3 tests/lp64/renderer/run_water.py \
    --compile-commands "$build/compile_commands.engine.json"
done
# The callback VM fixture requires the CoD2x callback implementation.
python3 tests/cod2x/stop_gametype_vm.py --ubsan \
  --compile-db build-macos-codx/compile_commands.engine.json \
  --output "$HOME/Library/Application Support/CoD2-native/stop-vm-listen"
python3 tests/cod2x/stop_gametype_vm.py --ubsan --dedicated \
  --compile-db build-macos-codx/compile_commands.engine.json \
  --output "$HOME/Library/Application Support/CoD2-native/stop-vm-dedicated"
python3 tests/perf/run.py
python3 tests/lp64/game/run.py --build build-macos
python3 tests/lp64/script/run.py
python3 tests/lp64/ui/run.py --build build-macos
python3 tests/lp64/ui/run.py --build build-macos-codx
sh tests/lp64/renderer/run.sh
sh tests/lp64/renderer/run_shader_raster.sh
sh tests/lp64/renderer/run_texture_mips.sh
sh tests/lp64/renderer/run_volume_upload.sh
python3 tests/platform/run_hud_matrices.py
python3 tests/platform/run_impact_marks.py
python3 tests/platform/run_fx_events.py
python3 tests/platform/run_fx_primitives.py
python3 tests/platform/run_fx_cloud.py
sh tests/platform/run_dedicated_fx.sh

cmake -S tests/platform -B build-macos/platform-tests \
  -DCMAKE_BUILD_TYPE=Debug -DCOD2_PLATFORM_SANITIZERS=ON
cmake --build build-macos/platform-tests --parallel 3
ctest --test-dir build-macos/platform-tests --output-on-failure
# Repeat without sanitizers to include diagnostics and crash-report tests.
cmake -S tests/platform -B build-macos/platform-tests-plain \
  -DCMAKE_BUILD_TYPE=Debug -DCOD2_PLATFORM_SANITIZERS=OFF
cmake --build build-macos/platform-tests-plain --parallel 3
ctest --test-dir build-macos/platform-tests-plain --output-on-failure

# Private reference checks: these consume external owned Mac binaries.
sh tools/datagen/roundtrip_test.sh
python3 tests/lp64/game/check_layouts.py --build build-macos
python3 tests/fixes13/reference.py

sh tools/abi/check.sh build-macos/compile_commands.engine.json output/abi-stock
sh tools/abi/check.sh build-macos-codx/compile_commands.engine.json output/abi-codx
git diff --check
```

### Launcher, catalogue and package

The launcher and the packaged app have their own part of the gate. The
launcher suite opens windows on this Mac to capture every screen and takes
about an hour and a half; read its last lines (`SNAPSHOTS: n phases, 0 failed`
and the `PASS` lines), not the shell's exit code alone.

```sh
python3 tests/launcher/test_snapshots_script.py
sh tests/launcher/run.sh
# While working on one page, capture only its screens (home, servers, library,
# configs, settings or shell). This does not replace the full run.
COD2_LAUNCHER_SNAPSHOT_GROUP=servers sh tests/launcher/run.sh

# Config Studio's catalogue against the source it describes, both game versions.
python3 -m unittest discover -s tools/catalog -v
git archive --format=tar --prefix=export/ HEAD | tar -x -C "$TMPDIR"
for mode in stock cod2x; do
  python3 tools/catalog/catalog.py check --source-root "$TMPDIR/export" \
    --catalog launcher/Resources/ConfigCatalog.json --mode "$mode"
done

# Hosting, against both real servers from a built game app. Needs the game files.
COD2_HOSTING_LIVE="/path/to/CoD2 Unbound Game.app|$HOME/Games/CoD2" sh tests/launcher/hosting.sh

# Before a release, with the screen free: the three real-app tests against the built app.
bash tests/launcher/real_app.sh "/path/to/CoD2 Unbound.app" "$HOME/Games/CoD2" /path/to/mac-1.3-binary /new/folder/outside/the/checkout
```

Every script that starts a CoD2x engine must point CoD2x's own services at a
local stand-in: a CoD2x engine asks them at every start. Shell scripts source
`tools/cod2x/standin_env.sh`; Python scripts set `COD2X_TEST_SERVICE_URL` and
its two companions before starting anything. `tools/check_cod2x_standin.py`
names any script that does neither, and `tools/cod2x/standin-review.txt` holds
the few it cannot classify from their text.

Every tool that opens a game window draws with the original shaders, never
approximate ones by accident (issue 828). An OpenGL game started with no shader
cache named in `COD2_MAC_SHADER_CACHE` stops at startup and says what to set;
approximate shaders draw only when chosen: by the player in setup, by the
launcher's approximate mode, or by `COD2_MAC_APPROXIMATE_SHADERS=1`, and then the
window's title ends in "(approximate shaders)". Tools start a game through
`tools/macos/game_window.py` (Python) or `tools/macos/game-window.sh` (shell): it
finds or builds a cache the way the app's own setup does, in a private home
outside the repository (`COD2_SHADER_HOME`, never your own
`~/Library/Application Support/CoD2 Unbound`), writes `shaders.txt` beside the
run's output, and fails the run if its log shows approximate shaders. A run
that wants them says so by name (`approximate=True`, `--approximate-shaders`,
`COD2_SHADERS=approximate`), with "approximate" in its output folder, and is
never compared with the original game as if it were the product.

The full ABI check must report **zero mismatches**; it includes function,
renderer callback, import-indirection and reviewed raw-offset audits. The raw
checker uses each engine compile entry's actual preprocessor flags, including
CoD2x, and rejects new or duplicated candidates absent from
`tools/abi/raw-offsets.json`. Review each new entry's layout/reachability evidence;
do not regenerate an approval list from unchecked source. It reads the private Mac
reference binary. Public CI runs the function and callback portions and
synthetic checker tests; it cannot run the binary-dependent import audit.

On x86_64 Linux with the multilib dependencies listed in the
[upstream README](docs/upstream-opencod2-README.md):

```sh
bash tools/ci/compare-x86.sh 410342a HEAD output/x86-reference
```

Use a fresh output directory. The script normalizes metadata and paths, then
compares the available game objects and binaries.
Keep the original Windows build path buildable too. Legacy preprocessor checks and the native stock compiler-isolation check
against the pre-change commit supplement this gate:

```sh
python3 tests/fixes13/legacy.py --base <pre-change-commit>
python3 tests/cod2x/check_inactive_gates.py --base <pre-change-commit>
python3 tools/abi/legacy.py --base <pre-change-commit>
```

Finally, on a Mac with licensed data and an interactive session, record a
local smoke run and check online stock/CoD2x gameplay after relevant runtime
changes. Neither fixture success nor frame-cap registration proves live
stability or performance:

```sh
input_evidence=$(mktemp -d)
python3 tools/parity/record.py --binary build-macos-codx/cod2_macos --windowed \
  --data "$HOME/Games/CoD2" --port 29945 --frames 100 \
  --output "$input_evidence/smoke-new"

# Real SDL input: the --self-test fixture needs no data; live scenarios do.
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests/input -p 'test_*.py' -v
python3 tests/input/run.py --self-test \
  --output "$input_evidence/injector-new"
python3 tests/input/run.py --self-test --compile-db build-macos-codx/compile_commands.json \
  --output "$input_evidence/injector-codx-new"
# Run sequentially, with no other game using the display. Each output must be new.
cmake --build build-macos --target cod2_macos_ded --parallel 3
python3 tests/input/run.py build-macos/cod2_macos --scenario all \
  --server-binary build-macos/cod2_macos_ded --server-port 29952 --port 29942 \
  --output "$input_evidence/input-stock-new"
python3 tests/input/run.py build-macos-codx/cod2_macos --scenario all \
  --compile-db build-macos-codx/compile_commands.json \
  --server-binary build-macos/cod2_macos_ded --server-port 29953 --port 29943 \
  --output "$input_evidence/input-codx-new"
python3 tests/input/run.py build-macos/cod2_macos --scenario browser --fullscreen \
  --port 29944 \
  --output "$input_evidence/input-fullscreen-new"
# Scenarios, assertions and fixture limits are documented in tests/input/README.md.
# Menu acceptance: run sequentially when pgrep -fl cod2_macos is empty.
# Output directories must be new and outside the repository.
python3 tests/rendering/menu_sweep.py build-macos/cod2_macos \
  --output "$HOME/Library/Application Support/CoD2-native/menu-stock-new" --port 29938
python3 tests/rendering/menu_sweep.py build-macos-codx/cod2_macos \
  --output "$HOME/Library/Application Support/CoD2-native/menu-codx-new" --port 29939
```

Reference-driven structural triage, dvar/scalar-table comparisons and the new-stub
gate are documented in [tools/fidelity/README.md](tools/fidelity/README.md).
Run both stock and CoD2x audits when changing gameplay; hand-check findings
against Mac 1.3 and preserve intentional CoD2x changes. Existing self-comparison
gates cannot establish fidelity to the original.

## Which checks need game data?

[tests/README.md](tests/README.md) says for every script who runs it and when.

Checks using the player's archives print \`SKIP: no game data\` and exit 77
when those inputs are absent. Release summaries mark that check as owed.

“No” below describes the test's inputs. A suite that needs an engine compile
database or generated object still inherits the current build's private
reference prerequisite. Interactive tests need a real display/audio session
even when they use synthetic content.

| Suite/check | Licensed input needed? | Other requirements |
| --- | --- | --- |
| `tools/fidelity` unit tests and new-stub gate | No | Clang; gate uses actual engine compile database |
| Fidelity inventory, dvars and table comparisons | **Mac binary** | Clang, nm, otool; tables also need built arm64 objects |
| `tools/tests`, `tools/datagen/test_datagen.py`, shader manifest tests, Wine trace parser tests | No | Python standard library; synthetic files only |
| `tools/abi/test_audit.py`, `test_imports.py`, `test_raw_offsets.py` | No | Clang for synthetic independent translation units |
| `tools/abi/raw_offsets.py` | No | Real native engine compile database; exact reviewed allowlist, both stock and CoD2x |
| `tests/lp64/xanim/model_files.py` | Only with `--data` | Real native engine compile database; damaged model and animation files, both stock and CoD2x |
| `tests/lp64/renderer/image_files.py` | Only with `--data` | Real native engine compile database; damaged image files, both stock and CoD2x |
| `tests/lp64/universal/text_steps.py` | No | The same database; runs the text steps that allowlist approves, both stock and CoD2x |
| `tools/abi/audit.py`, `callback_tables.py` | No | Real native compile database; no game executable required |
| `tools/abi/check.sh`, `imports.py` | **Mac binary** | Full-STABS reference plus compile database |
| `tests/cod2x/run.sh`, `run_full.sh`, `run_native.sh` | No | Clang/SDK, SDL headers; synthetic archives, URL probe app, local HTTPS fixtures (openssl); native watchdog/crash fixtures |
| `tests/online/run.py` | No | Compile database; synthetic production-function tests, no internet play |
| `tests/online/sdk_identity.sh` | No | IOKit/CoreFoundation and legacy-stub fixture |
| `tests/fixes13/run.py`, `tests/lp64/game/run.py` | No | Compile database; generated fixture labels are empty |
| `tests/lp64/script/run.py` | No | `build-macos` compile database and generated `bss_native.c.o`; includes compiler and VM suites |
| `tests/lp64/ui/run.py` | No | Native compile database; production binding/multi-choice/enum/debug-table ASan/UBSan fixtures |
| `tests/perf/run.py` | No | Clang; source fixtures, **not a benchmark** |
| `tests/movement/run.py` | No | Native compile database; production movement ASan/UBSan fixtures with Mac 1.3 bob/scale/stance/lean/landing/ladder/mantle expectations and randomized prediction/server frames |
| `tests/lp64/renderer/run.sh` | No | Clang + ASan/UBSan; synthetic buffers/materials/commands, no GL context |
| Renderer `run_shader_raster.sh`, `run_texture_mips.sh`, `run_volume_upload.sh` | No | Synthetic content in private real CGL contexts; OpenGL-capable session |
| `tests/platform` CTest, `run_dedicated_fx.sh`, `run_hud_matrices.py`, `run_impact_marks.py`, `run_fx_*.py` | No | Synthetic FX/HUD/network/audio; full CTest also exercises real window/fullscreen/audio APIs |
| Legacy/preprocessor guards and x86 artifact comparison | No | Git history and compatible compiler; x86 comparison requires Linux multilib |
| Datagen round trip, arm64 generated-data checks and determinism | **Mac reference binaries** | `tools/datagen/roundtrip_test.sh`; generation uses full STABS + Steam scalar-value binary |
| `tests/lp64/game/check_layouts.py`, `tests/fixes13/reference.py` | **Mac binaries** | Compare layouts/facts to reference STABS/disassembly data |
| `tools/macos-port/check_wavelets.py`, material/shader extraction validation | **IWDs and/or Mac binary** | External owned inputs; retain results outside git |
| `tests/rendering/toujane_rgb.py`, parity recording, combat drivers, demos, live play and benchmarks | **Game data** | Built engine, private writable home; some checks also need owned shaders, CD key, server or demo |
| `tests/rendering/menu_sweep.py` | **Game data** | Interactive session, `timeout`, no competing game; every loaded menu in front end/listen game plus safe UI scripts; captures outside git |
| `tests/input/run.py`, `tests/input/test_driver.py` | Self-test: No; live: **Game data** | Test-only SDL event injector, installed SDL2/SDL3, runtime UI assertions, owned localhost server and private home; fullscreen browser pass is capped at 60 seconds |

Diagnostic replay tools (`tests/lp64/game/replay.py`, renderer diagnostics,
LP64 inventory) inspect compiler output; they are not live acceptance tests.
Run focused checks for the changed subsystem while developing, then complete
the full gate before integration. Record unavailable prerequisites and failures
honestly; do not convert a failing check into an expected pass.
