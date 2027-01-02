# Campaign script checks

The probe reads the installed archives in place. Do not copy the resulting
catalogue into a source release. It includes local asset names, sound
metadata, model transforms, animation notes and script input.

## Checking all threads

Run this against a [headless build](README.md) with the local data root in
`DATA`. Run the test from the checkout used to build the worker. They share
a private input format.

```sh
python3 -B tools/campaign/sweep.py --build "$BUILD" --data "$DATA" \
    --expect 39 --check --require-wait --ticks 600 --require-live > opening.jsonl
```

At 20 ticks per second this observes 30 seconds in each level. The host
keeps advancing if the entry function returns, or if all remaining
threads wait for an event. A normal return from a film is valid. A stopped
fork, early exit or fatal worker error fails the check. A level can kill a
stationary player before the end of this window. A live VM does not
establish player survival or progress.

## Reading the results

* `script.tick` measures simulated time. `script.result` is the state of
  the entry thread. `script.blocked` contains independent stopped threads,
  including the offending call and tick.
* Set `COD2_CAMPAIGN_WAITS=1` for script locations at waits. Use
  `COD2_CAMPAIGN_TRACE=1` for movement and attachment diagnostics. Keep
  traces private. A missing tag still stops the caller when neither the
  body nor its attached weapon supplies a transform.
* The [checkpoint format](save.md) stores ongoing effects and controls.
  Replaying the same local input recreates the read-only tables. A
  checkpoint from a different format must be rejected.

## Checking a shot against the map

The native window links the installed static models after loading the map.
Point traces for shots and sight check their collision triangles between
the world and moving brush passes. Player movement still uses the map
hulls. The headless script worker loads only the BSP and cannot verify
a shot against a static prop.

For a reproducible check, set `COD2_CAMPAIGN_SHOT_RAY` to six space-separated
numbers (start and end in world units) for a silent `play.py --check` run.
It logs the first obstruction at map start, before any player input or
character hit tests. It does not fire a weapon or affect the driver.
In Moscow, a recorded yard shot at tick 9342 ran from
`-806.56 -1223.41 111.93` to `-149.718781 -1194.731693 60.186226`.
The snow-covered truck has a solid surface at 166.023 units. The native
trace stops at 165.897 after its contact offset, with contents 1 and
surface flags 0xd00000. The soldier was 659.5 units away. This verifies
the map and model collision data. Any additional penetration rules of
the original executable remain unverified.

For `bullettrace`, the `surfacetype` field uses the same material names
as vehicle terrain checks. A miss, a ray starting in solid or an unknown
material gives `default`. The artillery spotter checks this field before
accepting the position.

At 100 ms an unlinked, stationary map weapon settles on the first
surface below it. The suspended flag (bit 0) keeps its authored pose.
A trace starting in solid retries 15 units lower with the same end
point. A second solid start removes the item. On a hit, the weapon
lies on its side along the surface. This step leaves weapons created
during play alone.

## Approximations and unknown original values

* When both primary slots are occupied, the player exchanges the
  selected weapon for the pickup. The pickup listener receives the
  player and the displaced gun with its clip and reserve. Linked
  pickups keep their pose so Beltot can attach the gun to the truck.
  For loose guns we estimate a drop one unit above the player's feet
  and use the same 45 degree cone as a scripted handoff to pick them
  back up. The original placement and pickup angle are unverified.

* A soldier hull struck before the scenery reports `flesh`. This is an
  estimate. The trace does not distinguish clothing or equipment.

* A moving vehicle enters a vehicle-enabled brush (observed flag 16)
  when the swept bounds cross it from outside. This uses a yaw-aligned
  hull expanded into world axes or the wreck collision fallback. The
  precise original bounds, flag combinations, roll and pitch are unknown.
* The headless sound clock uses the first matching alias variant, English
  when installed or the first available locale, and the nominal PCM byte
  rate. It rounds up to whole ticks. Variant choice, pitch and precise
  mixer timing may differ. The window uses the native mixer.
* Sight uses the local sight and bullet collision masks, with an optional
  character pass. Sight-blocking particle groups use the first size and
  opacity curves sampled at 17 points, midpoint delay and lifetime, and a
  sphere centered at the emission point. Random particle motion, looping
  emitters and exact per-particle coverage remain unmeasured. The sight
  threshold is provisional.
* The weapon and hand use their composed bind transforms. The script
  worker has no animated skeleton. Authored note tracks still advance at
  the clip rate. The muzzle may differ from its rendered position.
* For touch volumes we infer the low three spawn flags from team-specific
  map encounters. Bits 1, 2 and 4 select Axis, Allies and neutral actors.
  Bit 8 excludes the player. A soldier entering a brush uses the standing
  hull. A radius checks the feet. This samples the two ends of the step
  and can miss a crossing that starts and ends outside a thin volume.
