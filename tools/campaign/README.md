# Offline campaign tools

The headless probe tests the player's own stock archives. It runs in a
terminal and never starts the game, opens a socket, reads the multiplayer profile
or writes game files. No game assets are included. Use a trusted local installation.

## Build and test

From the repository root, with CMake, Clang or GCC, zlib and Python 3.9 or later installed, run

```sh
cmake -S tools/campaign -B output/campaign -DCOD2_CAMPAIGN=ON -DCMAKE_BUILD_TYPE=Release
cmake --build output/campaign -j3
ctest --test-dir output/campaign --output-on-failure
```

The option defaults to off. The window has its own build below.
The tests use synthetic geometry, scripts, archives and host events.
See [campaign script checks](calls.md) for the 600-tick sweep, the
first-objective walker and the list of approximations.

For the programs alone, build the `campaign_probe` target. It builds
`campaign_map`, `campaign_script`, `campaign_progress` and the archive menu
reader. Configure separate build directories for each target system.

* Linux x86-64 uses the same commands as macOS.
* For Windows x64, add
  `-DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/toolchain-mingw64.cmake"` when
  configuring on Linux. Run CTest with Wine in a private, initialized
  64-bit prefix. Drivers call the generated shell wrappers to preserve
  binary stdin and convert absolute profile paths. On Windows, run
  the executables directly.
* For WebAssembly in Node, use the Emscripten 4.0.16 toolchain
  (`emcmake cmake` instead of `cmake` when configuring). The offline
  Node workers use the host filesystem for the chosen profile. They
  do not need a downloaded zlib port. See the [local browser window](browser/window.md) for
  the opt-in client and the [single-stage viewer](browser/README.md)
  for the map diagnostic.

To compare builds, run the same command twice using separate output
files and the same archives. Compare the resulting JSON lines with
`cmp`. Each line contains a stage name, map checks, frame hashes and
the ordered script timeline. Each tick records the clock, visible
entity count, seed, event sequence, waiting and blocked state,
objective states and emitted events with their source handles.

```sh
python3 -B tools/campaign/sweep.py --build output/campaign --data "$GAME" \
  --check --require-wait --expect 39 --ticks 600 --require-live --timeline > sweep.jsonl
```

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
gets a fresh script run with BSP collision and a separate walker run. A worker
failure leaves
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
  its dependencies and starts `main`. Animation references use clip names,
  durations and end transforms from the local data. The window also reads
  animation notes and renders the skeletons. The worker uses local settings,
  indexed resource requests, entity fields, navigation and the VM clock.
  Resource counts measure registrations only. An unavailable call stops
  the calling script. A stop in an independent thread appears in `blocked`
  with its tick, kind and name. The rest of the mission can keep running.
  `first_wait` records the first thread the VM
  actually suspended, including child threads. A notify wait names the
  event. A timed wait gives the current and due ticks. An endon handler
  alone does not count. `tick` is the frame reached at the last stop.
  By default the worker advances timed threads for up to 100 ticks, then reports
  `waiting` or `returned`. The two workers have independent map state.
  `target_links` counts resolved target fields. `triggers` counts supported
  trigger classes. The timer drives mover completion events even when all
  VM threads are blocked on notifications. The sweep tests contact at the
  spawn point. The separate `campaign_script` executable runs synthetic
  scripts without a BSP and has no inline brush geometry.
  Add `--require-wait` to fail on a map without an observed suspension.
  Use `--ticks 600 --require-live` to advance the world for 30 seconds,
  including idle frames after a script returns or waits for contact.
  This fails on an early exit, a main script stop or any blocked child.
  A completed film script can return while the host continues ticking.
  This checks the observation window only, not objective completion.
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
build directory and the game folder containing `main`. Eight fixed Moscow
routes compare every tick of two independent runs. They check walking on
a slope, turning, jumping, crouching and both blocked and successful prone
transitions, plus the ledge search at a low wall. The player CTest uses a lift, a low ceiling and a use trigger.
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

## Campaign window

For a short check with a mouse and keyboard, use the
[30-minute Mac playtest](playtest.md).

Use CMake 3.19 or later and the matching platform client dependencies.
Configure a separate plain client build. The project include adds an
excluded client, its native controller and the developer probes. An
ordinary game build never includes this file.

