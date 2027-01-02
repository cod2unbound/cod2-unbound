# Headless campaign navigation

Use the separate Release build in [README.md](README.md). No assets or
profile are needed for CTest. With a trusted local stock installation,
run the following from the repository root. Keep the output private.

```sh
python3 -B tools/campaign/nav_sweep.py "$BUILD" "$GAME" > "$BUILD/links.jsonl"
python3 -B tools/campaign/actor_sweep.py "$BUILD" "$GAME" > "$BUILD/actors.jsonl"
python3 -B tools/campaign/actor_bench.py "$BUILD" "$GAME" --log "$BUILD/decisions.log"
```

The first sweep checks 39 directories, 28 graphs and 11 empty stages.
Each mismatch is a directed triple of source index, destination index
and result (1 for world collision, 2 for a solid inline brush). Indices
start at zero in the order of the node entities. The test tries a route
twice from every row with an eligible outgoing link. It checks the first
step and compares the total cost with the known direct cost. The synthetic
optimality test checks every pair on 80 directed graphs against an
independent all-pairs calculation.

The second sweep runs the real compiler, clock and level scripts in a
worker with BSP collision. It requires a real VM suspension on every
stage. A named stop still counts as a stop. See the per-map result and
the requests in `calls`. The experimental worker opts in with
`SpActorSweep`. The normal map worker and the window instead call
`SpCampaignActors`. They share the soldier registry and path orders,
and the window also loads weapon definitions and the local combat script.
The script-only worker has no collision map.

The third run loads the Duhoc assault map and instantiates each actor
record, including each spawner, once at its authored origin. The first
pass hashes decisions without writing a file. Two more passes compare
the complete decision streams byte for byte. Timings cover 100 host ticks
including snapshots, excluding map loading and the initial collision audit.
The process high-water mark on macOS includes the BSP, collision tables,
VM library and host. It is not a measurement of soldier storage alone.
The simultaneous population is a stress case. It does not measure the
mission's actual waves.

## Data and route rules

* The raw version 4 BSP directory is checked before the general loader
  can discard a cut-off path lump. A zero length is valid only with no
  node records. The version 8 stream stores a little-endian 32-bit version,
  a 16-bit count and a row per node. Each row has a 16-bit count followed
  by 16-bit destinations and positive finite binary32 costs. Node origins,
  types, flags and explicit team limits come from the entity records.
  Duplicate, self and out-of-range destinations fail the load.
* In the observed tail, codes 1 through 127 skip that many zero bytes and
  copy one literal. Codes 128 through 254 copy 255 minus the code bytes.
  The output must fill exactly the rounded-up byte count of N times N-1
  bits. The bit meanings and ordering remain unverified. Sight uses live
  collision. Resource limits are 8,192 nodes, 1,048,576 edges and a 16 MiB
  lump. These are tool limits.
* A route uses Dijkstra's algorithm. Equal distances settle in node index
  order. The original costs can differ from straight-line distances.
  A direct trace uses the destination stance and sweeps from origin to
  origin. Scripted soldiers can crouch under low obstacles. An authored
  wall hop also checks the arc of the moving hull before committing to
  the traversal. Both `wall_hop` and `jump_over_high_wall` use that
  estimated arc only on the matching begin and end pair. Forward travel
  eases in and out so the feet rise before crossing the near edge and
  clear the far edge before landing.
  An obstructed edge keeps its cost and endpoints and
  stays unavailable until the geometry clears. A clear trace cannot
  prove floor support.
  Stairs, drops, ladders, mantle and scripted negotiation can require a
  different traversal. The audit does not infer extra links or adjust
  heights. Static prop models without brush collision are outside it.
  During scripted play the walking hull starts on nearby walkable ground,
  including solid brush models up to 90 units below an elevated mark.
  The same step height applies on world geometry and brush models.
  When a straight sweep fails on a walk link longer than one stride,
  the planner retries with the soldier’s estimated six-unit steps.
  Each sweep starts and ends on the local surface. Even marks at the
  same height can span uneven ground, as on the mortar crew’s route
  into Silotown. The search stops after 256 steps per link to bound
  work on malformed data.
  At either end of a climb, a walking exit checks individual steps
  even when the long sweep clears. A walking approach that rises more
  than 18 units to the end of a climb uses the same check. In El Alamein
  the long sweep clears a ledge on the way to the radio, but a soldier
  walking uphill runs into it. Even a small rise between exit markers
  can hide a ledge that blocks a soldier on the ground. These steps
  use the walking hull. Descents over 18 units also require floor
  support at each step. The extra floor test can miss the ground
  beneath elevated marks on a level crossing.
  At a scripted starting mark a swinging door can still catch one
  shoulder after opening. The soldier may take one estimated six-unit
  step sideways if that step and the whole remaining walk clear the
  grounded hull. Each step still checks other soldiers and hazards.
  The player follows the ordinary player collision test.
  The script and path search still
  use the authored position. This lets a soldier pass under a low ceiling
  at the same height as the displayed model.
  When an isolated animation mark shares its coordinates with a linked
  node, a nearest-point search prefers the linked node. Orders naming a
  particular node still use that node.