* In the native client, script models with an active clip report their
  animated tag positions and angles, even outside the camera view.
  Changing the model updates the displayed body and its joints while
  the clip keeps its place. A brush linked to such a joint follows its
  rotation and translation, including the offset supplied at attachment.
  A completed prop clip holds its final pose until cleared or replaced.
  This keeps the collision panel aligned with the open Breakout barn door.
  The script worker without a model sampler uses the bind pose. The
  native client samples the joint even in windowless checks.
* An actor’s `lookforward` uses current pitch and yaw. This estimates
  the gaze from the actor pose without a separate eye or head transform.
* The combat host starts the installed anti-tank firing routine when a
  soldier reaches a scripted firing position. The script owns sight,
  delays, the shot and the following orders. The native aim blend uses
  the stance eye heights, with estimated full elevation at 45 degrees
  and an estimated turn time of one second for a half turn. The pose
  changes at once. The script limits the resulting wait. The aim parent
  and stance groups share one weight. Recoil uses the same elevation.
* Camera shake and tracer motion use this client's existing conventions.
  Rumble uses the stronger channel for view feedback. There is no physical
  controller output. Shell shock uses profile times for a blur envelope,
  kick, reverb and mouse response. The blur scale, kick phase and exact
  sound mix are estimates.
* The shield leaves one point of health on a lethal hit from above one
  point. The original threshold and recovery interval are unknown.
  Scripted kills can explicitly disable the shield.
* Script damage uses whole points. The rounding rule for fractional
  hits is an estimate. Truncate toward zero and send no damage event
  for a hit below one point. This includes a mortar near miss on Hill
  400 when the player has one point left.
* The current objectives follow this tree’s `Scr_Objective_Current`
  as an estimate. A selection can contain several tasks and can reuse
  a finished slot. Adding a task as current also shows it on the HUD.
  Treat a zero position as clearing the primary compass point, as with
  the indexed points. At Pointe du Hoc this leaves the four gun markers
  after the squad finds the guns. Bergstein clears the initial house
  through indexed slot zero before adding the next house. The host
  treats that clear as removing the primary vector only when slot zero
  has no explicit marker. This precedence is an estimate.
* Each objective can have 32 extra marker slots. Selecting a new current
  objective or calling `objective_ring` starts a ten-second pulse. A primary
  marker keeps the compass visible through that pulse, then the eight-second
  compass timer runs. The one-second interval between rings is an estimate.
* The player can reach a `trigger_use` brush with a clear line from the
  eye to its centre. The 128-unit range, view preference, 96-unit vertical
  search and solid trace come from this tree's `Player_GetUseList`.
  These are estimates for single player. A `trigger_use_touch` still
  requires physical contact. Each press operates one target, chosen
  the same way as the on-screen prompt. A living, visible soldier with
  a hint and `useable` set can offer an item. Estimate the handoff point
  at the centre of a standing hull, 36 units above the feet.
* `settimer` displays the remaining time next to the HUD label. It uses
  the saved clock end tick, rounds up to whole seconds and holds at zero.
  Replacing the text or shader cancels the countdown.
* A `trigger_multiple` checks contact every player frame, following
  `G_TouchTriggers` and `Touch_Multi` in this tree. This is an estimate
  for single player. An objective can start listening while the player
  is already inside, after the last defender falls. Flag 8 excludes
  the player. For brush triggers, estimate the three actor bits from
  the local trigger contents and the maps' team-specific listeners.
  Bits 1, 2 and 4 admit Axis, Allied and neutral soldiers respectively.
  Use the living actor's pose and pass that actor to the listener.
  When several actors touch one trigger in a tick, deliver one contact
  per script pass as in `G_RunFrame`. The listener can wait again between
  contacts without advancing the clock.
  A soldier starts with Use disabled. `HINT_NONE` leaves custom text
  available without an icon. Other cursor icons remain unsupported.
* A radius trigger also checks each frame. Flag 16 or an explicit
  nonpositive wait makes it fire once. Friendly chains report entry only.
* For scripted shots the probe uses the installed minimum spread and
  damage ranges. Deliberate misses pass 32 units to either side of the
  firing line, or 48 for a prone target. These offsets are estimates.
* Estimate suppression from a bullet passing within 64 units of the
  centre of a hostile soldier's current stance. Require a clear path
  from the closest point on the flight to the soldier. A shot stopped
  short, a visibility query or a friendly round does not count. Use
  the script's positive `suppressionwait` in seconds as the duration
  for `issuppressed()`. This duration rule is also an estimate.
  The original spread distribution and miss rate are unknown.
  We interpret `setstablemissile(true)` as removing spread from a
  scripted shot with a projectile model. The ray still starts at the
  muzzle and checks intervening bodies and geometry. Clearing the
  flag restores spread. The exact rocket trajectory remains unverified.
  The squad follows reachable points
  relative to the player. Its search interval and spacing are estimates.
