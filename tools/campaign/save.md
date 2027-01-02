# Campaign checkpoints and menus

Use the opt-in [headless build](README.md) and a private test home. These
tools read the player's numbered archives in place. They never install a
launcher entry, open a window or use the multiplayer profile. The campaign
window has a separate entry point. The commands below run the simulation
in a fresh worker for each invocation.

## Try a checkpoint

Set `GAME` to the folder containing `main/`. From the repository root, run

```sh
BUILD=output/campaign
PROFILE=output/campaign-profile
python3 -B tools/campaign/progress.py "$BUILD" "$GAME" "$PROFILE" status
python3 -B tools/campaign/progress.py "$BUILD" "$GAME" "$PROFILE" new --skill 3 --route '...' --checkpoint 2
python3 -B tools/campaign/progress.py "$BUILD" "$GAME" "$PROFILE" restart --route '.k'
python3 -B tools/campaign/progress.py "$BUILD" "$GAME" "$PROFILE" continue --route '.wjl.e..'
```

The example starts on Veteran, saves during the opening presentation,
restarts at tick 2, skips the film and continues into the first map.
The headless tool handles transition requests without playing movies or
audio. Use `select --mission NAME --skill N` to replay an unlocked entry
from `status`. Use `credits` to visit the credits without replacing
Continue. The menu reader uses the game's parser, preprocessor and
in-memory UI test services. It returns names, localization keys and
actions. The driver accepts the known campaign choices only. It never
runs command strings from a menu. The `prompts` command lists the training
menu choices, localization keys, script responses and whether a choice
toggles mouse pitch. It does not change the player's mouse settings.

Each command in a route consumes 50 ms. Use `wasd` to move, `jl` to turn,
`c` to crouch, `p` for prone, `x` to jump, `e` to use and `.` to wait.
Use `|` to spend a step paused and `k` to press fire and skip a briefing.
At a training prompt, answer with `y` or `n`. The difficulty prompt uses
`1` through `4` in order from Recruit to Veteran. These choices come from
the local game menus. The profile keeps both the starting skill for replay
and the chosen difficulty for the next mission.
By default scripts request saves. A positive `--checkpoint` selects an
absolute tick for a diagnostic save. An empty route just opens the stage
or restores the checkpoint. Input since the start of the map is limited
to 72,000 simulation ticks.

The four skill numbers run from Recruit (0) through Regular (1) and
Hardened (2) to Veteran (3). A new game keeps earned unlocks. The chapter
order and prerequisites come from the campaign script. Selection follows
the separate order in the menu definitions. Each level keeps its best
completed difficulty. Failure leaves the previous checkpoint and ranks
alone. Only a completion event advances the campaign. A request to change
maps after a briefing does not award completion of the following level.

## What is stored

The private directory `campaign-local/` under the chosen home holds
`current.sp` and the last intact generation in `previous.sp`. These files
are specific to this tool. No other save formats are opened or converted.
Keep them private, since they contain strings and state from local game
files. Each update writes and syncs a complete temporary file in the same
directory, preserves the old generation, then renames the new file into
place. The profile, checkpoint and input history change together.
The game menu can still open the four slots when the active save is
damaged, uses a different format or belongs to different game files.
Before a new game or slot can replace that save, the worker preserves it
as `saved-YYYYMMDD-HHMMSS-NN.sp` in the same folder (UTC). If that
fails, the active save stays in place and the action stops.

In the development tools, use `recover` to replace the active save with the
previous generation. This rolls back the private profile together with
its checkpoint. The tool verifies that generation in a fresh worker
before writing anything and keeps the backup intact.

The native window can keep four additional copies under `slot-1` through
`slot-4` in the same profile. Each uses the atomic writer and the same
content, version and integrity checks as Continue. Save uses the published
input prefix, excluding later play and unconfirmed requests. Load uses
the selected copy's original progress to reconstruct the mission. After
verification it publishes that snapshot to the active profile, including
the ranks at the time of saving. The selected copy stays intact. Campaign
options are stored separately and survive a load.