* A matching `window_2` start and end use the installed `windowclimb`
  clip and the script's 1.6 second crossing. The window frame and
  solid movers still block it. The swept arc and its rise are estimates.
  The player continues to use the normal movement mask.
* Paired `jump_down_56` markers use the installed crouched jump clip.
  Its 29 frames at 30 Hz round up to 20 simulation ticks. The arc
  and rise are estimates. Check the full sweep against walls and movers.
  The takeoff and its approach can overlap a player-only barrier.
* A downward `jump_down_96` pair uses the 31-frame clip at 30 Hz.
  The swept arc is an estimate. It takes 21 ticks. An upward ladder
  with no ordinary target can pair its `script_linkTo` with the end
  marker's `script_linkName`. Both require an existing directed link.
* A downward `crouch_jump_down_40` pair uses the `jump_across_72` clip
  selected by the installed traversal script. Its 28 frames at 30 Hz
  take 19 ticks. The script restores gravity after 0.15 seconds. The
  campaign estimates the trajectory with a swept crouching arc between
  the two marks. Planning and movement test the same arc. The displayed
  pose and shot traces use the same clip.
* Paired `step_down` and `step_up` markers use the matching low wall
  clips. Their 19 and 26 frames at 30 Hz round up to 13 and 18 ticks.
  The markers must match by target and height direction. As for jumps,
  the arc and rise are estimates. The planner and soldier sweep the
  same crouched hull, and the displayed pose also supplies the hit test.
* A matching `ladder_down` pair must lead to a lower landing. The
  installed mount takes about one second and drops about 73 inches.
  The loop drops about 48 inches every 20 frames at 30 Hz. The route
  estimates eight ticks to cross the lip, then descends on the far
  side. The planner and the moving actor sweep the same climbing hull.
  The mount and descent clips also supply the poses for shot traces.
* At each tick, changes to a solid brush's pose or solidity trigger
  a check of links near the old and new bounds. Manual closures, claims
  and team danger zones are checked separately. A soldier whose next edge closes returns toward
  the previous anchor before replanning. Local avoidance tries either
  side of an occupied step. When neither side fits on a scripted link,
  the soldier tries turning 45 degrees forward to either side. The angle
  is an estimate. Both turns keep the same step length and check the
  full hull and nearby bodies. When the nearest starting mark has no
  outgoing links, a soldier can walk to the nearest connected node
  with a route to the goal. The join requires a clear hull and a safe
  segment. Beyond one walking step it also needs ground support along
  the whole approach. The 192-unit limit is the same estimate as for
  the final approach. This covers both a firing mark beside the path in
  Beltot and the longer crouched walk into the pipe in Trainyard.
  For walking orders and followers, test the next link and the turn
  after it against live vehicles. A clear return to the last junction
  can lead straight back to a blocked road. If either link hits a
  vehicle, search again with live sweeps along the route. Keep the
  authored costs and links intact so a vehicle can move away.
  A new scripted goal clears the previous
  detour, even when it names the avoided step. The soldier still waits
  for occupied cover to become free. Body and claim references include the slot
  generation. Health, death and notifications belong to the shared world.
  The field descriptions identify values for future saves. They exclude
  transient search storage and re-derived collision results.

## Provisional choices

