# What the campaign files tell us about combat

Use the numbered PC archives in patch order. Line numbers below are in
the installed GSC files under `animscripts` unless a path starts with
`maps/`. Exclude comments and developer-only blocks. A call establishes
what the script asks the engine to do. It may leave the implementation
and the timing open.

For comparison with the original, record the map, checkpoint, difficulty,
weapon, stance and elapsed game time. Keep the same starting view and
movement across repeats. Mark the first frame of each event and any
uncertainty due to frame rate. Record failed attempts too. Use known map
landmarks for distance. A clip alone cannot establish hidden state such
as a target pointer or exact health.

## Cover, pose and turning

* `combat_utility` 1891–1895 asks for the current node with a preference
  or for a fresh choice. `utility` 170 and 256 asks for an improvement
  or excludes a node. `mg42/common` 209–212 can retry without the
  exclusion. These requests leave the ranking to the engine.
  `ActorChooseCover` checks reachability, visibility and eligibility,
  then favors the preferred node or friendly chain and nearer candidates.
  The 320-unit cutoff and tie breaking are provisional. Across the
  39 installed maps, 10,419 cover node records supplied types and
  positions. No field in those records specified ranking weights.
* `init` 220–223 initializes the animation pose to standing and movement
  to stopped. That agrees with `ActorAdd`. The first combat pose can
  differ after a scripted move or the selection below.
* `init` 71 and 91 sets squared ranges corresponding to 512 and 1,000
  units. After melee and backpedal checks, `combat` 47–79 tries prone
  beyond 1,000 if permitted and the weapon allows it. `exposedcombat`
  17–45 and 75–166 handles entry, facing, and standing or crouching.
  A soldier already crouched or with the nearest enemy beyond 512
  prefers crouching. Permission and a clear shot still matter. The
  range tests alone cannot predict the pose at the first shot.
* `exposedcombat` 808–816 rejects an ordinary volley when the absolute
  horizontal yaw error exceeds 20 degrees. The Panzerfaust has its own
  aiming path. `combat_utility` 480–503 checks after firing and ends
  automatic fire at or above the limit. These are angular tolerances.
  The original turn rate remains open. The host faces the target
  immediately before the firing decision.
* `utility` 410–474 tests a hypothetical crouch 20 units below standing
  and prone 55 below standing. Those are changes of pose for a shot
  test. They do not give absolute eye or weapon heights. At 490–559,
  1547–1551 and 1558–1570 the offset for `canshoot` is relative to
  `tag_flash`. Adding the difference between eye and muzzle puts the
  ray at the eye. A separate weapon check can try 20 units below the
  target eye. Where a tag is missing, the host estimates the muzzle at
  the bullet origin, 57, 37 or 16 units above the standing, crouched
  or prone base respectively.

Record which of two eligible positions wins as walk distance, exposure,
chain and occupancy change one at a time. Include a tie and a return to
the current node. In an open lane, compare both sides of each range
boundary. Mark initial stance, first turn, facing, stance change, aim
and first shot for head-on and side approaches. Repeat past a low wall
where only the eye clears it. An attachment failure needs a separate
example with a known missing tag to test the fallback.

## What survives a break in sight

`init` 587–703 updates personal sight every 50 ms, waiting 200 ms when
the squad is missing. A change of live enemy resets the personal time.
A defined last sighting less than 100 units from the living enemy
refreshes it. The local 3,000 ms reacquisition value is assigned but never read
in that routine. The 500 ms default in `utility` 2966–2970 tests recent
movement. The 32-unit checks at 2358–2381 concern reuse of a shooting
position. None establishes when the engine forgets a sighting. The
adapter remembers the player eye or soldier origin at a firing decision.

There are two active searches. In `combat_utility` 2287–2317 the ordinary
Axis reacquisition checks the target, exposed sight and goal, then asks
for a direct path and trims it for attack. The node search there is
commented out. The separate `interruptpoint` at 1906–2004 is called
from line 856 and `utility` 165 and 177. It checks nearby cover and a
visible shot, then works through 32, 64 and 96 unit steps, a node,
a direct path and a proximate path. Both path branches can trim.
The third direct path request, in `corner_axis` 351, is inside
`tryReacquiringTheEnemy`. Its definition is the only occurrence of
that name in the 277 map and animation scripts checked.
The host's ordinary movement and visible-target search leave these
native path choices unresolved.

Record the last unobstructed view, hidden movement, last aimed point,
first pursuit step and stop, and first shot on return. Compare short
and long absences around a corner, a dead end, a blocked candidate,
a target leaving the goal and a second visible target. A shot at the
old position and tracking the hidden target are distinct observations.

## Aiming and smoke

All 74 installed `accuracy` graphs (37 per target type) have horizontal
extents 0 to 1. The graph reader loads pairs of numbers. The graphs
give no world-unit scale, and the active map and animation scripts
supply no 8,192 divisor. `CombatAccuracy` uses that estimate. Compare
many clear, stationary shots near a steep part of one weapon's curve
at several measured distances. Separate initial shots, later bursts,
movement, hit locations and intervening protection. A single observed
hit cannot calibrate the curve.