The launchers start `Campaign/campaign/campaign` (`campaign.exe` on
Windows) with an absolute client, game folder and output path. It reads
the installed archives and owns the profile lock until the last window
closes. The test package also includes the VM library and `fight.gsc`.
Players need no Python installation. Keep `play.py` and the worker
programs in the development checkout for route tests and comparisons.
The installed client inherits the lock and can finish a mission even
if the controller exits unexpectedly. The developer driver `play.py`
holds the lock only while the driver itself is alive.
The standalone `handoff` test uses a small child process in place of
the window to compare client inputs, save choices and status replies.

```sh
cmake -S . -B output/campaign-window -DCOD2_X64=ON -DCOD2_FEATURE_CFLAGS= \
  -DCOD2_CAMPAIGN=ON -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PROJECT_INCLUDE="$PWD/tools/campaign/native.cmake"
cmake --build output/campaign-window --target campaign_client -j3
```

On Linux, use the [plain client configuration](../../docs/linux.md)
including the SDL2, DXVK Native and shader library paths. On Windows,
use the x64 MinGW client configuration with `COD2_WIN32_CLIENT=ON`,
`COD2_WIN32_D3D9=ON` and the prepared SDL2 and curl directories. Add
the campaign and project include switches shown above in both cases.
Build `campaign_client`. Keep the VM DLL beside the Windows
executable. On Windows, put `--output` in a new private subdirectory
of the client's game folder under `%LOCALAPPDATA%`. Check the folder
name in [win_paths.c](../../src/win32/win_paths.c) for your build.
Windows uses wide paths and short virtual roots. Keep mapped drives
in drive-letter form. The controller checks path lengths before
replacing progress. The client also checks the Windows home location.
On macOS and Linux, allow for the generated run name within the
client's 159-byte limit for each path.
The graphics path uses
the game installation's Direct3D 9 shaders on those platforms.

Set `GAME` to the game folder. The first two commands below apply to
macOS only. Set `COD2_SHADER_HOME` to a private folder
outside the checkout and `SHADERGEN` to the built `cod2-shadergen` program.
Keep game data, shader caches and pictures out of source control.

```sh
python3 -B tools/macos/game_window.py prepare --output output/campaign-run \
  --data "$GAME" --shadergen "$SHADERGEN" > output/campaign-shaders.sh
. output/campaign-shaders.sh
python3 -B tools/campaign/play.py \
  --client output/campaign-window/campaign_client --data "$GAME" --output output/campaign-run
```

With no stage arguments, the window opens the campaign menu. Use the
mouse or arrow keys and Enter. Esc goes back or pauses a running mission.
New Game and Mission Select offer the four difficulty choices. The first
mission in a chapter can include its briefing. Resume Game continues
from the confirmed checkpoint in `--output/window-profile`. Restart Level
drops that checkpoint and keeps previous ranks. From the pause menu,
choose another unlocked mission or change difficulty. Changing difficulty
restarts the current mission and keeps ranks earned on earlier missions.
Watching Credits from the main menu leaves the current campaign intact.

After a checkpoint, pause and choose Save to keep a copy in one of four
slots. This saves the last confirmed checkpoint, even if you have moved
on. Load Game shows the current checkpoint and the dated copies. Loading
a copy restores that campaign's progress and ranks. The current save
changes only after the selected checkpoint replays successfully. Use `--workers DIR` to select
a separate directory for the menu and progress programs.

Use `--map moscow` for a direct stage outside the menu profile. Use
WASD to move, the mouse to look, Space
to jump, C to crouch and Z to go prone. Hold V to lean left or F to lean right. Hold Tab to see the objectives.
Follow the recruits to the weapons table. Press E to use or pick up a
weapon, left mouse to fire, right mouse to aim and R to reload. Use 1,
2 or the wheel to switch weapons. Press B for a melee attack. G throws
a frag grenade or a practice potato and Q throws smoke when available.
Press L to raise or lower binoculars when equipped. With the binoculars
up, use the left mouse button to mark a target for artillery.
Use Y or N for the mouse direction prompts.
The prompts read the installed menu labels and recognized responses.
Click a reply or use 1 to 4 for difficulty.

