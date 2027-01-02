# Campaign vehicles and mounted guns

These services belong to the separate campaign build. They use the local
map entities, model attachments, vehicle definitions and mounted weapon
definitions. The archive reader takes the last numbered stock patch, checks
the records and passes bounded text rows to the same VM as the map scripts.

## Playing and checking

Drive the hull with W and S, steer with A and D, aim with the mouse and
fire with the primary attack button. Use the normal use key to leave or
take a free mount. A crew member reserves the gun during the approach.
An order to leave, injury or death releases it. A rider on a moving deck
can be a passenger without controlling the vehicle.

When controls freeze on a ride, the view keeps the last script or
vehicle turn. El Daba uses the seat from the moving truck animation
for both the starting direction and the seat position. A missing
animation track falls back to the model attachment. For
`playerlinktodelta`, the optional third argument sets the share of
each yaw change that reaches the passenger. Omit it to keep the view
steady within the seat limits. The turn calculation does not yet
include the pitch and roll of the parent.

Build the probes as described in [the campaign instructions](README.md).
With `BUILD` set to the probe build directory and `GAME` to the local game
directory containing `main`, run the following checks from the project root.

```sh
ctest --test-dir "$BUILD" --output-on-failure
python3 -B tools/campaign/sweep.py --build "$BUILD" --data "$GAME" --check --require-wait --expect 39
python3 -B tools/campaign/vehicle_sweep.py "$BUILD" "$GAME"
```

The first sweep runs the original scripts. A first wait is an opening
milestone. The JSON also records where each stage stopped afterward.
The vehicle sweep runs independent test scripts on the original maps.
It counts all nodes, checks each route map by driving a vehicle to a
named successor and waiting for the arrival, and checks the player
attachment and release on the Rhine, Libya and 88 Ridge. The last two
have a player Crusader. The driving check loads each collision map twice,
replays the same commands and compares the per-tick results and gun events.
A separate drive saves midway and checks every later frame and command
through the second shot in a fresh worker. The checkpoint tests also cover
a switched route, an attached rider, pending destruction, a mounted gun's
cooldown and an exit. Version 12 captures body jolts, compass markers, engine sound state, controls,
seat and gun owners,
movement, damage, weapon timing, slot order and deferred notifications.
The worker reconstructs immutable route and attachment data from the
verified inputs as described in [the checkpoint notes](save.md).

For the silent window test, prepare the regular native campaign client
and real shader cache first. Set `CLIENT` to that executable and `OUT` to
a private test directory. Use the same screen reservation as the other
native window checks.

```sh
python3 -B tools/campaign/play.py --check --vehicle --map libya --client "$CLIENT" --data "$GAME" --output "$OUT"
```

Use `88ridge` for the other opening. The fixture takes the driver's seat,
steers and fires in an isolated mission. The first image shows the vehicle
from outside. The second uses the player camera. Nearby vehicles marked
by the fixture appear on the existing objective compass. The check requires wheel
updates, ground marks, dust, an active engine channel, cannon playback
and travel. Its script uses an 8192-inch draw distance to keep the large
outdoor stages within the client scene budget. It leaves the system
volume alone.

## State and limits

The host advances at 50 ms intervals. Positions use world inches. Speeds
on routes use miles per hour. A crossing consumes the remaining distance
of the tick, including short links. A speed of zero holds the vehicle
until an order resumes travel. Wait nodes and junctions are per vehicle.
A deleted or recycled handle cannot act as the old node, rider or gun.

A mission can change the left, right, upper and lower stops and maximum
range of a mounted gun after placing it. Each new order can signal
arrival on target, even when the previous target was within one turn
step. A mission can also use the same interaction to take or leave a
fixed mount. The saved gun state includes the current limits.

A player linked to a vehicle with a relative view can aim and fire a
personal weapon. Mouse motion starts from the view after each turn.
The seat fixes the player's position and prevents jumping. Crouching
changes eye height and the script can still restrict stance and lean.
Absolute cameras, gun mounts and the driver keep their own controls.