Battle detail defaults to Full. The desktop controller accepts version 1
options as Full and version 2 with a final 0 or 1 for the preferred preset.
For Reduced, the window reads the 13 named mission switches from the
`Radeon 7*` row in the mounted `configure.csv`. The row is selected by
name regardless of the graphics hardware. Missing, duplicate or invalid
values leave the game on Full.

Full keeps the original 52-byte profile record. A Reduced checkpoint adds
the three bytes `BD1`, 13 ASCII digits in the order defined in `detail.h`
and a terminating zero. Only 0 and 1 are valid digits. The window and the
checkpoint worker use the saved values during replay. Loading a slot keeps
the current preference for future missions. Starting a new mission or
restarting the current one reads the preference again.

Collision queries use a counter and a stamp on each partition, edge and
vertex. The campaign clears them together at map load, before the first
input and at script checkpoints, including during replay. Camera and
test player queries use separate stamps because replay skips those
queries. A checkpoint made before this change can fail verification if
the old query order affected a move. Start that mission again in this case.

Version 35 leaves the number of rendered bullet marks out of the replay
check. The same shots can leave different numbers of marks with and without
a window. Shots and projectiles are still checked. Start fresh after version 34.

Version 34 stores the mission switch for player protection from blast damage
and whether an actor reached a node before a listener was waiting. A new
order or leaving the goal cancels that pending event. Each version 33
branch recorded only one of these changes. Start fresh after either one.

Version 32 stores the player and soldier threat biases used to rank visible targets.
Start fresh after either branch that used version 31.

Version 31 stores 128 sound slots and their per-tick playback delays.
The landing at Pointe du Hoc exceeded 64 overlapping cues. The new
capacity is an estimate. Start fresh after a build with 64 slots.

Version 30 records the six aim and recoil clips chosen for a soldier
and the independent pose and clock of an attached mortar. Start fresh
after a build that saved only the aim and recoil clips.
Version 29 combines the campaign combat and mission call branches. Direct
starts read empty difficulty slots from the same fallback as the window.
The earlier mission call build also used 27 with a different settings table.
Start a new game when moving from either branch.
Version 28 records whether a parked vehicle is below its first waypoint.
Version 27 stores projectile ownership, pain animation weight, weapon and hit location.
Version 26 keeps a checked grenade trajectory until its animation releases it.
Version 25 stores the second hand model and attachment tags.
Version 24 stores the directional aim blend and its two companion clips.
Version 23 stores the collision contents of each world body.
Version 22 records when each objective ring expires.
Version 21 stores the sunlight override and its three color channels.
Version 20 saves the view kick, active shock profile, timing and reverb ownership.
Version 19 saves the player’s health shield.
Version 18 includes the tracer ring and its playback clock.
Version 17 records active rumble sources, start ticks and loop mode.
Version 16 saves simultaneous objectives and their indexed compass points.
Version 15 includes the four active camera shakes. Their phase follows the
simulation clock and stays independent of the number of frames drawn.
Version 14 includes scripted collision changes for actors.
Version 13 reserves two bits in the saved player control mask for the
stand restriction and pending camera cut. Local inputs can include lean.
Version 12 includes spatial sound blends, vehicle suspension impulses,
vehicle and turret state, the current stance and control restrictions, cover
chain and volume references, traversal state, HUD timing, room effects,
music requests, master voice priority, deferred save IDs and damage event fields.
A script can stage one finished tick with `savegamenocommit`. Only a matching
`commitsave` publishes that snapshot and its input prefix. A newer request
supersedes the previous candidate. Before the first request, a save-capable
session reports no prior failure to the autosave script. Once a request
exists, only a successful stage or write confirms it. Reloading a confirmed
candidate suppresses the delayed second write. The native journal also stores the mixer delay
in ticks for each new sound with a completion event. Replay checks that
the same slots are waiting, then applies their delays silently.
The window uses the same
checkpoint routines with a dedicated run directory. Its starting skill
and input history belong to one stage. The profile tool tracks unlocks
and chapter order separately.