Open Options from the main menu or while paused. Use Left and Right
to adjust sensitivity and volume. You can invert the mouse, switch
subtitles on or off, and assign keys or mouse buttons under Controls.
Choose a control and press the new key. Esc cancels. Assigning a key
already in use asks whether to swap the two controls. The wheel still
switches weapons. Controllers are off. When the window closes normally
or changes missions the controller saves these settings to
`window-profile/options`. They are separate from checkpoints.

Under Options, choose **Battle detail** to change the number of distant
soldiers and the amount of fire and smoke. **Full** is the default.
**Reduced** uses a preset from your game files. If the preset is missing
or unreadable, only Full is available. When paused, choose **Keep playing**
to apply the change on the next mission. Choose **Restart mission** to
start this mission again with the new setting. A checkpoint keeps the
setting it was saved with.

Use `--config PATH` to read settings from a local configuration file.
Its supported values take precedence at launch.
The client accepts numeric `sensitivity`, `m_pitch`, `m_yaw`, `snd_volume`,
`cg_subtitles` and `r_fullscreen` values and a resolution such as
`r_mode "1280x720"`. It ignores other commands and leaves the file alone.
Switching away during a mission opens the pause menu and releases the
mouse. Choose Resume to keep playing. Checks always use a window and
keep recorded mouse turns independent of the selected sensitivity.

For a direct start, add `--skill 0` for Recruit, `--skill 1` for Regular,
`--skill 2` for Hardened or `--skill 3` for Veteran. Regular is the default.
The training prompt can change your choice. A checkpoint keeps the
difficulty you chose. Leave out `--skill` when you resume.

Stay clear of the recruits when shooting at the range. The mission
checks friendly fire. In the street, use cover while your health
recovers. In a menu campaign, a failed mission offers the last confirmed
checkpoint when available, a restart, or a return to the menu. A direct
stage and automated runs still retry the last checkpoint or the opening.

For a presentation, add `--map slideshow_earlygrad` or `--map movie_eastern`.
Press Space, Return, Esc or a mouse button to skip. Presentation checks
log the next stage and exit. During play the launcher follows the
destination supplied by the mission script.

In a direct session the window writes script checkpoints under the
private run directory printed at launch. To continue, pass the previous
run directory name to `--resume` with the same `--output` and map.
For example, add `--resume campaign-abc12345` using your run's name.
The new process checks the local archives, replays recorded controls,
compares the restored state and resumes only on an exact match.
Later checkpoints go into the new run directory. Keep both runs private.
For a launcher save, use Continue with the same player folder instead.
A launcher save includes campaign progress that a direct run cannot load.
See [Campaign checkpoints](save.md) for the format and the separate
headless progression tool.

The launch script creates a private home under the output directory.
Use `--menu --check` for a silent tour of the campaign, chapter, level,
difficulty, pause and restart panels. It exercises mouse and keyboard
selection without starting or restarting a mission. Use `--check-profile`
for a separate disposable profile. It waits for the opening film to finish,
plays the Moscow check and verifies pause and checkpoint replay. It saves
a copy through Pause, changes the forward key, subtitles and Battle detail, switches
difficulty, then restores the copy with those settings in a fresh process.
It opens credits and checks that restart clears the checkpoint. Use `--check` alone
for a silent Moscow route. On macOS check the shader log with
`tools/macos/game_window.py check --output output/campaign-run LOG`.

* The Moscow test sends local SDL input, follows the opening, picks up
  the rifle, aims, fires, reloads, switches weapons and returns to the
  range. It saves two game frames. Add `--record` for a sequence sampled
  every four simulation ticks. Keep the sequence and logs private.
* `--check --loadout` uses a separate test script with a rifle, a frag
  grenade and a smoke grenade on the same map. It tests both throws and
  fuses independently of the supplies in the stock opening.