When a passenger starts an animation at a seat tag, that transform
replaces the earlier link offset. The final movement of an exit clip
also updates the offset before the script detaches the passenger.
On a scripted climb the player can
still supply movement while attached. The rope script controls travel.
The host estimates normalized input from forward and right commands,
limiting diagonal length to one. The original scaling is unverified.

Mounted guns aimed at a fixed point or a `script_origin` fire along
the barrel to the first body or wall. A hit leaves the marker in place
for the next shot. Both use the same estimated spread as aircraft guns.
Read the current `aiSpread` at each shot, then the mount record
(including `setaispread`), then the installed weapon if neither supplied
a value. Zero keeps the ray on the barrel axis. For example, on PC the
Panzer II machine gun defines 4 but `maps/_mg42` assigns 2 on all four
difficulties. This setting is independent of `playerSpread`.
For a soldier with a loaded rig, the ray tests the animated pose,
including the movement away from a vehicle seat during dismount.
A soldier whose script removes body contents leaves the line of fire.
A gun in `manual_ai` mode can track a marker as soon as its operator
mounts it. It waits for `shootturret` or `startfiring` before firing.
A crew can request fire in response to a firing notification. Repeating
the request while publishing that same shot does not queue another
round for the next target. An order on a later tick still works.

A passenger truck can be parked below a raised route marker. When the
script attaches it, the four wheel tags sample the road before the script
seats the player. Amphibious vehicles follow the waterline. Trucks
starting at route height keep their scripted approach.
When a passenger tank or truck is directly below its first node,
boarding uses the parked height. Travel starts at the node so the
height difference does not shorten the gap to the next vehicle.
The axle and side midpoints give the slope. The front left contact sets
the height, raised as needed to keep the other wheels within the
vehicle's suspensionTravel. The truck keeps its heading. This lets
the player stand on the collision floor below the seat tag in Moscow.
Without a solid hull or four ground contacts the passenger tags still
supply the walkable deck.

Route markers can sit above the road. A downward trace places moving
trucks and tracked vehicles on the road and applies the same height
offset to the riders. On ordinary links the four wheel contacts also
update pitch and roll. This keeps the slope at spawn from tipping an
unloading passenger below the road after the vehicle crosses a crest.
A rotation node retains its authored angles. Missing wheel support keeps
the previous tilt. The script still sees the route coordinates. An
active scripted clip controls the model during loading or unloading.
Between clips the chassis renderer controls its wheels and suspension.
During a clip it still traces the rear contacts for tracks and dust.
Only the animated body goes to the renderer in that case.
The first picture of each step samples the completed vehicle pose
for road marks. Later pictures interpolate the body and leave the
queued dust for the following step. To check this, compare the same
seeded 510-step ride with and without `COD2_CAMPAIGN_THREE_PICTURES=1`.
Draw every step. Compare rear contacts by step, slot and side and
dust starts by simulation step. The display clock advances between
steps, so its rounded value can differ.

The stock data has six links without a vehicle node at the other end.
The audit reports their target names. Four lead to missing names on
88 Ridge and El Alamein. Two name script origins on the Rhine and
Duhoc Defend. The simulation treats those links as terminals. It rejects
a self-link or an ambiguous destination and bounds coincident cycles.

Vehicles of type `plane` follow their flight paths across the boundary
of the playable map. A ground vehicle's chassis trace would stop the
incoming Matmata bombers before they reach town. Gunfire, damage,
speed limits and waypoint notifications still apply.

The hidden `vehicledroneai` path carrier also has type `plane`.
It moves a linked background runner.
We infer that it has no physical chassis. It follows the authored points
through terrain, still checks trigger crossings and sends normal waypoint
and end notifications. On Decoy Town a chassis trace stopped these carriers
short of their final markers and prevented the next group from entering.
If the end listener deletes a vehicle during a trigger crossing, the other
listeners for that crossing can still read its type from the event argument.
The vehicle stays deleted.

When a carrier is removed, an already dead soldier still linked to it
leaves with it. Otherwise a passenger killed earlier can wake on the
carrier's removal and try to read a joint on a deleted vehicle. The
timing of corpse removal is an estimate. Live riders and casualties
with a queued death event keep their own lifetime. Removing a corpse
does not send another death event.

