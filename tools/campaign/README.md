# Offline campaign tools for macOS

The headless probe tests the player's own stock archives. It runs in a
terminal and never starts the game, opens a socket, reads the multiplayer profile
or writes game files. No game assets are included. Use a trusted local installation.

## Build and test

From the repository root, with CMake, Clang and Python 3 installed, run

```sh
cmake -S tools/campaign -B output/campaign -DCOD2_CAMPAIGN=ON -DCMAKE_BUILD_TYPE=Release
cmake --build output/campaign -j3
ctest --test-dir output/campaign --output-on-failure
```

The option defaults to off. The window has its own build below.
The tests use synthetic geometry, scripts, archives and host events.

The local host runs one simulation tick per 50 ms of unpaused time.
Callbacks consume immutable value snapshots. A frame taken with SpFreeze
belongs to the caller until freed, even across a map change. The callback
in SpAdvance borrows its frame for the call only. Start with a zeroed
SpHost. SpEnd releases all map blocks while retaining the generation
counter, so old handles cannot resolve into the next map. The field tables
describe logical save values. See [Campaign checkpoints and menus](save.md)
for the private profile, archive menu reader and replay tests.

To check map lifetime with local data, run

```sh
python3 -B tools/campaign/test_transition.py output/campaign "$GAME"
```

This checks two maps and a return visit in one process against three
isolated runs, including their tick counts, travel and frame hashes.

Set `GAME` to the folder containing `main/`. To check the full stock set,
including the movie and slideshow stages, run

```sh
python3 -B tools/campaign/sweep.py --build output/campaign --data "$GAME" \
  --check --require-wait --expect 39 > output/campaign/results.jsonl
```

The driver reads numbered `iw_??.iwd` files in order, giving later archives
precedence. Only top-level `maps/*.d3dbsp` entries are selected. Each map
gets a fresh script worker and a fresh map worker. A worker failure leaves
the rest of the sweep runnable. No archive member is extracted to disk.
The script worker and noninteractive map worker have 30-second limits.

To walk in a single map, take a basename from the results and run

```sh
python3 -B tools/campaign/sweep.py --build output/campaign --data "$GAME" --map "$MAP" --walk
```

Type W, A, S or D to walk, J or L to turn, and Q to quit. Press Return after
a command or sequence. Each movement asks for four steps of four units.
For reproducible headless input use `--route wwwjwd`, or `--route ''` to
stand still. With no input option the probe tries forward, left, back and
right until one direction allows movement.

## Reading the results

Each noninteractive stdout line is one JSON record. Keep the results local.
The status line on stderr names the first unavailable call reached by the VM.

* `map` reports brush and surface counts, grounded state, accepted steps,
  horizontal displacement, covered pixels and frame hashes before and after.
  The first player start is tested for static support with a 512-unit trace.
  If necessary the probe searches up and down by up to 144 units. `search_z`
  reports the initial height adjustment and `landing_z_delta` the final
  height relative to the authored start. A fallback can land on another floor.
  Separately, `starts_checked` counts every authored start. `starts_supported`
  counts walkable hits within 64 units below it, starting one unit above,
  including solid brush models. The script worker's `spawn` distinguishes a
  vehicle opening from an on-foot start. A vehicle anchor is provisional
  until seat animation is available. The walker remains a static control.
* The 192 by 108 CPU view draws world model zero with a depth buffer,
  near-plane clipping, normals and lightmaps. The terminal shows a reduced
  grayscale view. This measures geometry only. It omits surface textures,
  models, moving objects, gameplay, audio and cinematic playback. The walker
  uses the engine capsule tracer with a simple step and floor test. It does
  not reproduce the single-player movement rules.
* `entities` counts class prefixes in the map text. A spawner is not a live
  actor. `presentation` flags a movie or slideshow container. Walking in its
  placeholder geometry says nothing about playback.