See [combat evidence](combat-evidence.md) for the installed script and
data checks and the observations still needed from the original game.

For a blocked walking link with a change in elevation, retry the sweep
in steps of up to six units, including the final partial step. The limit
of 256 steps bounds work on malformed links. Each step needs
support at both ends, with at most 18 units of elevation change. Check
the normal hull against world geometry and live brushes on every step.

The scripts and data do not establish original values for the following
choices. These are test inputs, pending measurements against gameplay.

* Node stance comes from the kind. Corners permit standing and crouching.
  Explicit `script_team` is enforced. Other node spawn bits are retained
  verbatim. Their possible team or stance effects are unknown.
* Walking, node occupancy and position goals use a scripted idle’s
  root translation in the scene marker’s coordinate system. Paired
  actors can share a marker. A soldier already at the requested position
  can report arrival while the script repeats the idle. This uses the
  same 0.1 unit tolerance as an exact node because root transforms
  can round to adjacent coordinates. The loop boundary approximates
  the body position for an idle with motion inside the cycle. This
  leaves script and render origins intact. For a sequence of one-shot
  clips, sample the current root instead of the future landing.
  On the last walking step to a paired animation mark, allow half a
  unit of rounding against an animated partner. The mortar pair in
  the credits stands about 29.7 units apart.
* Team trigger brushes, sight and friendly fire clearance use grounded
  feet, including the current root offset of unlinked scripted actors.
  An ignored player attached to a camera origin does not occupy a path
  link. On foot the player still blocks a landing.
* When several teammates are ordered to hold a path node with a radius,
  each can claim a reachable cover position inside the area. Prefer the
  nearest free one on entry. Keep the assigned goal for script queries.
  Keep optional cover steps and landings in the assigned area.
  Every two seconds compare the soldier's distance to optional cover
  with the previous sample or entry. Release the claim if the soldier
  has gained at most one unit and resume the area order. This estimate
  also catches sidesteps that circle a blocked path. It does not time
  out a script request for an exact cover node.
  Orders with a volume or a script waiting for arrival keep the ordinary
  perimeter check. At the town in the credits, two different cover nodes
  lie in the two brushes used to assign roles. The installed map fixes
  those positions. The ranking of eligible nodes remains an estimate.
  A soldier walking to an exact animation start can plan around teammates
  already waiting in an area along the route.
* The player-sized width is 30 units. Standing, crouching and prone
  heights are 72, 50 and 30. Eye heights are 60, 38 and 20. The movement
  mask is 0x02820011 for scripted soldiers and 0x02810011 for the
  player and the raw graph audit. The two clip bits come from
  `surfaceflags.c`. In Silotown, the barrier behind the player uses
  playerclip. The squad can still follow. The input driver caches
  its own hull results and shares script closures and danger zones.
  Moving brushes invalidate the affected player links. The driver
  checks them before its next command using the presentation trace
  stamps. Simulation checks only soldier hulls, so replaying recorded
  commands uses the same collision query numbers as live movement.
  Soldiers check visibility with the local `SightTracePassed` mask
  0x02801803. This keeps closed `clip_nosight_metal` bunker doors
  opaque. After a clear trace, acquisition and tracking require at
  least 0.2 transmission through emitted effects, the same estimate
  as the script sight test. The point checks for shots, blasts and
  cover use 0x02802001 and do not treat smoke as a solid object.
  Grenade bursts with sight data enter the same effect history as
  script emitters. For a direct FxRunner child the loader adds the
  runner delay to the particle delay. This approximates a cloud at
  the burst position using mean delays and lifetimes and sampled
  size and opacity. It omits particle drift, random offsets and
  further generations of emitters.
  These are estimates. The clearance test does not measure the original
  actor capsule.
* The 90-unit ground probe is an estimate of standing height plus one
  step. At the Breakout barn a path mark sits 86 units above the floor.
  A 72-unit probe leaves the walking hull high enough to hit the lintel.
  Jumps, climbs and attached riders keep their own heights.
  In the live client, sight lines, shooting height and checks for
  friendly soldiers in the line of fire use the ground height from
  the pose used for hit detection. Script coordinates stay unchanged.