The five damage switches in the local vehicle definition govern bullets,
armor-piercing rounds, grenades, direct projectile hits and projectile
splash separately. A protected hull still stops the shot. It takes no
health loss or wheel damage from that hit. Script damage, including a
planted charge, follows the mission's own damage calls.

Vehicle damage uses the world's health and death event. A script that
replaces a temporary health buffer with a lower value resets the baseline
for fire damage. A partial repair preserves the old baseline. Tagged wheel hits
impair travel. On destruction the crew gets out and the wreck remains
solid. A matching inline hull takes precedence over the fallback box.

On foot, the player and soldiers collide with a visible, solid vehicle's
inline hull even when its engine stops or the script changes the display
model. The transform follows the road, without cosmetic suspension jolts.
A live vehicle without a matching collision model has no guessed box.
Soldiers check the vehicle when taking a step so a passing truck cannot
leave a blocked link in the navigation cache.

On each move the vehicle tests the new hull against unlinked pedestrians.
It carries a touching body through the translation and yaw change if the
destination is clear. On uneven ground it also tries the nearby four-unit
offsets used by moving platforms. A blocked push can crush the pedestrian. Side
contact alone displaces the body. Frontal damage scales with the angle
and speed of approach, using the vehicle's collisionDamage and
collisionSpeed in miles per hour. A prone pedestrian can be run over.
A soldier with the mission’s `magic_bullet_shield` can still be pushed.
Crushing and running over that soldier no longer consume the entire
health reserve before the script can respond. This keeps Price alive
to open the bunker in El Alamein. Pedestrians do not cancel a
route order. World obstacles, disabled tracks, stops and mission scripts
still control travel.

In El Daba the script releases the player at the truck's seat tag.
If the tag lies inside the truck, the first free step traces down to
the deck above that tag. A different obstruction cannot serve as the
deck. The player's existing support handle records the seat during
the ride. Earlier test checkpoints that depended on walking through
vehicles can fail replay verification. Restart that mission in this case.

Incoming rounds also test a mounted player's vehicle against its own
inline collision model. Some of these brushes have no world bullet
contents, so this check uses the complete vehicle model. It leaves gaps
in the geometry open and does not add a fallback box to a live mount.
Only moving or articulated vehicles use the skinned model cache.
A stationary tank can be authored well above the terrain. When a tracked vehicle attaches to a raised starting node, its tags,
damage origin and wreck stay on the road. The route retains the marker
so departure consumes no vertical travel time. The driver settles the hull with four contact traces before
the normal drop limit takes effect. Wheel rotations, the tread material
clock, particle effects and sound channels are rebuilt for presentation.
These native handles do not belong in a saved game.

## Values still to verify against original play

* The exact threshold for frontal damage, crush behaviour at walls,
  rotation on slopes and script-specific avoidance. The current model
  uses a horizontal direction cosine above 0.8 and the distance actually
  moved in the tick. It does not simulate a rigid body for a pedestrian.

The test driver tries higher aim when the sight clears a ridge but the
gun does not. Its estimates are 28 and 48 units of rise after 64 and
128 ticks, then moving again at 192 ticks. A change of five degrees or
128 units of range, or losing sight for over four ticks, restarts the
attempt. These are control choices for the test window.

* A four-wheel route that grazes a vertical world face can use the
  sideways component of one step. This estimated steering correction
  requires a clear sweep and a clear line from there to the same marker.
  The car still has to drive to that marker before the next notification.
* A wheeled vehicle approaching a turn behind a wall tries
  the midpoint of a quadratic turn. The estimated lead on each side is
  the current cruise speed times lookahead, capped at half the shorter
  adjacent segment. If necessary the car checks the midpoint using the
  full adjacent segments. For a marker without an explicit rotation,
  both adjacent routes to the marker must hit an obstacle. Only clear
  approaches and departures qualify.
  The original marker still controls orientation and speed. Waits, stops
  and branches keep their original positions.