* `script.files` counts source loads. The engine compiles the map entry and
  its dependencies and starts `main`. Animation references use placeholders.
  The worker uses local settings, indexed resource requests, entity fields
  and the VM clock. Resource counts measure registrations only. No asset
  is decoded by the script worker. An unimplemented call stops execution
  with its kind and name. `first_wait` records the first thread the VM
  actually suspended, including child threads. A notify wait names the
  event. A timed wait gives the current and due ticks. An endon handler
  alone does not count. `tick` is the frame reached at the last stop.
  The worker advances timed threads for up to 100 ticks, then reports
  `waiting` or `returned`. The two workers have independent map state.
  `target_links` counts resolved target fields. `triggers` counts supported
  trigger classes. The timer drives mover completion events even when all
  VM threads are blocked on notifications. The VM worker alone lacks brush
  collision and cannot infer contact with an inline model.
  Add `--require-wait` to fail on a map without an observed suspension.
* `script.mp_name_matches` and `script.unmatched` partition compile-time
  requests by name and kind against the four stock multiplayer dispatch
  tables' source files. A match needs a behavior check. An unmatched entry
  can be a script helper or an unused branch. The driver uses a lexical
  scan to reserve included helper names before native lookup, so these lists
  are leads for investigation. `animation-tree` is a marker, not a native.
* A missing source, timeout, malformed map or worker error fails the run.
  `--check` also requires script entry, stationary support, movement and two
  nonempty, different frames. An explicitly logged native stop is expected.
  `--expect` checks the total inventory even with a map filter. Without it
  a partial installation only tests the maps present. No archives gives
  the repository's skip status 77.

## Local player

Run `python3 -B tools/campaign/test_player.py BUILD GAME` with the probe
build directory and the game folder containing `main`. Seven fixed Moscow
routes compare every tick of two independent runs. They check walking on
a slope, turning, jumping, crouching and both blocked and successful prone
transitions. The player CTest uses a lift, a low ceiling and a use trigger.
The shared movement fixtures in `tests/movement/run.py` cover ladders,
step drops and mantle motion with synthetic services.

The map worker accepts `trace:` followed by one command per 50 ms tick in
place of a walker route. Use `wasd`, `jl` for left and right turns, `x` to
jump, `c` to crouch, `p` for prone, `e` to use and `.` to wait. Each line
gives tick, eye XYZ, velocity XYZ, yaw, eye height, ground contact and flags.
The player passes local input directly to the shared movement code. Speed
and gravity are provisional. Weapons and animation playback are absent in
the worker. A required mantle clip stops the trace with a diagnostic.
These comparisons measure repeatability and collision behavior. They do
not establish timing parity with another executable.

## Moscow window

This developer target needs CMake 3.19 or later,
the Mac client build dependencies and the native shader cache for the local
game files. Configure a separate plain client build. The project include
adds one excluded target. An ordinary game build never includes this file.

```sh
cmake -S . -B output/campaign-window -DCOD2_X64=ON -DCOD2_FEATURE_CFLAGS= \
  -DCOD2_CAMPAIGN=ON -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PROJECT_INCLUDE="$PWD/tools/campaign/native.cmake"
cmake --build output/campaign-window --target campaign_client -j3
```

Set `GAME` to the game folder, `COD2_SHADER_HOME` to a private folder
outside the checkout and `SHADERGEN` to the built `cod2-shadergen` program.
Keep game data, shader caches and pictures out of source control.

```sh
python3 -B tools/macos/game_window.py prepare --output output/campaign-run \
  --data "$GAME" --shadergen "$SHADERGEN" > output/campaign-shaders.sh
. output/campaign-shaders.sh
python3 -B tools/campaign/play.py \
  --client output/campaign-window/campaign_client --data "$GAME" --output output/campaign-run
```

Use WASD to move, the mouse to look, Space to jump, C to crouch, Z for
prone and E to use. Press Esc to quit. The launch script creates a private
home under the output directory. With `--check` it uses a silent audio
device, walks a fixed route, captures two game frames and exits. Check
the shader log with `tools/macos/game_window.py check --output
output/campaign-run LOG`.

The driver streams a catalogue of local scripts and entity fields to the
client. The VM library owns the level and isolates its private compiler
state from the renderer. The player advances movers, traces collision and
queues contacts. The VM delivers those events and resumes waits before
the host publishes each frame. An unsupported native logs a stop. You
can still explore the world after the script stops. The sweep uses the
same VM entry and tick functions with no player input or brush contact.