* Sight is omnidirectional up to 900 units. The nearest visible opponent
  wins with entity slot as a tie break. Shots are heard within 640 units
  for 40 ticks. The search for protected cover runs every ten ticks
  within 320 units. A claim requires an occluded eye when a threat is
  known. The installed `combat_utility::FindCoverNearSelf` prefers a
  current node. `utility::lookForBetterCover` asks for an improvement.
  The adapter honors those requests and the exclusion used when
  leaving a position. It ranks eligible nodes by friendly chain, then
  distance. The weights, tie rule, search interval and radius are
  estimates. The default approach distance is 180, the goal radius 24, the
  minimum following radius 36 and movement six units per 50 ms tick.
  Standing soldiers catching up to the player outside the 192-unit
  short approach use the horizontal root travel of the installed
  `combatrun_forward_1` clip. At 117.77 units over 16 frames at 30 Hz
  this gives 11.04 units per tick. Both parts of a stride must clear
  the hull sweep. Missing data or a stride outside 6 to 12 units
  keeps the walking step. The clip choice, switch distance and bounds
  are estimates. When both sides of a narrow passage are blocked,
  a follower can back up one walking step to make room for a teammate.
  The order of the diagonal and straight retreat attempts is estimated.
  If a moving target is beyond a blocked exit, a scripted follower can
  still advance to the reachable node closest to the target. This is
  an estimate. A partial route keeps the follow order active. It cannot
  complete a fixed node order or send a goal notification on its own.
* For a standing point order with no cover, goal volume or enemy,
  the script can suppress sight with `set_forcegoal`. Estimate the
  gait from the requested tolerance. Walk when the goal diameter is
  smaller than one running stride, otherwise run. The standing walk
  uses `stand_walk_combat_loop_01` from the installed walk script.
  Its horizontal travel of 53.52 over 32 frames at 30 Hz gives 2.51
  units per tick. The run uses the clip and two sweeps above. Missing
  clips or a walk outside (0, 6) keep the ordinary step. The clip
  selection and gait rule are estimates. Neither changes the arrival
  test, notifies a script or delays an order. In El Daba the spawner
  starts following a path before the mission begins observing arrivals.
  At a constant six units per tick, some soldiers had finished their
  entire route before the mission began listening.
* Threat bias starts at zero for the player and soldiers. The estimated
  score subtracts the target's signed bias from distance. Lower scores
  rank first among visible opponents within sight range. A large negative
  value discourages selection without making a target invulnerable.
* In the headless stress test the initial seed is 1. The host's linear
  recurrence spaces shots six
  to nine ticks apart. The stress run staggers the first shot by slot
  modulo six. Health defaults to 100. A clear shot deals 20 and pain
  interrupts three ticks. Friendly bodies block the shot along its
  segment. There is no weapon spread, damage falloff or animation.
* In the window, the installed weapon files supply damage, range, body
  multipliers, melee damage and explosion values. The accuracy curve
  currently spans 8,192 units. A miss aims 32 units to the side of
  the target, or 48 units for a prone target.
  The firing and aim heights for standing, crouching and prone actors
  are 57/47, 37/32 and 16/14. Grenade clearance and flight time,
  the three-tick flinch and the fallback body dimensions in `combat.c`
  still need reference measurements. The player uses those regions.
  Visible soldiers use the bones of their current models and clips.
  The test uses the nearest exposed point on a stance box for blast
  damage, an approximation at corners and behind low walls.
  For a soldier linked to a vehicle, the current animation can place
  the body away from its attachment. The native client samples the
  clip's root motion for that box, the firing position and the test
  player's sight checks. The script still sees the attachment point.
* The window runs the installed difficulty, pain and death scripts.
  Weapon lists supply clip sizes and burst timing. The combat adapter
  uses the rifle reload clips for each stance. The exact choice of
  reload clip, aiming blend, helmet release pose and corpse lifetime
  have not been verified. A launched object stops at its first contact.