* On staged soldiers the upper clip supplies the note clock for the
  three aiming directions. Their weights are applied on each draw.
  The original blend curves and tree masks are unknown. The landing
  and armored car cameras interpolate the view and feet joints at the
  script clock, with or without a separate origin joint. They hold the
  final sample through the pause between clips. Other animated
  attachments still use their bind pose. The attachment
  queries enumerate head, hat, weapon and second hand in rig order.
* A grenade flight advances in 50 ms steps. The original launch
  calculation, release offset and bounce timing are unknown. The
  trajectory check uses line segments to pick a free arc and the
  in-flight collision check uses a two-unit box. The search stops at
  the fuse or ten seconds, whichever comes first. Manual throws use
  the supplied velocity and fuse directly, independently of any throw
  being prepared for an animation. They use the actor's grenade type.
  Whether scripted launches consume ordinary ammunition is unknown.
  Treat both manual and targeted map throws as separate from carried
  ammunition. Trainyard repeatedly names the first surviving soldier
  as the owner of throws from map points, even after his third throw.
  For `enablegrenadetouchdamage`, follow this tree's
  `G_GrenadeTouchTriggerDamage` as an estimate. Trace the centre of
  each flight segment against enabled damage brushes. The grenade
  itself activates the brush, with the weapon's inner explosion damage.

* A minor flinch cannot replace an active scripted body animation.
  The probe preserves the body movement and its notes. The original
  additive flinch weight during such a move is unknown. The current
  estimate masks that visual layer until the scripted move ends.

* The closed and open setup poses of an attached mortar use their own
  clock. The carrier keeps moving and sends the end cue. The equipment
  holds its last pose until cleared or detached. Its original blend
  weight is unknown. The client estimates full weight on the prop.

## Walking the first objective

Use the same build and data as the opening check. This exercises the
first visible objective in each playable level. Use repeated `--map`
options to limit a run.

```sh
python3 -B tools/campaign/calls_walk.py --build "$BUILD" --data "$DATA" \
    --ticks 1800 > first-objectives.jsonl
```

The driver steers toward the nearest marker of the first active or
current objective. When following a tank formation it follows the lead
vehicle's updated point and can back up to steer around an obstacle.
Near a planting prompt it approaches the live use brush, presses Use on
contact and backs away from the charge. The walker estimates the safe
distance and time to wait. It checks the hull before joining the [navigation
graph](navigation.md) and follows open links. The movement code handles
ordinary input, including stance, jumps, ladders and the use button.
The worker reads root translations for the ten climb animations from
the local installation. While in a vehicle it supplies driving controls.
An objective to hold an area can send the player from the starting
marker to a nearby cover node. The driver never sets an objective,
moves the player directly or sends trigger events.

The output includes the first objective, simulated ticks, total distance
in world units, closest marker distance, observed trigger contacts,
path steps and final position. A moving or replaced marker can make the
closest distance differ from the final distance to the initial target.
Scripted rides and forced movement count toward travel. `done_tick`
records a script confirmation. A mission that ends without changing
the objective state reports `mission-success` and its requested destination
separately. The probe uses a fresh direct session on medium difficulty
and does not write progress. Reaching a marker, losing control or
reaching the time limit does not count as completion. A worker error or
stopped script makes the command fail. Films and slides are identified
as presentations and tested by the opening check.

When a run stalls, check `linked_to` for a parent and `ahead` for a
short hull test in the direction of travel. It distinguishes world geometry
and live entities, with separate tests for standing, crouching, crawling
and passing above an obstacle. These are measurements at the final tick.
Pass `--recover` to try the lower stances or a jump when the shorter
hull tests permit it. Compare contacts and distance with the ordinary run.
A clear 32-unit test does not guarantee a route to the marker.

To approach through a low opening, give one map a sequence of path
node entity slots. Each slot must exist in the loaded graph. The probe
holds the requested stance and walks toward each mark, then resumes
compass navigation. Inspect `via_reached` separately from trigger contacts.
For example, the following route enters the Trainyard pipe on the
locally audited map.

```sh
python3 -B tools/campaign/calls_walk.py --build "$BUILD" --data "$DATA" \
    --map trainyard --ticks 2700 --via 4361/crouch --via 4132/crouch \
    --via 4133/crouch --via 4134/crouch
```

This is a route probe. It does not choose weapons, fight, answer menus
or solve mission puzzles. The steering distances, delays before
replanning and choice of cover are test decisions. The driver uses
the same launch and bounce calculation as the client for scripted
grenades. Its headless representation supplies flight, contacts and
expiry events. It has no client audio or burst renderer.