The day and night smoke grenade effects each have two sight-blocking
groups with variable delay, lifetime and particle motion. The host
samples each group at 17 ages at a fixed emitter, using midpoint delays
of 4.5 and 5.5 seconds. The shared PC `FX_GetServerVisibility` checks
the projection onto the segment, requires a distance strictly inside
the radius and multiplies transmission. Its 80-unit default and the
multiplayer sight cutoff of .2 are evidence for the implementation here.
The single-player infantry threshold remains unverified. The only active
`getfxvisibility` call in `maps/_tank` 1052–1067 scales vehicle aim
error with a factor of four minus three times visibility.

Compare an unobstructed lane with the same lane through the center
and edge of smoke, at close and long range. Mark detonation, loss
and return of tracking, shots toward a previous position, and fresh
acquisition of a second target. Compare infantry and tanks separately.

## Health shield

`maps/_minefields` 56–58 and `maps/_flak88` 743–745 disable the
shield around scripted damage and restore it afterwards. The 47
`enableHealthShield` lines across 19 files specify no numeric threshold.
`maps/_gameskill` 49, 67, 86 and 104 sets the overlay cutoff to 35%
on Veteran and Hardened, 28% on Regular and 1% on Recruit. The overlay
and skill-specific protection windows govern different decisions.
The host leaves one point when a lethal
hit lands above one health with the shield enabled. To measure the
cutoff, capture ordinary lethal hits with known pre-hit health, damage
and shield state, then a second hit at several delays. Include hits at
one health and just above it. Without a health readout, report survival
and the timing of the red overlay separately.

For a repeatable comparison, stay on the gun during the Matmata bomb
attacks. On Regular and Hardened, `maps/matmata` 1402–1415 requests 50
damage three times, then current health plus one on each subsequent
hit. On Veteran it asks for health plus one immediately. In the host
on both middle skills, the sixth hit landed at one health and killed
the player. Record the intervals between blasts, recovery, overlay
and which blast kills. A recovery between hits changes the comparison.

## Throw decisions and flight

* `combat_utility` 1238–1259 checks live squad members strictly within
  200 units of the destination for an explosive, or the thrower for
  smoke. A squadmate 199 units away blocks the explosive. One at 200
  does not. `squadmanager` 149–200 assigns the named squad or team
  and can move a flanker ten seconds later. `maps/_groupmove` 148–155
  can assemble a new squad. Of 4,408 actor records on the 39 maps,
  127 specify a squad name and ten specify a flanker. The host reads
  the current member array when planning and again at release. Until
  it exists, the fallback checks teammates out to and including the
  larger of 200 and the blast radius. That fallback and the second
  check are estimates.
* Lines 1290–1440 cover cooldowns, the first ten seconds of the level,
  weapon and ammunition checks, and arm offsets of 80 and 65. For a
  soldier with `script_forcegrenade` set to one the cooldown check
  succeeds immediately. The ten-second level check still applies.
  There are 33 such actor records across the installed maps.
  `maps/_spawner` 1912–1917 uses the map ammunition count when set
  and three otherwise. For a point target the script tries minimum
  energy, minimum time, maximum time and, for smoke, unlimited energy.
  The adapter's minimum-energy search examines every allowed landing
  tick for one point. Reordering those ticks cannot recover a blocked
  destination. If that search fails, lines 1383–1401 give a second
  point. Trace from the throwing arm toward the target, then from
  15 units above the endpoint to 500 below it, ignoring characters.
  The combat adapter tries this point and checks squad clearance
  there too. That extra safety check is provisional. The installed
  script checks the first point before entering the throw routine.
* The roll above 50 in `cover_stand` 211–245 and `cover_crouch` 206–251
  applies to particular firing branches. Other paths, including
  `corner_axis` 255–291, do not have that same gate. `exposedcombat`
  204–224 uses distance, height and a random offset. The adapter's
  single opportunity on lost sight and common roll at cover are
  approximations. The untargeted attempt in `combat` 77 follows two
  branches that both return. In the 277 installed map and animation
  scripts scanned, `utility` 2973–2982 defines `canThrowGrenade` but
  no active code calls it. Neither gives a general trigger for a throw.
* Manual throws supply initial velocity and fuse. The displacement
  multiplier is two in `maps/_spawner` 1051–1053 and 1076–1078, four
  in `maps/trainyard` 1473–1478. `maps/hill400_defend` 3693–3711
  specifies speed 1,000. These inputs establish neither gravity
  integration nor arrival time. The host subtracts one 50 ms gravity
  step before each move. For flight time t and step h, the vertical
  launch correction is g(t+h)/2. Planning traces lines and actual
  flight sweeps a two-unit box, applying the surface bounce factors
  at contact.

Record eligible opportunities as well as throws. Separate squad and
non-squad bystanders, exposed and covered poses, weapon, magazine,
suppression and time since last release. Mark target loss, windup,
interruptions, hand release and detonation. For a manual throw with
known inputs, measure early positions, apex, first contact, rebound
and time to rest against fixed landmarks. Compare open and obstructed
throws at the same target to distinguish a changed arc from retargeting.