* For a difficulty check, set `COD2_CAMPAIGN_COMBAT=1` on a private
  run. Group `Acquire`, `Aim`, `Burst`, `Recovery`, `Windup`, `Grenade` and `Hit`
  by source, target and simulation tick. Target 0 is the player.
  `Acquire` reports the script's miss timer in ticks. It is separate
  from the first scheduled decision. A target can disappear, a grenade
  can replace a shot and other soldiers can obstruct the ray.
  Compare `Aim` against linear interpolation in the installed
  `accuracy/aivsplayer` file before multiplying by the script scale.
  A successful roll still needs an unobstructed hit.

  On the English PC files, in Recruit, Regular, Hardened and Veteran
  order, the automatic weapon miss timers in `maps/_gameskill` are
  1, .2, .04 and .03 seconds plus distance times .0012, .0008, .0002
  and .000085. The script applies a three-second debounce and a
  minimum of one tick on a fresh timer. The final bolt base and
  increment assignments override earlier per-skill values. The observed
  first Hardened Kar98k shot at range 348.54 had scale 1 and curve
  .93487. Veteran acquisition showed scale 1.4 with the same base.
  The PC full/short protection times in seconds are 2.6/2.5,
  2.2/1.75, 1.3/.4 and 0/0. Those are script windows, not minimum
  distances between damage records. Multiple hits can land in one tick.
  The script's shooting queue concerns a protected player. It does
  not establish a general limit of two attackers.

  The PC script checks health every 50 ms at frame end. On Hardened
  and Veteran any drop qualifies. Entering the red zone at or below
  35% starts the full window. Other drops get the short window and a
  running window is not extended. Hardened can push a rifle victim
  just under the red threshold. Regular recovery waits 1,200 ms on
  both skills. In the red zone recovery adds .1 of maximum health per
  update after more than three seconds without damage. The separate
  [health shield](calls.md) can leave one point on a lethal hit.
  Another hit can kill at one point. `Hit` prints raw damage and
  resulting health, before any subsequent script adjustment.

  For instance, an upper torso hit at close range costs 81 with
  the MP40, 90 with the Kar98k, 110 with the G43 and 144 with the
  MP44 on either skill. These are base damage times the installed
  location multiplier. In a Veteran Moscow check a moving MP40 at
  282.31 units had curve .57900 and scale .7. The shot hit at 274.3
  units and left 19 health. Nine ticks later a Kar98k at 415.16
  units had curve .92963 and scale 1.4. The roll passes even at the
  top of the random range. The shield left one health. The 8,192
  normalization, moving test and final ray remain engine estimates.

  The adapter calls the installed automatic acquisition pause and
  grenade eligibility functions. The first two bolt shooters wait for
  the protection flag to clear. Additional shooters use a fifth of
  their current accuracy. The separate minimum bolt timer occurs in
  commented code in the installed firing routine. On one Regular run
  a Kar98k fired through the queue at tick 10285 with curve .91203
  and scale .2 after a hit at 10258. The next full-scale shot came at
  10307. The queue is released in .2-second steps.

  Semi-automatic groups contain two or three shots and take at least
  the quick delay between shots. Exposed automatic volleys use the
  four-to-eight round default in `animscripts/exposedcombat` (843–850),
  limited by the magazine. At a claimed cover node the adapter still
  uses `combat_utility::getNumShots` (654–667). Treating arrival within
  the goal radius as the change of pose is an estimate. A reservation
  alone does not put the shooter behind cover.

  A ready exposed soldier standing still goes through `aimPose` with
  zero hold. The zero waits in `ShootVolley` and `DoAutofire` yield
  within a single VM tick. Crouching adds at least .2 seconds.
  A loaded bolt rifle adds .1 to aim and another .1 before firing
  (`exposedcombat` 175–199, 769–772, 921–924 and `aim` 185–230).
  The adapter uses those minima. A pending skill wait can still
  delay the first shot. Turns, pose transitions, dodges, covered
  and prone first aim and shots between groups remain estimates.

  When sight breaks, discard the remaining burst and aim again on
  return. The three-second automatic miss debounce still applies.
  `combat_utility::tryReacquireProc` tests the Axis actor flag, sight
  from an exposed stance and whether the enemy is in the goal. The
  call to try a reacquire node is commented out. The active calls
  ask the engine for a direct path trimmed for attack. The files
  supply neither its scoring nor an extra fixed acquisition timer.
  The adapter searches visible opponents each decision and follows
  its ordinary movement orders. It does not reproduce that native
  path search or the entire ambush and fallback decision.

  For exposed bolt fire the adapter waits .4 seconds after the shot,
  calls `_gameskill::waitTimeIfPlayerIsHit`, then budgets the stance's
  rechamber clip at the script's .9–1.1 playback speed and the next
  .1-second aim (`exposedcombat` 921–932, `combat_utility` 848–972).
  It does not replace movement with a rechamber animation. The old
  generic random shot delay corresponds to a commented-out path at
  942–946. Bolt gains use the same scaled limit as the script (435–438).
  Suppression can interrupt automatic fire after
  the script delay if the closest enemy is over 256 units away.
  The 64-unit near-miss radius and the use of acquisition time for
  the suppression delay remain estimates. Player grenade cooldowns
  are 30–40, 15–20, 10–15 seconds and 1 ms respectively, with a
  separate 60–120 second clock for throws at other soldiers. These
  are eligibility windows. A windup can overlap another before
  either releases. Recruit reserves three seconds at the start.

  A combat throw needs a lost target, ammunition, a compatible
  stance, ten seconds since level start and a safe arc. The installed
  player suppression test checks the muzzle and traces back toward
  the last sighting, with up to 20 subdivisions. Use the weapon tag
  when available and the bullet origin otherwise. The last eye
  position at a firing decision approximates sight history. Exposed
  throws use the 300-unit distance test, 75-unit height exception
  and random offset from `exposedcombat` 204–224. The cover roll
  comes from `cover_stand` 205–258. Applying it to all cover, the
  timing of the attempt and other soldiers' suppression positions
  are estimates. Explosive throws check living members of the
  current script squad strictly within 200 units of the destination.
  See [combat evidence](combat-evidence.md) for squad changes, the
  fallback before assignment and the extra check at release.

  The standing and crouched arm offsets are 80 and 65. In the local
  clips, the fire notes are at frame 78 of 125 intervals and 46 of
  68. On the host's 42- and 46-tick tracks they arrive 27 and 32
  ticks after windup. Recheck the arc and spend ammunition on a
  successful release at that note. Pain can interrupt the clip
  before release. See `combat_utility` 1240–1259 and 1290–1516.

  The PC health script (`maps/_gameskill` 188–207, 590–605, 640–751)
  gives Regular and Hardened different damage thresholds (.18 and 0),
  overlay thresholds (.28 and .35) and regeneration delays (2000 and
  1200 ms). On Hardened only, a rifle hit can lower health to just below
  the overlay threshold. Damage notification must use the weapon's
  `rifleBullet` flag. For example the MP40 has it clear and the Kar98k
  has it set. Fire mode alone cannot identify rifle ammunition.