* `--check --training FILE` continues the built-in route after the mouse
  prompt. Supply up to 1,024 lines of `tick dx dy keys` in tick order
  between 1243 and 30000. Mouse deltas are in tenths of a degree. Keys
  stay held until the next row. Use lower-case movement and action keys,
  with `v` and `j` for left and right lean,
  `x` for jump, `f` for fire, `h` for aim and `.` for release. Include `p`
  on a row to capture one additional frame after applying that input.
  The trace feeds the local SDL queue. The simulation runs every tick,
  with less frequent rendering between captures, menus and active effects.
  To replay just the controls after a checkpoint, add `--resume RUN` and
  supply a trace starting at its saved tick. Repeat the held buttons on
  the first row and include at least two captures. The saved prefix is
  verified before the first new input.
* On a presentation, `--check` advances the script or film to the end
  and draws at one-second intervals. Add `--skip` to request a skip at
  tick 50. Ordinary playback draws every simulation tick.
  Presentation checks open no audio device. They run the native mixer
  into memory and report the output frame count and peak each tick.
  Compare the start of each `Picture` interval with the preceding
  `Audio` playback position. The campaign driver submits a short
  buffer when no complete block remains and the mixer has room.
  At natural EOF the final mix interval runs before the channel is
  released. A skip stops the channel immediately. Compare played
  milliseconds with the file's audio sample count, since some films
  have silent pictures after the last audio packet.
  Dialogue and slideshow captions follow the selected sound alias and
  its duration. A new line replaces the previous one. Opening objectives
  or a training prompt temporarily hides the dialogue.

The driver streams a catalogue of local scripts and entity fields to the
client. The VM library owns the level and isolates its private compiler
state from the renderer. The player advances movers, traces collision and
queues contacts. The VM delivers those events and resumes waits before
the host publishes each frame. The sweep uses the same VM calls with
a stationary player. The scripted cast shares soldiers with the
[navigation module](navigation.md). The window renders body, head,
hat and weapon together and plays the requested clips and voice cues.
The script host handles timed and notification waits, including those
for a sound to finish. A stopped root script leaves the world available
to explore. Scripted actors can drop a weapon as a pickup. A fresh
primary weapon with a fixed positive drop count uses that supply,
loading the clip first. A swapped gun keeps its remaining rounds.
Variable drop counts still use the starting supply as an estimate.
The window also runs [vehicle routes and mounted guns](vehicles.md).

The Moscow route covers the firing range, the obstacle course, the
basement, the ladder and the smoke crossing. At the street gate the
mission waits for the deaths of three defenders. Watch for soldiers
behind the halftrack as you cross. Friendly fire can end the mission.

After the grenade at the sandbags, turn right from the gate and follow
the route through the two ruined houses. Approach the marked launcher
from the courtyard. Press E at the prompt and move back before the
timer runs out. The script selects the next mission. Local awards for
a completed stage are listed in `awards.txt` in its run directory.

### Reactive input check

With the same native test build, shader setup and private output directory,
run a live stage for up to 2,500 ticks.

```sh
python3 -B tools/campaign/play.py --check --map cityhall --drive 2500 \
  --client output/campaign-window/campaign_client --data "$GAME" --output output/campaign-run
```

This is a test of the window program. It uses its own SDL queue, keeps
the mixer silent and stops at death, a transition or the given absolute
tick (1 to 72,000). Reaching the limit is a successful observation only.
Look for `objective-state ... done` or `Campaign transition` in the log
before claiming progress. The test never continues after a death.
For Moscow, `--training FILE` can play an existing input prefix. The
driver takes over one tick after the last row. A verified `--resume`
is a separate leg and must be reported as such.

`--headless` runs the same client with SDL events and no video device.
It keeps the 1280×720 camera, model bones, collision, sound timing and
local input. It skips skins, drawing, visual effects and screenshots.
Use it to explore routes, then repeat with drawing for picture evidence.
Like `--sparse`, it requires `--check --drive`. Choose one or the other.

Normal play lets the interpreter recover from nonterminal script errors.
For example, picking from an empty list yields undefined and an invalid
node order leaves the soldier's current order intact. Each distinct error
at a call site is logged once with the script location and tick. Terminal
errors, missing bindings and host failures still stop the mission.
Tests and sweeps are strict by default. Use `--play-errors` with `--check`
to exercise normal recovery, including in a session.