* Route interpolation, lookahead and coasting through short segments,
  default speed, acceleration and turn limits for missing definitions.
  A lower positive speed at the next marker is an estimated arrival
  speed. The approach uses the remaining distance and current rate
  to start braking before crossing. Explicit speed orders take priority.
  A zero-speed marker still holds the vehicle on arrival.
* Blast distance and cover checks on tanks and four-wheel vehicles
  use the estimated cannon target centre, 36 units above the physical
  body origin. The route marker can be inside or far above the ground.
  When a script centres radius damage exactly on a vehicle's script
  origin, that vehicle takes the inner damage at its origin. Other
  vehicles and all weapon splash still use the physical centre.
* Hull footprint and suspension probes, slope and step limits, reverse
  speed, the sight height and the clearance required to exit.
  The estimated ground search extends from 1,024 to 4,096 units only
  when the first trace is clear. A route can be over 1,700 units above
  the valley floor in Libya. The body, seats, gun and wreck use the
  road height. Path waits still use the authored route coordinates.
  On Decoy Town two tank paths dip more than 32 units into a hillside.
  For a solid start or a miss, the second ground probe runs from 128 to
  31 units above the path. A clear miss there checks the next band,
  from 256 to 127 units above the path, before the deep valley search.
  In Libya one route dips about 136 units below the slope and the long
  ray then hits the floor far underneath it.
  Retry a blocked chassis sweep only on a
  continuous rise or fall (at most one unit per horizontal unit, plus
  one unit of tolerance), with support above both route positions.
* Passenger pitch and yaw limits, interaction distances, the fallback
  gunner position and approach tolerance when a model lacks seat tags.
* Estimated from the El Daba door scene, a manual crew firing at a
  marker can hit a performer marked `ignoreme` during `animscripted`.
  The performer blocks the ray while the script controls the injury.
  Player shots, direct targets and automatic guns retain normal damage.
* A friendly gunner offering the seat uses an estimated 96-unit reach,
  72-unit height and a 45-degree half-angle. The player must see the
  soldier's torso, estimated at 40 units above the feet.
* Default health, wheel hit radius, slowdown, ignition point, burn damage
  and duration, and wreck dimensions when a model has no matching brush.
* Missing damage switches allow the corresponding hit. Melee and shots
  without a native weapon definition use the ordinary bullet switch.
  A Crusader stops a mounted burst of ordinary bullets even when the
  gun aims at a marker behind it. Piercing bullets and direct shell
  hits still damage the tank according to its installed definition.
* Fallback weapon range, turn and burst timing, hit boxes and direct hit
  damage when an authored value is missing. In the native client a cannon
  tracking a soldier traces the offset bearing to the first body or wall.
  The impact uses the weapon's blast radius and damage falloff. The
  direct victim is excluded from splash. This is still an instantaneous
  trace. Flight time, blast exposure and shots at vehicles or fixed
  coordinates need comparison with original play.
* Player fire from a mount uses the current `playerSpread` field, then
  the installed weapon value if the field is absent. Zero keeps the
  shot on the barrel axis. The client estimates a cone in degrees with
  uniformly sampled angle and radius, as in the local bullet model.
  The shot varies by tick and mount without moving the sight or drawing
  from the mission random stream. To check the distribution, record
  single shots at a flat wall at a known range in the original game.
  Compare the distances from the crosshair for two guns with different
  spread values. `COD2_CAMPAIGN_COMBAT=1` logs the barrel angles,
  spread and unit direction of each player shot from a mount.
* A scripted aircraft gun uses the same arc settings through methods
  and fields. In `auto_nonai` an explicit fire request shoots along the
  limited barrel even when it cannot point at the assigned target. The
  spread is estimated as independent pitch and yaw offsets in degrees.
  The player hit box uses estimated heights of 30, 50 and 72 units.
  Only zero convergence time has been checked. A nonzero delay stops
  the probe for investigation.
* Wheel radii inferred from bind height, the tread clock scale, dust
  and track spacing, fire appearance and the crossfade between engine
  recordings. The map and weapon records supply the actual sound names.