* Matmata counts the survivors in each wave by target name. After the
  death event leaves the queue, a soldier stops matching target name
  searches. Existing references still see the name. The exact timing
  of the original change from soldier to corpse is unknown.
* A soldier releases cover on death. Between a fatal hit and delivery
  of the queued death event, a script can still issue an order. We treat
  this as a no-op and return false for a cover request. The original
  ordering of these callbacks is unverified.
* A node order can reach its mark before the first script starts
  listening. Silo Town orders two moves together and waits for them
  in sequence. Keep one unobserved arrival until a listener exists
  and the soldier is still inside the goal. A new order, leaving the
  goal or replacing the goal volume discards it. Facing and arrival
  actions run once. This is an estimate of the original notification
  behavior. It does not retain arbitrary script notifications.
* In the script experiment actor spawn flag bit 0 selects a spawner.
  The default count is one. A negative count allows repeated spawns.
  Active and passive participants share a 1,024-entry budget. Spawner
  timing, script initialization of a new cast member, and difficulty
  scaling remain unverified. Scripted goals take priority over automatic
  movement. Cylinder heights extend upward from the supplied origin.
  The tool accepts up to 64 simultaneous danger zones.

## Script contracts

The VM retains entity identity across lookups, field access, events and
method calls. Class checks happen against the world record and generation.
These are the behaviors in the map-backed worker.