Live play samples mouse movement for each picture. Scripts, saved input,
sound scheduling and movement still advance in 50 ms steps. The launcher
passes the active loadout's frame cap and vertical sync through
`COD2_CAMPAIGN_MAXFPS` (0 through 1000, zero for no cap) and
`COD2_CAMPAIGN_SWAP_INTERVAL` (0 or 1). Checks ignore these values.

For a presentation check, repeat a seeded Moscow window drive of 600
ticks with `COD2_CAMPAIGN_THREE_PICTURES=1`. The client logs three
`Picture` rows per step at offsets 17, 33 and 50 ms. The final eye
position should match the tick. The other two divide ordinary movement
into thirds. A camera cut holds the new position. Compare the sound,
hit and input rows with the original drive. Capture requests occur on
the final picture only. This check is separate from the usual sparse
recording and screenshot checks. The `campaign_picture_test` target
compares 600 commands with and without intermediate pictures.

Use `--drive-seed 1` with `--check --drive` to repeat the client's random
sequence on the same build. Pitch variation and busy channels can change
when the script receives a sound completion. Seeded drives advance the
offline mixer and its channel clock by one simulation interval each
tick. They wait for streamed audio to decode before mixing that interval.
Live play still uses the system clock. The seed is an
unsigned 32-bit integer. Without it the client seeds from the clock.
The mission and soldier simulations keep their own seeds. Repeating a
seed does not restore a saved position or guarantee identical play
across different builds.

Add `--protect-squad` to a direct `--check --drive` run to test regrouping
with surviving allies. Allied soldiers still block shots and take damage
ordered by the script. Combat cannot hurt them. The player and enemies
remain vulnerable. The log shows the slots returned by each allies-only
AI query and the orders given to allies. This option is off in normal play
and is not stored in a save.

By default the driver follows the compass bearing through the path graph.
It projects the bearing 768 units ahead. A change of more than 256 units
in that direction vector prompts a new route. Walking around an obstacle
with a steady bearing keeps the current route.
If 64 uninterrupted steps gain less than 128 units, it tries another
path around the current node. These are estimates for the test driver.
It can use a door or plant a charge when the use hint appears. It backs
away after planting. On foot the health overlay and cover warning make
it back up, duck and stay low. At a mounted gun it keeps aiming and
firing through the warning. A sighting needs a rendered enemy uniform inside
the current view, a clear line through the map and static models, enough
visibility through fog and smoke, and an unobstructed ray to the animated
body. The driver clips that ray at the first bullet obstruction, even
when the visibility mask lets the camera see past it. Through a scope
it checks only the inner 90% of the lens diameter,
an estimate to keep the dark rim out of the scan. Under fire it also
checks eight units either side of the centre at five heights. These
estimated shoulder positions still require a hit on the visible pose.
It can miss a moving soldier or one partly behind cover. It cannot
identify unrecognized uniforms. The driver holds fire when a soldier's
body animation shows surrender. The soldier still blocks shots aimed
at anyone behind him. The driver uses neither an enemy's
remaining health nor the directions of unseen attacks.
If three rounds leave a soldier in the same part of the sight, the
driver steps sideways to try another angle. The two-degree tolerance,
40-tick sighting gap and ten steps are estimates for testing on foot.
On foot, mouse turns start from the view after movement limits, including
the restricted turn when prone. A mounted gun keeps its requested aim
while the barrel catches up. A tank scans for visible guns and armour
out to the fog and sight limits. It passes over targets screened by
another visible vehicle. The driver estimates a 112-unit radius around
the moving hull and checks from 16 units below it to 104 above it
to allow for the lower barrel and uneven ground. For automatic shots
the driver waits for the barrel to point within an estimated 48 units
horizontally and 36 vertically. From 1,200 units out it aims 36 units
high to account for the difference between the sight and muzzle.

When the damage warning is visible and the target has disappeared,
the driver stays prone unless the view turns less than one degree in
five ticks. After the warning clears it can briefly crouch to speed up
a turn that covered less than half the requested angle in five ticks.
These thresholds are test control estimates. To inspect shot
timing, set `COD2_CAMPAIGN_COMBAT=1`. The client logs the requested
recovery and next eligible tick, weapon curve at the target's range,
script multiplier, miss decision and successful grenade releases.

For a known route, give `--route FILE` a private text file. Use up to
1024 instructions, with `#` for comments. These are control instructions only.