The file has an eight-byte signature, little-endian version, bounded map
name, 32-byte content identity, three section sizes, the sections and a
CRC-32 over all preceding bytes. The profile driver hashes the archive
inventory including member names, uncompressed sizes and CRCs with SHA-256.
The standalone replay check hashes the BSP and exact script input stream.
The maximum total file size is 48 MiB. The checksum detects damage and
does not authenticate files.

The state section uses ordered logical field tables. Bump the version
when their encoding changes. Entities retain slot and generation. Script
variables, strings, thread locals, wait stacks, code offsets, clocks,
random seed, motion, inventory, player, HUD and objectives are captured
at a finished tick. When a BSP is present, the worker also registers the
soldier module's spawners, squad, orders and pending events, path claims,
hazards and brush state. The geometry is rebuilt from the same local map.
No engine address or padded struct is a disk format.
The end of map initialization is tick zero. Some movies have only this
one waiting frame.

The VM has process-global state. Restore compiles the trusted local
sources in a new worker, replays the bounded input history without
publishing frames or writing saves, then compares the full canonical
state byte for byte. Only a match can continue. This also rebuilds
allocator internals and links through the normal game code. The loader
never applies arbitrary saved instructions, IDs or offsets to live
memory. Restore time grows with elapsed mission time. A mismatch fails
the candidate and leaves any existing worker alone.

## Native integration

The optional native target links the same checkpoint functions as the
headless worker. Include `save_input.h` after the engine types. Call
`SpConfigureSave` before mission startup and supply the same verified map,
content identity and profile section for writing and reading. Record
`SpLocalInput` with `SpRecordInput` once per simulation tick, starting at
one. Collect controls before movement and finish the record after sound scheduling. Use the catalogue slot and the index of
the chosen reply. Rebuild engine weapon indices locally. `committed`
reports the preceding tick's acknowledgment. Zero means no action, one
means publication or restoration and two means an in-memory capture.

After freezing the frame, consume `SpCheckpointRequested`. On a request,
use `SpStageCheckpoint` for a deferred capture and `SpFinishCheckpoint`
for a publish request. Capture confirms that the image is in memory.
Only successful publication confirms the write. On a fresh load, check `SpReadSave` and
`SpCheckInputs` before starting the candidate. Consume opening and later
requests at the same boundaries. Use `SpReadInput` and the normal control
handlers to advance each tick. For an acknowledged request in the journal,
replay `SpCheckpointStaged` or `SpCheckpointCommitted` before the next
tick without writing another file. Only activate the candidate if `SpVerifyCheckpoint` succeeds.
The example worker in `save_worker.c` drives this lifecycle. The window
event loop belongs to the native client.

## Verification

```sh
ctest --test-dir "$BUILD" --output-on-failure
python3 -B tools/campaign/progress_stock.py "$BUILD" "$GAME"
python3 -B tools/campaign/save_sweep.py "$BUILD" "$GAME" > "$BUILD/checkpoints.jsonl"
```

The menu check reads the real main, difficulty and selection files,
restarts the opening briefing and skips all eleven presentations. It
feeds completion events for gameplay and credits directly to the
progression controller to check all stages and replay choices.
Those events test the controller independently of playthroughs.

The replay sweep compares a control process, a process that publishes
a checkpoint and a third process that loads it. It checks every later
state and event digest and the script output between frames. Each record
includes the number of archived waits, the first mission stop, the count and first cause of blocked child threads, and
how many compared ticks had a live VM. A stopped VM can still have
suspended children while the player and world keep moving. Add
`--require-live` to fail on such stops. Use `--map NAME --scripted` to
require an authored save and at least one following tick in a 100-tick
run. The separate `--fixture` run uses the installed geometry and entity
records with a synthetic script on each map. It requires a timer, a
notification and a moving platform to resume and reach a transition.
On Moscow the fixture also saves between a soldier health change and the
next tick's death notification with an active hazard. Its rows are
explicitly marked `fixture`. They measure the VM and map integration independently of the installed mission scripts.

The data-free tests cover timers, notifications, cancellation,
a moving parent, slot reuse, fades, objectives, inventory, pause, failure,
damaged saves and branch unlocks.