| Receiver | Names | Behavior |
| --- | --- | --- |
| Level | `getnode`, `getnodearray`, `getallnodes` | Find a unique matching node, all matches or every live graph node. |
| Level | `bullettrace`, `radiusdamage` | Clip a ray to standing, crouched or prone bounds if requested. Scripted blasts check cover and use linear falloff. |
| Level | `setplayerignoreradiusdamage` | Switch blast protection on or off for the player. Direct hits still apply. |
| Level | `getspawnerarray`, `getspawnerteamarray`, `getaiarray` | List sources or live soldiers separately. Team arguments select allies, axis or both. |
| Level | `isai`, `issentient`, `isalive` | Test soldier identity, participation including the player, or living health. |
| Level | `badplace_cylinder`, `badplace_arc`, `badplace_delete` | Add or replace named danger, create independent unnamed danger or remove by name. Durations use seconds, with -1 lasting until removal. Arcs accept left and right angles in degrees about a horizontal direction, up to 180 degrees total. |
| Spawner | `setspawnerteam`, `dospawn`, `stalingradspawn` | Change the team or create a soldier from the template. Both spawn calls consume one positive count. Neither checks visibility or crowding yet. An exhausted source returns undefined. |
| Node or brush | `disconnectpaths`, `connectpaths` | Disable or enable the node, or impose or release a navigation block on a brush. Solid geometry still blocks movement. |
| Player | `setfriendlychain` | Free allies follow reachable marks nearest the player and favor this chain when seeking cover. Only reachable and safe positions qualify. Passing undefined clears the preference. |
| Soldier | `setgoalnode`, `setgoalpos`, `setgoalentity` | Route to a node, position or moving entity. Notify `goal` upon arrival. A scripted node order waits for occupied cover, then claims it when available. A group can share a destination with a script arrival radius. |
| Soldier | `usecovernode`, `findbestcovernode` | Claim a place or find reachable cover, checking occlusion against a visible opponent. With a node, `prefer` favors it if eligible, `ignore` excludes it and `better` requires an improvement. |
| Soldier | `setgoalvolume` | Restrict arrival to the named volume in addition to the goal radius. A new destination or undefined clears it. |
| Soldier | `traversemode` | Switch between gravity and an authored crossing without collision. Both transitions clear the old path. |
| Soldier | `nearnode`, `isingoal`, `maymovetopoint` | Test node proximity, a point against the goal radius, or a straight trace at the current stance. |
| Soldier | `allowedstances`, `isstanceallowed`, `getstance` | Replace the stance mask, test a stance or read the current one. |
| Soldier | `cansee`, `canshoot` | Trace sight to another participant or test a target point from the muzzle plus the supplied offset, including friendly bodies. |
| Soldier | `clearenemy`, `getclosestenemysqdist` | Drop the current target until reacquisition or report squared distance to the closest living, non-ignored enemy. With no candidate the distance is undefined. |
| Entity or participant | `getorigin`, `geteye`, `dodamage` | Return entity position, return a participant's eye point or apply damage with a position argument. Hit location does not modify damage yet. |
| Node fields | `type`, `animscript`, `radius`, `height` | Read the node kind and optional traversal name. Read or change dimensions. Position, angles, flags, target and script-defined keys use the existing entity services. |
| Spawner fields | `team`, `count` | Read or change affiliation and remaining uses. |
| Soldier fields | `enemy`, `node`, `covernode` | Read current target, route anchor and claim as live references. |
| Soldier fields | `team`, `health`, `goalradius`, `maxsightdistsqrd`, `pacifist`, `ignoreme`, `threatbias` | Set or read affiliation, health, arrival and sight limits, withholding fire and exclusion from targeting. Health loss emits damage and, if lethal, death. |

A soldier ordered to follow a teammate with a friendly chain can
take a separate position on that chain. The player selects a chain by
script or by entering a friendly chain trigger. Targets with the same
name form a row. `followmin` and `followmax` count rows from the one
nearest the leader, with defaults of −5 and −1. A reversed range disables
the preference. Each follower keeps a usable place in range, looks for
a reachable alternative when displaced and releases it on a new order.
Arrival inside the radius wakes the script. A free last step brings the
soldier up to the cover itself. At a corner that permits both poses,
the soldier waits low until an enemy appears.
If a script is waiting for another soldier to arrive, followers leave
the ends of his current link free when he comes within 48 units of
them. A follower waiting halfway down a link can step aside for the
next man on that link. Both still have to clear the ground and other
soldiers. These distances and priorities are estimates.
Equal candidates use stable map order. The exact random choices and
hold times of the original are unverified.