* `via SLOT KEYS` walks directly to a node in the installed graph.
  A marker above the player can count as reached within the estimated
  240-unit approach range if a standing hull has a clear path up to it.
  Automatic routes keep the usual height check on ladder and vault links.
* `go X Y Z RADIUS KEYS` approaches a point on foot. Use the player's
  feet, as printed in the Drive lines. Radius is horizontal, from 1 to 256.
  At a plain `go` or `via` turn, the driver releases forward if momentum
  carries it around the mark. The estimated thresholds are 64 units of
  range, three units per step and a turn over 60 degrees.
  On foot, append `YAW PITCH` to `go`, `via`, `path` or `compass` to watch
  a direction while walking. For example, `go 982 1212 294 18 c 95 -8`
  watches the upper landing during a crouched approach. Leave out
  W, A, S and D in this form. The driver picks the keyboard direction
  that keeps the view within 22.5 degrees of the requested yaw while
  moving toward the mark. A blocked walk returns to forward steering
  for the usual detour. The view applies only to that instruction.
  For example, `compass 1570 170 -4` watches the street while following
  the compass until tick 1570. Automatic paths still face ladders and
  vaults and keep any crouch or prone stance required by the link.
* `path X Y Z RADIUS` walks toward a fixed point on foot, using the
  same path graph as compass steering to go around obstacles. The
  arrival check is the same as for `go`. The point stays fixed during
  combat and detours. Check the route for hazards such as minefields.
* `look TICKS YAW PITCH KEYS` faces a direction and holds controls for
  the given number of input ticks. A negative pitch looks up.
* `move TICKS YAW KEYS` keeps moving on foot even under fire. It holds
  the current pitch and uses only movement, jump and stance keys.
  For example, `move 30 40 s` backs away instead of stopping to shoot.
  After a timed compass leg it starts at the deadline, even when
  taking cover. Menus, frozen controls and mounted guns take priority.
* `watch TICKS PITCH KEYS` looks along the compass bearing at a fixed
  pitch. Use `h` to watch through a scope. When an objective has several
  dots and no main position, scan them in turn every five seconds.
  Without a dot the player waits in place. Only a visible target can
  prompt gunfire.
* `aim TICKS X Y Z KEYS` turns from the current camera toward a fixed
  point. Use `h` to settle the sight and `hf` to shoot at a stationary
  prop on foot. On a mounted gun the test player keeps aiming at the
  point while other soldiers are in view. Each tick uses ordinary mouse
  and key input. The driver holds fire while a soldier crosses the line
  to the point. The timer keeps running. Movement and weapon spread can
  still spoil a shot.
* `compass UNTIL` follows the compass through the path graph until the
  specified mission tick (1 to 72000). Combat counts toward this deadline.
  The next leg starts when the driver is free to move again.
* `compass plant` follows the compass until the driver presses Use at
  a Plant prompt. Use this to plan an escape from a moving tank.
  The input alone does not confirm that the charge went off.
* `fire auto` lets the driver hold the trigger on automatic bullet
  weapons while engaging a visible soldier on foot. Semi-automatic
  and bolt-action weapons still get a fresh press every three ticks.
  Use `fire tap` to restore that default for all weapons. Both settings
  apply to the following instructions until changed.
* `sight HEIGHT` asks the driver on foot to try a particular height
  first when aiming at a visible soldier. It applies to subsequent legs
  and takes no time. Use 1 to 72 units above the model origin, or
  `sight 0` to restore the usual scan. The origin can be above ground.
  The point must pass the usual view, visibility and weapon traces.
  If it is hidden the driver tries the usual points.
* `sight face` asks the driver on foot to aim below a visible helmet.
  It tries three-unit steps down to 12 units, estimated for this test.
  It only moves the sight to a visible head or neck on the same soldier.
  A helmet above cover remains a target if nothing below it is visible.
  Use `sight 0` or a numeric height to leave this mode.

Use `.` for no extra keys, `c` for crouch, `z` for prone and `x` to jump.
Use `l` for binoculars and `f` to mark a target through them.
Other controls use the training letters. The driver fires at visible
opponents. A timed `look` can also hold `f` to lay down covering fire
in a chosen direction, for example across a window.