When a whole squad is sent to one area, each soldier can reserve a
separate cover position. A script waiting for arrival still hears
`goal` once at the perimeter. If the order stays in place, the soldier
continues to cover, even from an isolated marker when the short approach
passes the hull and floor checks. At standing cover a soldier who can
crouch waits low and checks for targets from the exposed height.
The idle pose uses the same stance for drawing and hit detection.

In the scripted window, soldiers crowded around a shared starting node
can join an open walking link from the side after a clear hull sweep.
The same rule applies when an order changes mid-link and a wall or
squadmate blocks the first step back. The estimated 36-unit limit measures the
distance to the walking segment, including both endpoints.
If the soldier cannot join the link or take even a sidestep back to an
occupied junction, a scripted node order can use the same grounded
walk as an isolated starting mark. The new start must have a route
that does not immediately return to the blocked junction. A soldier
still has to reach the original goal within its assigned radius.
When two junctions are occupied a walking route can round a corner
after checking the sweep to its successor. Movement still checks other
actors on every step. If the shortcut is blocked, a soldier still at
the junction can search for a longer route around both occupied exits.
At regroup points, a soldier heading for a more precise mark inside
the group area checks whether a teammate has stopped in a narrow
passage or within direct approach distance of the mark. Near the mark,
a sidestep at a bend can put a wall between the soldier and the goal
and send him back to the junction. The width test is an estimate.
It checks one body width on each side along the two horizontal map axes.
The search tries to avoid occupied segments for the whole route.
When the junction itself is occupied, the soldier can join a clear
walking link from nearby, even if the shortest exit leads straight
to the mark. The step from his actual position must still fit.
If there is no other way the soldier keeps the original route and
normal collision checks.
A soldier already inside a regroup area can make room for a teammate
on a walking link with a tighter order. This is an estimate. If the
next step would meet the waiting soldier and both sidesteps are blocked,
the waiting soldier tries a step sideways or ahead within the area.
If a follower has reached his leader's area and is standing on the
last node or precise position of a teammate's walk, he can also move
aside there. The walker cannot go around him to reach that mark.
When a script waits for a node arrival, the walker can approach a
mobile follower on an intermediate walking link. Otherwise two
soldiers on opposite routes can turn back at the same time, long
before either can step aside. A waiting follower can yield on that
link too. Ordinary hull checks still apply to every step. This
priority is an estimate. For example, the installed Bergstein script
waits for the first ranger's goal before ordering the return to the
door. It does not specify how the two walkers resolve a conflict.
The step needs a clear hull and floor. Cover, exact marks and volume
orders keep their positions. The original order and arrival stay valid.
Ladders and jumps require their starting point.
Changing a soldier's origin with `teleport`, `setorigin` or a field write
clears the old link and local detour. The next step uses the new position
and keeps the assigned destination.
A soldier already walking a link finishes it before trying a direct
final approach. This keeps a brief opening at a corner from repeatedly
sending the soldier back to the start of the link.
When a script accepts a radius around a goal and its exact node has no route,
the search can finish at the cheapest reachable node inside that area.
The normal arrival test still decides when to send the goal event.
For an isolated goal with spawn flag 1, the search can also approach
along linked nodes until the remaining walk is clear. This interpretation
of the flag and the existing 192-unit limit for the final walk are
estimates. The soldier must still walk the last stretch, checking other
bodies and obstacles on every step. Beltot uses these marks for the
squad walking to meet the truck.

[actor_calls.inc](actor_calls.inc) enumerates named stops by class for
reacquisition, specialized spawning, aiming, grenades and
weapon actions, animation-driven motion and turret use. The unsupported
field list in [actor_vm.c](actor_vm.c) covers unimplemented combat tuning,
memory, weapon and animation state. These bindings stop with the requested
name. Other missing natives use the compiler's ordinary named stop slots.
A script can define its own fields. A lexical occurrence of a field name
does not by itself establish an engine-owned field or its semantics.
The headless navigation stress test runs without rendering. See the
[campaign window](README.md#campaign-window) for live combat.