In the tank the driver checks the visible Panzer II and Flak 88 models
near their centre, estimated at 36 units above the model origin. It
keeps steering toward the moving formation marker while aiming and
firing off to the side. It follows updated objective dots and reverses
around obstacles. It also backs up if 14 successive pivot commands
leave the heading unchanged. For a visible gun or tank it uses estimated braking
and retreat distances of 1,200 and 480 units to leave room for a blast.
The recovery timing and steering thresholds are test choices.
Except during a `move`, combat pauses a leg and keeps its crouch or
prone stance while firing. The driver holds the requested stance
when pressing Use and stays low to reload. This keeps the player
behind the lip of a trench while deploying smoke.
Compass navigation resumes after the last leg.
The steering distances, aim samples, fire cadence, fog threshold, recovery
and withdrawal delays are test choices. They do not set game rules.

### Following the campaign in one window session

Use the same client and private output with `--check --session DIR --skill 0`
to choose New Game on Recruit from the menu. Omit the skill to choose
Resume Game. Add `--map NAME` with a skill to choose an unlocked mission
from the list. Use the menu's target name, which can be a briefing.
This check uses `session-profile`, separate from normal play. The menu,
briefings and missions run in successive client processes under one
controller. A stage can only advance through its normal handoff.

Put a private `NAME.route` in DIR for each playable stage. An empty file
uses the compass. Supply `moscow.training` for the opening training input.
After a checkpoint use `NAME-TICK.route` with controls from that tick
onward. A missing input file stops the check and leaves Resume Game
available. A death retries the last confirmed checkpoint up to three
times per stage. The log reports verified restores separately from fresh
starts. A tick limit (`--drive`, default 72000 per stage), a locked choice
or an early return to the menu fails the check. After the credits, the
check reopens the main menu, verifies that Resume is disabled and visits
the difficulty screen for every mission in all ten chapters. It backs
out without starting another mission. Use `--sparse` to draw fewer
mission frames. A drive logs each scripted camera cut and requests the
first view after the cut if the previous capture has finished.

On death the windowed session draws the failure panel and chooses Retry,
or Restart before the first checkpoint. To test a different row, set
`COD2_CAMPAIGN_FAILURE_CHOICE` to `retry`, `restart`, `difficulty` (Hardened),
`mission` (the first mission on Regular), `load` (last checkpoint), `menu`
or `quit`. Use a disposable session for these checks. Confirmed changes
replace progress, and returning early or choosing a missing row stops the
check. The three-retry limit includes restarts and selections from this
panel.

Use `--sparse` to draw only requested frames while exploring routes.
Movement, scripts, weapon traces and sound scheduling still run every
tick. Skipped particle bursts and animation draws make these captures
unsuitable for visual comparisons. Leave it off for visual checks.
The renderer can take more than one frame to save a capture. Use the
tick printed after `Wrote screenshots/...` to locate the saved view.

### Script variable lifetime

Set `COD2_CAMPAIGN_VARIABLES=1` for one stderr line per 500 completed
ticks. Compare the same input and build. `used` counts occupied VM slots.
The other columns overlap. For example, `deadFields` is part of `fields`,
a notify list also uses arrays, and `interned` counts the separate string
table. A wait can be legitimate for the rest of the mission. Compare its
owner and the events still due before treating it as a leak.

The aiming code remembers an enemy's host generation. This keeps a
reused slot distinct without holding the enemy alive through a reference
back from its attacker.

A spawner's previous waittill output may be an entity. On suspension the
campaign worker drops that reference only for slots the interpreter will
unconditionally replace or clear at resume. Match arguments stay intact.
Once per second the worker checks hidden soldier bodies after queued
deaths and animation callbacks. An idle or talking loop without any
notification can end with the hidden body. The interval is an estimate. A script
reference, external listener, timer, link or pending sound keeps the body
alive. A field pointing back to the soldier, directly or through a
struct held only by that field, cannot expose it to another script.
A shared event struct still keeps its owner alive. When only these
private references, the entity registry and isolated self-waits remain,
the worker removes the host generation and queues the ordinary VM entity
free. The next script clock step cancels the waits and frees the fields.
