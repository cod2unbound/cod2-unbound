# Intended legacy differences from upstream

The reference is opencod2 `410342a`. The owner confirmed the first six shared
fixes on 2026-11-21. The Windows warning review added the renderer declaration,
map loader and directory size fixes. The `mp_burgundy` load failure (issue 164)
added the thread locals fix. The input hardening of issues 214, 215 and 216
added eighteen files. The parser storage fix (issue 91) affects the same file
as the Mach-O alias. The web download fix (issue 40) affects a file the input
hardening already lists. The menu list bounds (issue 852) affect a file the
record already lists. The demo message length (issue 893) affects a file the
record already lists. The file read checks (issue 901) add two catalogued files,
`g_combat_mp.c` and `bg_weapons_load_obj.c`; the Create Server list bounds (issue
898) and the local server list (issue 853) affect files the record already lists.
The 0.5.2 shared fixes (issues 1016, 1030, 1032 and 1033) add three catalogued files,
`rb_imagefilter.c`, `encode.c` and `cod2x_policy.c`, and affect two the record already lists.
The mounted gun placement fix (issue 877) adds two catalogued files.
The 0.5.2 download hardening (issues 1054, 1055 and 1056) adds two catalogued files,
`com_fileaccess.c` and `com_fileaccess.h`, and affects three the record already lists.
The stalled map change (issue 1073) affects two files the record already lists.
The 0.5.2 download recovery (issues 1088, 1092 and 1095) affects `dl_main.c`, which the
record's comparisons do not include. The unanswered file request (issue 1089) affects one
file the record already lists.
The menu loading fix (issue 1107) affects `cl_main_mp.c` and `common.c`.
The effects memory fix (issue 1106) affects `FxPrimitives.c`. Each file has
one catalog entry. The entries for Engine error predicate and Effect attachment
orientation also cover these fixes and retain the original object paths.
The slot of a dropped test client (issue 1109) affects a file the record already lists.
The saved settings file (issue 1108) affects one file the record already lists.
The round restart during a download (issue 40) affects one file the record already lists.
The finished download that cannot be saved affects two files the record already lists and one declaration.
The same restart on the server side (issue 40) affects one file the record already lists.
The local server list on every network (issue 1104) affects two files the record already lists.
The player slots raised during a match (issue 1115) affect `sv_init_mp.c` and add `dvar.c` and `sv_ccmds_mp.c` to the catalog.
The five checks on client packets (issue 1114) affect two files the record already lists.
The file copies and the unused parser (issue 907) affect files the record already lists.
Damaged map trees and nested effects (issue 884) add their files to the list.
Three effect files join with that change.
Numbers a server sends that name nothing on the client, a full list of visible cells and an open quote in a table were added on 2026-12-22 (one row; it adds `cg_ents_mp.c`, `cg_snapshot_mp.c` and `cg_event_mp.c` to the list).
One local server listed once was added on 2026-12-22 (one row, in files the record already lists).
The fatal error text (issue 1185) affects `common.c`, which the record already lists.
The resolution the display lacks (issue 912) affects two files the record already lists and `dvar.c`, inside a platform guard.
The question before a server's web page (issue 1060) affects three files the record already lists and adds two catalogued files, `linux_common.c` and `win32_stubs.c`.
The damaged model and animation files (found under issue 1140) affect one file the record already
lists, plus cached static model triangles in `r_staticmodelcache.c`. The catalog adds `xanim_load_obj.c` and `dobj.c`.
The damaged image files (issue 1146) affect one file the record already lists and add two catalogued
files, `r_image_wavelet.c` and `r_image_load_common.c`.
The damaged archives (issue 1205) affect one file the record already lists and add `unzip.c`.
The bans on a server the host plays on affect one file the record already lists.
Recording playback also uses three files already listed. Jumping within a recording updates messages and ambience in `cg_main_mp.c` and the health display in `cg_newDraw_mp.c`. For a jump back it notes the music in `cg_servercmds_mp.c`, the loudness in `cg_snapshot_mp.c` and `snd.c`, and the weapon in hand in `cg_weapons.c`. The recording control bar is drawn in `cl_scrn_mp.c`.
The weapon clock during a recording jump (issue 1257), the count of eligible
voters (issue 881) and the system information string (issue 1203) use files
already listed. Direct starts (issue 1261) add the player profile source.
Long folders (issue 848) add the two folder helpers, the server ban file
handler, the search and archive types, and the settings save helper. The
browser uses short mount names and the same checked joins as the other
builds. Its settings writer also reserves room for the temporary suffix.
The earlier review catalogued 52 files
in ten include-free configurations.
The browser port review adds 32-bit native source and object controls. Its
The release check records the browser reviews per source below. Each names a reviewed commit and the commit of the published version it was compared with. Player effects come from source
inspection. The compiler controls establish which objects change.

## Shared fixes

| Entry | Source and functions | Upstream | CoD2 Unbound and player impact | Evidence |
| --- | --- | --- | --- | --- |
| Windows client UDP port (issues 81, 1151) | [win_net.c](../../src/PC/win32/win_net.c), [sv_init_mp.c](../../src/PC/server_mp/sv_init_mp.c) | Binds a server port at startup, even before joining. | The default Windows client lets Winsock assign an outgoing port on first send. Starting a listen server binds the hosting port. Dedicated servers, explicit network settings and proxies keep their existing binds. | The LAN query fixture checks the socket transitions. The Windows prompt still needs a clean account check. |
| Private invitations (issue 1121) | [cl_main_mp.c](../../src/PC/client_mp/cl_main_mp.c), [sv_main_mp.c](../../src/PC/server_mp/sv_main_mp.c), [sv_client_mp.c](../../src/PC/server_mp/sv_client_mp.c), [sv_ccmds_mp.c](../../src/PC/server_mp/sv_ccmds_mp.c) | Direct joins have no group a host can dismiss. | The desktop app can send a separate invited join to one address. Dedicated servers check it before ordinary admission and can drop that group without stopping play. Direct access still follows server settings. | The host protocol and challenge resend fixtures exercise the separate join. |
| Voice monitoring (issue 5) | [win_voice.c](../../src/PC/win32/win_voice.c), `Voice_Playback` | The mixer read the microphone mute setting at startup only. | Apply a change while playing. This controls hearing your own microphone. It leaves speech sent to teammates alone. | The playback fixture toggles the setting in both directions. The capture fixture compares the monitor and recording streams. |
| First player on a direct start (issue 1261) | [com_playerprofile.c](../../src/PC/qcommon/com_playerprofile.c), `Com_InitPlayerProfiles` | With no active player the client could try to read a profile before one was selected. | When the players folder has no visible profiles, create and select default. Explain a write failure and leave existing players to the selection menu. | The profiles fixture covers missing and stale selections, hidden folders, existing players and a read-only folder. |
| Test clients and votes (issue 881) | [g_main_mp.c](../../src/PC/game_mp/g_main_mp.c), `CalculateRanks` | A test client counted as a player who never votes. | Count only connected players who can vote, keeping test clients on the scoreboard. | The votes fixture runs a restart with one player and one test client, then repeats the vote with a player in that slot. |
| Custom map lists (issue 1203) | [q_shared.c](../../src/PC/universal/q_shared.c), `Info_SetValueForKey_Big` | Original dropped fields past 1,024 bytes when building system info. | Use the existing big game-state string capacity of 8,191 bytes plus its terminator. Ordinary info and the wire format stay the same. | In the online infostring fixture six sample maps fit at 947 bytes. Seven lost a field before the fix. Ten now round-trip all fields at 1,283 bytes. On a local Original server with ten test archives, the previous limit produced an iwd sum/name mismatch before the first download. The Mac Original client now downloads all ten byte for byte and joins Toujane. The archives contain inert map entries to exercise the list and transfer. An unmodified 1.3 client remains to be checked. |
| Campaign tank sights | [scene.c](../../tools/campaign/scene.c), [drive.c](../../tools/campaign/drive.c) | In Libya, moving the mouse sideways could lower the gun and stop the next checkpoint from saving when the barrel passed 360 degrees. | All platforms convert the elevation to a signed angle before applying mouse movement and recording input. Existing checkpoints replay their original commands. |
| Repeating campaign effects (issue 1289) | [mission.c](../../tools/campaign/mission.c), [arms.c](../../tools/campaign/arms.c) | Fires like the one above the wall in Moscow were missing because the camera only drew one-off effects. It now plays each live loop at its scripted position, orientation, range and interval. A missed frame or a checkpoint load catches up once. Deleted entities stop playing, even when another object reuses the slot. |
| Campaign text and notices (issue 1291) | [hud_text.inc](../../tools/campaign/hud_text.inc), [hud_messages.inc](../../tools/campaign/hud_messages.inc) | The campaign previously used one small font and replaced each subtitle when another voice began. The native clients use the script’s title scale and fade, keep overlapping dialogue beside the compass, briefly show new objectives in green and confirm a checkpoint once it has been written. The display has its own timers so a subtitle can outlast a sound without delaying mission events. |
| Campaign compass and objectives (issue 1290) | [hud_menu.inc](../../tools/campaign/hud_menu.inc), [hud.h](../../tools/campaign/hud.h) | The campaign used a fixed dial and one point per objective. The native clients read the installed HUD menus and draw the moving compass, all active points, friendly arrows, stance and tank direction. The [weapon display](../../tools/campaign/hud_weapons.inc) uses the current gun’s sight and shows ammunition and grenades when their counts change. Tab shows the translated objectives and equipment. The display timers run on mission ticks and rebuild during a checkpoint replay. |
| Campaign picture timing (issue 1299) | [scene.c](../../tools/campaign/scene.c), [picture.c](../../tools/campaign/picture.c) | The local campaign drew only after a script step and sampled the mouse at the same time. | The window can show movement between two steps and apply mouse motion to the current view. Commands and checkpoints still use 50 ms steps. A cut or a new entity starts at its new position. | [Picture tests](../../tools/campaign/picture_test.c) compare 600 steps and cover cuts, slot reuse and linked objects. A seeded drive can draw three pictures per step. |
| Campaign vehicle collision (issue 1288) | [vehicle_collision.c](../../tools/campaign/vehicle_collision.c), [vehicle_damage.c](../../tools/campaign/vehicle_damage.c) | In Tank Hunt the player could walk inside a disabled tank before it became a wreck. | On all platforms the player and soldiers on foot collide with the vehicle’s map hull at road height. Moving vehicles push pedestrians and can hurt them. Passengers stay attached to their seats. Soldiers can walk around a parked vehicle to reach a boarding point and use the direct path again when it moves. Exact impact behaviour still needs comparison with original play. |
| Campaign squad movement | [actor.c](../../tools/campaign/actor.c), `Occupied`, `ClearPassage` | Two allies could turn back indefinitely on opposite walking routes. A follower could also block a precise animation mark. | A soldier whose node arrival the script awaits can approach a follower. A waiting follower may step aside within the assigned area. This is an estimate of the original movement rules. | [Actor tests](../../tools/campaign/actor_test.c) cover a contested landing, protected routes and a precise mark. In Bergstein the ranger reaches the upstairs position and opens the back door. |
| Campaign squad cover (issue 1297) | [actor.c](../../tools/campaign/actor.c), `OutsideArea`, `StalledInArea` | On Pointe du Hoc a soldier circled a blocked position for more than a minute. In Tank Hunt another kept a position he could not reach. | A squad member can seek cover inside the assigned area. Every two seconds the soldier gives up the spot if the distance has shrunk by at most one unit. These limits are estimates. Orders for a particular spot still require arrival there. | [Actor tests](../../tools/campaign/actor_test.c) cover a blocked link, circling and a sidestep beyond the perimeter. |
| Campaign followers (issue 1297) | [calls_chain.c](../../tools/campaign/calls_chain.c), [actor.c](../../tools/campaign/actor.c), [actor_vm.c](../../tools/campaign/actor_vm.c), [mission.c](../../tools/campaign/mission.c) | Orders to follow the player ignored the squad positions in Tank Hunt, Bergstein and Beltot. A soldier could also block a teammate on his way to open a door. | Followers spread out on the selected chain and can step aside in a passage. The choice between matching positions and the 48-unit clearance for a scripted walk are estimates. | [Actor tests](../../tools/campaign/actor_test.c) cover a fork and a narrow landing. [Script tests](../../tools/campaign/actor_vm_test.py) check the trigger and the range of positions. |
| Campaign passenger view (issue 1297) | [player.c](../../tools/campaign/player.c), [vehicle_ride.c](../../tools/campaign/vehicle_ride.c), [rig.c](../../tools/campaign/rig.c) | A frozen passenger kept looking sideways in El Daba and Toujane. Old mouse angles replaced the scripted view, the truck used its parked seat and every link applied the whole turn. | Keep the current view when controls freeze, sample the moving seat and apply the scripted share of each turn. The turn calculation covers yaw. | Start both rides without touching the mouse. Look along the road at the convoy. Check the moving seat and turns across zero with the campaign player, vehicle and vehicle checkpoint tests. |
| Campaign vehicle dust (issue 1300) | [rig.c](../../tools/campaign/rig.c), [vehicle_view.c](../../tools/campaign/vehicle_view.c) | Animated tanks and trucks bypassed the wheel traces that leave tracks and throw up dust. | Sample the moving chassis while the animation draws the body once. Keep the existing distance and speed thresholds. | Watch the convoy in Toujane and El Daba. Check the road behind the lead vehicles and the landing craft at Pointe du Hoc. |
| Campaign convoy spacing (issue 1300) | [vehicle.c](../../tools/campaign/vehicle.c), `RouteAttach` | A passenger vehicle parked below its first marker spent part of its journey climbing to it. This shortened the gap to the vehicle behind. | Keep the boarding height until departure and start the route at its first marker. Limit this to stationary passenger tanks and trucks directly below the marker. | Run the passenger column checkpoint test for both kinds of vehicle. Compare the whole opening ride in El Daba, Toujane and Matmata. |
| Campaign tracks between steps (issues 1299 and 1300) | [vehicle_view.c](../../tools/campaign/vehicle_view.c), `SpVehicleModel`, `SpVehicleStartFx` | Intermediate pictures moved the wheel traces and consumed queued dust early. | Sample the completed vehicle step once for marks and start its effects on the following step. Keep interpolation for the visible model. | Compare 510 steps of Toujane and El Daba with one and three pictures. Check the same track positions and dust starts, with no duplicate contacts. |
| Campaign vehicle impacts | [vehicle_damage.c](../../tools/campaign/vehicle_damage.c), `VehicleTouch` | A blocked push or a prone run-over took all remaining health. A truck could kill Price in El Alamein and leave the bunker shut. | Respect the mission’s active `magic_bullet_shield` on these two lethal contacts. Keep displacement, ordinary impact damage and player collisions. | Replay the vehicle contact at tick 3612. Check both kinds of contact, then remove the shield and repeat the blocked push in `Pedestrians`. |
| Campaign rocket attacks | [fight.gsc](../../tools/campaign/fight.gsc), `arrive` | At the Matmata gate a soldier could turn to fire on a nearby opponent during his scripted rocket attack. The gate then stayed shut. | Let the scripted attack finish before ordinary volleys or suppression throws can resume. The mission still controls the target and timing. | In Matmata, delay the soldier at the gate until the opposing squad is in sight. Check that the rocket hits the gate and the squad advances. The soldier script test also checks that ordinary combat resumes. |
| Campaign soldiers making room (issue 1302) | [actor.c](../../tools/campaign/actor.c), [player.c](../../tools/campaign/player.c) | The engine stored the mission’s `pushPlayer` order but let a stationary player block the Matmata gate opener indefinitely. | When the player alone blocks an ordered step, move them just far enough for the soldier to pass. Check other bodies, the player’s collision hull and the ground first. | Stand in the opener’s way at Matmata. Check his arrival and the gate explosion, then reload the next checkpoint. Test a wall, a ledge, a second body and a cancelled order. |
| Campaign routes around vehicles (issues 1304 and 1305) | [actor.c](../../tools/campaign/actor.c), [nav_route.c](../../tools/campaign/nav_route.c) | In Crossing the Rhine a soldier could turn back toward a road blocked by a vehicle. In the defense of Hill 400 a follower could walk up against the vehicle and stay there. Soldiers check the exit from the next junction as well as the approach. A vehicle in the way prompts a new route using its current position. |
| Campaign at a Windows drive root (issue 1273) | [entry.c](../../tools/campaign/entry.c), [win_paths.c](../../src/win32/win_paths.c), `Win_ConfigureFolders` | Rebuilding command text from a drive root made its trailing backslash escape a quote. | The campaign passes the two UTF-8 folders directly to the existing archive and home checks. The multiplayer command line is unchanged. | In the offline Windows guest, map the game folder to a drive letter and start the campaign with the drive root and a separate accented home. |
| Long game folders (issue 848) | [com_files.c](../../src/PC/universal/com_files.c), [files.c](../../src/PC/qcommon/files.c), [mac_common.c](../../src/Mac/Main/mac_common.c) | A complete file path could contain only 255 bytes. A folder could open successfully and later fail on a longer map or settings name. | Store up to 1,023 bytes plus the terminator for a complete path. Check each destination before writing and explain how to shorten an overlong path. Relative game names and network fields keep their existing limits. | [Native files](../../tests/platform/run_files.py) reads and writes files and reopens archives at five root lengths from 160 through 900 bytes. [Profiles](../../tests/fidelity/profiles.c) checks short buffers and both sides of the limit. |
| Saving preferences in a long home folder (issue 848) | [MacPreferences.c](../../src/Mac/Tools/MacPreferences.c), `MacPreferences_PutString` | With a longer path limit the old temporary name could lose its suffix and overwrite the preferences before copying them. | On Mac, Windows and Linux, reserve room for the whole suffix. Skip the write if the preferences path does not fit. | The file fixture updates one setting at 519, 520 and 900 bytes, checks another setting and a neighboring file, and checks that a 1,024-byte path leaves the working folder alone. |
| Order of overlapping surfaces | [`r_material_order.h`](../../src/PC/gfx_d3d/r_material_order.h), `MaterialDraw_Update`; [`r_material.c`](../../src/PC/gfx_d3d/r_material.c), `Material_Sort`; [`r_model_load_obj.c`](../../src/PC/gfx_d3d/r_model_load_obj.c), `R_AskForModelMaterials`; [`xmodel.c`](../../src/PC/xanim/xmodel.c), `XModelPrecache`; [`cm_load.c`](../../src/PC/qcommon/cm_load.c), `CM_LoadMap`; [`sv_init_mp.c`](../../src/PC/server_mp/sv_init_mp.c), `SV_SpawnServer` | Orders materials by their sort key and then by the address of their technique set, again after every frame that loaded something. Two that are equal in both keep the order the sort leaves them in. The sort is not stable, and the Mac game was built with another one than the Windows game. So the surface on top depends on the system, on how the map was reached and on what was loaded since. | Every system uses the sort of the Windows game, over the steps in which a player who joins a server loads the map, and keeps that order from the first picture on. Hosting gives the same order as joining. In the original, a hosted match has an order of its own, and it can change during a match. The DirectX 9 and DirectX 7 looks load different effects, so a few surfaces lie the other way round between the two. | Read from the Windows renderer and replayed: all 391 materials of Toujane stand in the same place. In 40 views of four maps, in both looks, a wall in the south of Toujane had 10,165 and 9,874 points that differ clearly from the original's picture and now has 1,848 and 1,383; no view got worse by more than three points. 21 loads each of Downtown and Carentan, by hosting, joining, a renderer restart, a map change and a change of the look, gave one order for each look, and the browser gave the Mac's order. The 15 stock maps have 389 pairs of overlapping materials that are equal in this way. [Issue 280](https://github.com/cod2unbound/cod2-unbound/issues/280), [issue 1211](https://github.com/cod2unbound/cod2-unbound/issues/1211) |
| Order of equal players and equal things to use (issue 1247) | [`g_main_mp.c`](../../src/PC/game_mp/g_main_mp.c), `CalculateRanks`; [`player_use_mp.c`](../../src/PC/game_mp/player_use_mp.c), `Player_GetUseList` | Leaves the order of equals to the sort of the system the game is built for. Players with the same score and deaths, and things to use whose scores are less than one point apart, stood in another order on a Mac than in the original Windows game. | Every platform takes the order of the Windows 1.3 game, which calls one sort for all of this (0x57ac90, from 0x4fca80 for the ranking and from 0x52e7cd and 0x52e907 for the use key). No score changes. The scoreboard's order of equal players is the server's; the use key decides which of two weapons lying at the same distance is picked up. The game's own server list keeps the system's sort: it is sorted again with every refresh, and there the original's sort would let rows that are equal in everything change places each time. | A Mac server with eight equal players ranked them 7 1 2 3 4 5 6 0 before and ranks them 1 2 3 4 5 6 7 0 now, as the original does. `tests/lp64/game/run.py --test use_list` has three things at one distance. |
| Mac OpenGL decal depth bias | [`lp64_device_render_state.inc`](../../src/Mac/DirectX_9/lp64_device_render_state.inc), `DeviceRenderState_Set` | Halves the constant polygon offset even though the projection and viewport already preserve the Direct3D depth scale. Decals can remain behind the surface they should cover. | Mac OpenGL uses the full constant offset. The slope term and the game's bias settings stay the same. | The projection maps the Direct3D clip depth to `2z - w`. At the default settings, the constant for a one-step material goes from −128 to −256 units of 24-bit depth. The slope remains −1. [Issue 1097](https://github.com/cod2unbound/cod2-unbound/issues/1097) |
| Original 1.3 chat background | [`cg_draw_mp.c`](../../src/PC/cgame_mp/cg_draw_mp.c), `CG_DrawChatMessages` | Selects the white material for Original 1.3, leaving a hard edge beside short messages. The original game draws this background with the HUD color bar. | Both editions use the registered `hudcolorbar` material, so short messages fade at the right edge. | The original game's registration writes the HUD color bar into the same material slot that the chat draw reads. A draw-submission check captured the white material on the previous Original 1.3 and legacy paths and the HUD color bar after the fix. CoD2x submitted the HUD color bar in both checks. [Issue 1096](https://github.com/cod2unbound/cod2-unbound/issues/1096). See the [browser comparison with Windows DX7](../../tests/browser/spectator.py) at matching demo snapshots. |
| Drawing command length | [`r_rendercmds.c`](../../src/PC/gfx_d3d/r_rendercmds.c), `R_AllocCmd` and `R_AllocCriticalCmd` | Writes the length of a drawing command into sixteen bits without a check. A longer one is stored with the wrong length. | The browser and the 32-bit variant leave out a command longer than 65,528 bytes. The Mac and Windows builds already do so in `R_AllocNativeCmd`. | The length field and the parameter in the same functions show the difference in size. |
| Effect flag terminator | `FxTemplate.c`, `PrimitiveTemplate_ParseFlags` | Allocates `strlen(line)` bytes for a token subsequently read with `%s`. A single flag spanning the line needs one more byte for the terminator. | Reserves the terminator on every target. | The allocation size and the string conversion in the same function establish the off-by-one. |
| Lightmap array bounds | `CDirect3DDevice.c`, `CDirect3DDevice_DrawIndexedPrimitive` | Checks the lightmap index against 31 before indexing the world's array, independently of its length. | Checks the actual lightmap count before reading a material's lightmap. | The array access uses the same world and index as the revised check. |
| Console enum completion | `cl_console_mp.c`, `ConDrawInput_DetailedDvarMatch` | Reads the enumeration branch of a dvar's domain for a two-argument completion even when the dvar has a different type. | Restricts the enumeration lookup to enum dvars. Other settings can be queried without interpreting their numeric limits as a string table. | The caller passes `domain.enumeration.strings` and `stringCount` to the completion routine. |
| Character cleanup declaration | `msg_mp.c`, `MSG_ReadString` | Declares the parameter of `I_CleanChar` as `int`. | Uses the same `char` argument type on both sides of the call when reading a message string. | The definition in `q_shared.c` takes `char`. |
| Retail key editor registration | `cl_ui_mp.c`, `CLUI_GetCDKey` | Declares the flags argument to `Dvar_RegisterString` as an unsigned int. | Uses the unsigned short accepted by the registry. Opening the key editor succeeds in the stock browser client. | The otherwise identical release trapped on opening this menu. GCC 14.2 produced identical stripped Linux i386 objects before and after the declaration change. |
| Offhand setting registration | `offhandweapons_mp.c`, `Dvar_RegisterFloat` declaration | Declares the flags parameter as `int`. | Uses the same flags type as the registration function when initializing the offhand HUD. | The definition in `dvar.c` takes `unsigned short`. |
| Script source declarations | `scr_animtree.c` and `scr_main.c`, `Scr_AddSourceBuffer` | Both callers declare a byte-pointer result, a writable byte-pointer third argument and an integer archive flag. | Uses the parser's character-pointer result, constant code position and single-byte archive flag when loading scripts and animation trees. | The definition in `scr_parser.c` specifies all three types. |
| Weapon accuracy parser declaration | `bg_weapons_load_obj.c`, `G_ParseWeaponAccurayGraphs` | The weapon loader declares an integer result for a function returning `Bool`. | Tests the parser result with the declared return type when loading weapon definitions. | The implementation in `g_weapon_load_obj.c` returns `Bool`. |
| Effect attachment orientation | `FxPrimitives.c`, `FX_GetBoneOrientation` callers | Reads a Boolean result as an integer and casts the attachment record to an integer pointer. | Passes the attachment record with its declared type and uses the Boolean result when an effect loses its attachment. | `FxUtil.c` defines the function with a constant `FxBoltInfo` pointer and a `Bool` result. |
| Static model flags | `r_bsp_load_obj.c`, `XModelGetFlags` declaration | The map loader expects an integer result. | Reads the unsigned byte of flags returned by the model helper. | The definition in `xmodel_utils.c` and the declaration in `xanim_funcs.h` agree. |
| Model control tags | `g_misc_mp.c`, `DObjSetControlTagAngles` declaration | Supplies a short tag identifier and declares a void result. | Uses the same tag width, object type and result type as the animation helper. | The definition in `dobj.c` and the declaration in `xanim_funcs.h` agree. |
| Quit-on-error result | `common.c`, `QuitOnError` declaration | Reads an engine Boolean as a `qboolean`. | Reads the declared result when deciding whether to quit after an engine error. | The definition in `assertive.c` returns `Bool`. |
| Settings registration and iteration | `cg_main_mp.c`, `cg_newDraw_mp.c` and `dvar_cmds.c` | Callers redeclare registration flags as integers. The command layer also widens the domain type and Boolean setter argument, and casts an unprototyped visitor for each call. | Uses the declared widths when registering HUD settings or handling console commands. The visitor takes the setting name directly. | The definitions in `dvar.c` and the call on `dvar->name` in `Dvar_ForEach` establish the types. |
| Renderer text callbacks | `com_math.h` and `cl_scrn_mp.c`, `DrawText` and `DrawConsoleText` | The renderer export table and screen call sites use void-returning function types on 32-bit builds. | Matches the integer-returning renderer functions when drawing text during demo recording or drawing the console. | Compare the export table assignments in `GetRefAPI` with the screen callback declarations. |
| Model iteration callbacks | `r_model.c`, `R_ReleaseModel` and `R_OptimizeModel` | Goes through a union-valued callback parameter while the enumerator passes an asset pointer. | Receives the asset pointer directly and validates the model before releasing or optimizing it. | `DB_EnumXAssets` accepts `XAssetEnum`, a callback taking two pointers. `XModelBad` takes a model pointer. |
| Server animation object creation | `g_main_mp.c`, `G_CreateDObj` | Reads a result from a function that creates a server object and returns void. | Calls the creation function and supplies the wrapper's own result. | The definition in `dobj_management.c` returns void. |
| Script system initialization | `scr_funcs.h` and `scr_vm.c`, `Scr_InitSystem` | Declares and defines a zero-argument initializer where game startup passes the system index. | Accepts the argument used by startup and retains the existing shared initialization steps. | The game calls `Scr_InitSystem(1)` in `g_main_mp.c`. |
| Queued game message opcode | `g_client_script_cmd_mp.c` and `g_scr_main_mp.c`, player and global print commands | Holds the result of `va` as the opcode across message construction, which can reuse formatting buffers. | Keeps the two fixed opcodes in string literals until the complete message is formatted. | Both print routes call `Scr_MakeGameMessage_core`, which constructs the message before its final `va` call. |
| BSP tree declaration | `r_bsp_load_obj.c`, `R_FinishLoadingAabbTrees_r` | On legacy builds the forward declaration takes a byte pointer while the definition takes a tree pointer. GCC rejects the translation unit. | Uses the tree pointer for both and shares the wrapper across targets. | GCC 14.2 rejected the 32-bit Linux object before this change and produced an ELF i386 object after it. |
| Main thread query | `cl_console_mp.c` and `cl_scrn_mp.c`, `Sys_IsMainThread` | Reads an integer result where the thread helper returns a byte. | Tests the declared Boolean result before drawing on the main thread. | `win_threads.c` defines the return type as `Bool`. |
| Graphics object cleanup and state changes | `r_init.c`, `r_material.c`, `r_material_load_obj.c`, `r_staticmodelcache.c`, `r_xsurface_optimize.c` and `rb_shade.c` | Several virtual calls use void or integer signatures for methods returning a reference count or status. Vertex buffer lock failure and model teardown duplicate the release call. | Uses the Direct3D reference-count result and calling convention for release, and the status result for buffer unlock and render state calls. Surface cleanup uses the same typed vertex buffer helper as other callers. | The Release methods in the Direct3D implementation return `ULONG`. The buffer wrapper declares Unlock as `HRESULT`. |
| Server snapshot client indexing | `sv_snapshot_mp.c`, archive and snapshot client lookups | Steps through clients in fixed increments of 495372 bytes, while `SV_Startup` allocates the array using the compiled client type. | Selects the intended client after slot zero in both patches. Cached-client indexing also uses its record type. | A GCC 14.2 ILP32 build measured client sizes of 495380 bytes for patch 1.0 and 725092 for patch 1.3. Cached clients were 9992 bytes in both. |
| Server initialization and allocation | `sv_init_mp.c`, `SV_Startup`, `SV_ChangeMaxClients` and `SV_SpawnServer` | Reads the dedicated flag relative to the import slot. Declares the persistence query as returning a pointer and gives the connection helper a narrower script identifier. | Reads the setting through its dvar and matches the game functions' signatures. Entity and client snapshot allocations use their element sizes. | The game defines `G_GetSavePersist` with an integer result and `ClientConnect` with an integer script identifier. Both ILP32 patches measured snapshot elements of 240 and 92 bytes respectively. |
| Script field and builtin callbacks | `g_client_fields_mp.c`, `g_client_script_cmd_mp.c`, `g_scr_main_mp.c`, `g_funcs.h` and `scr_vm.c` | Several script callbacks fabricate a C return value or forward a value from a void stack-writing helper. | Returns script values on the VM stack and uses a void callback at dispatch. The entity-method path supplies its entity reference and the field access path supplies the client and field. | `VM_CandidateCompleteCall` consumes the VM state after dispatch. The field table invokes void setters and getters. |
| Boolean results read as integers | `common.c` (`QuitOnError`), `bg_weapons_load_obj.c` (`G_ParseWeaponAccurayGraphs`), `cl_console_mp.c` and `cl_scrn_mp.c` (`Sys_IsMainThread`) | Declares a function that returns a one-byte `Bool` as returning an integer and tests the whole result register, whose upper bits the function does not set. | Declares the `Bool` result, so the caller tests the byte the function returns. The Mac code is unchanged; the Windows build tests the byte. | `assertive.c`, `g_weapon_load_obj.c` and `win_threads.c` define the functions with a `Bool` result. |
| Query allocation | [`CDirect3DDevice.c`](../../src/Mac/DirectX_9/CDirect3DDevice.c), `CDirect3DDevice_CreateQuery`, `Q_Release` | If allocation fails, query initialization writes through a null pointer. | Returns `E_OUTOFMEMORY` before initializing the query. A player avoids a crash on this failure path. The release braces and omitted unused `Type` cast also differ in source. | The Linux i386 object matches upstream after stripping debug and reversing only the allocation check. This control retains the braces and cast changes. |
| Clipboard byte | [`cl_keys_mp.c`](../../src/PC/client_mp/cl_keys_mp.c), `Field_PasteClipboard` | A clipboard byte such as `0xe9` reaches `Field_CharEvent` as a negative value on signed-char targets and is rejected as a control character. | Converts the byte to `unsigned char`. Extended characters in the game's encoding survive paste. | Reversing the cast alone reproduces the stripped upstream Linux i386 object. |
| Image filter pass limit | [`rb_imagefilter.c`](../../src/PC/gfx_d3d/rb_imagefilter.c), `RB_GenerateGaussianFilterChain` | Always allows 16 passes even when glow has already used one. Downsampling can also run with no passes left. | Mac, Windows and browser clients keep the existing filter order and stop at the remaining capacity. Ordinary blur and glow settings keep their original passes. No observed gameplay failure motivated this change. | [Image filter test](../../tests/lp64/renderer/imagefilter.c), `pass-budget`, issue 557; it fails against `ac5ec7ac` and passes after, in both editions. Mac Metal pictures of Toujane at the default glow and with `r_blur 2`, both editions: the change differs from `ac5ec7ac` by 0.12 to 0.17 of 255 on average, the same as two pictures of one build taken a second apart (0.13 to 0.18). |
| Screenshot queue | [`r_screenshot.c`](../../src/PC/gfx_d3d/r_screenshot.c), `R_ScreenshotCommand`, `R_HasPendingScreenshot`, `R_CapturePendingScreenshotBeforePresent` | One pending slot holds the filename and delay. A second request overwrites the first and resets its delay. | Holds requests in a queue with their own filename and delay. Closely spaced requests can each produce a screenshot. | Reversing the queue alone reproduces the stripped upstream Linux i386 object. |
| Server cache lengths | `cl_ui_pc_mp.c`, `LAN_SaveServersToCache` and `LAN_LoadCachedServers` | On the legacy path the header records only the global array length. The reader expects the combined length. Both functions use fixed prefixes of the arrays and the reader rejects a full table. | Stores both complete arrays with their combined size, accepts a full table and restores complete entries from previous 32-bit files. A truncated file clears the counts. | The GCC 14.2 i386 round-trip failed before the change. The corrected full-table, old-format and truncated-file checks pass. The native arm64 round-trip and truncation checks also pass. |
| Favorite selection | [`ui_main_mp.c`](../../src/PC/ui_mp/ui_main_mp.c), `UI_RunMenuScript` for `deleteFavorite` | Copies the selected row before refreshing the count. A rebuild can reset selection while deletion still uses the old index. | Refreshes first, then reads and bounds-checks selection. If the rebuild clears selection, deletion stops before removing a favorite. | Reversing the call order alone reproduces the stripped upstream Linux i386 object. |
| Fatal error text (issue 1185) | [`common.c`](../../src/PC/qcommon/common.c), `Com_ErrorCleanup`, `Com_Init` | A message the game knows by a name, such as `EXE_ERR_INVALID_CD_KEY`, reaches the fatal error box as that name, and an error during startup is passed on as a format string. | Every client looks the name up, so the box shows the game's sentence. The message is passed as text, on servers too. Without the archive that holds the sentences the name stays. | The Windows CoD2x client on Windows 11: a join without a CD key shows the sentence, and the name when `localized_english_iw09.iwd` is missing. The Mac clients of both editions, with Metal: the same join to a made-up address shows the sentence, and the game ends with status 1 after OK. |
| Fatal exit status | [`mac_main.c`](../../src/Mac/Main/mac_main.c), `Sys_Error`, `Sys_Quit` | Normal cleanup exits with status 0 after a fatal error. | Stores status 1 before fatal cleanup. Launchers, shells and service supervisors can distinguish failure from normal shutdown. Players still get the fatal error message. | Reversing the status change alone reproduces both stripped upstream Linux i386 entry-point objects. These are the client and dedicated compile targets that the ordinary build never reaches. |
| Too many menus and the log of a fatal error (issue 1216) | [`ui_shared_obj.c`](../../src/PC/ui/ui_shared_obj.c), `Menu_New`, `UI_TooManyMenus`; [`ui_shared_mp.c`](../../src/PC/ui_mp/ui_shared_mp.c), `UI_AddMenuList`; [`common.c`](../../src/PC/qcommon/common.c), `Com_LogFatalError`, used by `Com_Init` and `Com_ErrorCleanup` | The game loads 128 menus. One more ends it with "Menu_New: Out of memory." or "UI_AddMenu: Maximum number of menus 128 exceeded." The log file stops before an error that ends the game. | The limit stays. Both places say "The mod … has more menus than the game can load (128). Play without this mod, or ask its author for a version with fewer menus.", or name the main folder when no mod is loaded. An error that ends the game is written to the log file as well, on every native system and on servers. | Mac, both editions, a mod with 700 menus: started with it, the error box and the log have the sentence; sent by our dedicated server during a join, the menu comes back without the mod and shows it. A mod with 70 more menus starts. `tests/lp64/ui/menufiles.c`, case "too many menus, again and again". |
| Specularity prototype | [`r_image_load_obj.c`](../../src/PC/gfx_d3d/r_image_load_obj.c), `Image_Load` and its declaration of `Image_BuildSpecularityMap` | Declares the first parameter as `int` at the call site even though the [definition](../../src/PC/gfx_d3d/r_specularityimage.c) takes `float`. | Declares the same `float` parameter type as the definition. The current call passes zero. The Linux i386 build showed no player-visible change. | Source inspection confirms the type mismatch. The stripped Linux i386 object matches upstream. |
| Renderer helper declarations | [`D3DXTex.c`](../../src/Mac/DirectX_9/D3DXTex.c), `D3DXTex_SetupView`, and [`r_water.c`](../../src/PC/gfx_d3d/r_water.c), `RB_UploadWaterTexture` | The reconstructed C can call `gluOrtho2D` and `sqrtf` without their declarations in some native builds. | Declares the four-double, void-returning GLU helper and includes the standard prototype for the float-taking, float-returning square root. | Apple arm64 text and relocations match before and after. The include-free legacy projections have no new differences for these declarations. |
| Map loader prototypes | [`r_loadworld_new.c`](../../src/PC/gfx_d3d/r_loadworld_new.c), `R_LoadWorldInternal` | Calls functions that take `GfxBspLoad *` through a function pointer type that takes `void *`. The `R_LoadCells` declaration also omits the legacy register convention used by its definition. | Calls each loader through its declared type and gives `R_LoadCells` the matching register convention. This removes undefined behavior from loading map geometry. | MinGW diagnoses the incompatible call before the fix. Apple arm64 text and relocations match before and after. GCC 14 produces the same stripped Linux i386 object at the upstream base, the reviewed commit and the Windows integration baseline. |
| Directory size split | [`MacWin32.c`](../../src/Mac/Tools/MacWin32.c), `FindFirstFileA`, `FindNextFileA` | Shifts the file size right by 32, which is undefined with a 32-bit `st_size`. | Widens the signed size to `int64_t` before the split. Native Windows already reads directories through its Unicode file layer and skips this emulation. | The i686 Windows probe reports the two invalid shifts before the fix. Apple arm64 text and relocations match before and after. |
| Thread locals after a wait | [`scr_vm.c`](../../src/PC/script/scr_vm.c), `VM_RestoreLocalVarsFromSibling`, called by `VM_Resume` | Rebuilds no local cache when the waiting thread's local object has id 1 or 2. The thread resumes with none of its parameters or locals. | Walks the local object's children for every id. A level whose script thread is given id 1 or 2 after a level change keeps that thread's values. Before, such a thread read its parameters as undefined; on `mp_burgundy` that stopped the level load with "undefined is not an array index" whenever the log file or `developer` was on. | Mac 1.3 `VM_Resume` walks the siblings with no id test, at `0x86b33` for the resumed frame and `0x86cc4` for its callers. A diagnostic build caught local id 2 resuming with 0 of its 8 locals, followed by the same error. |
| Web download after a map restart | [`sv_client_mp.c`](../../src/PC/server_mp/sv_client_mp.c), `SV_ExecuteClientMessage`, `SV_BeginDownload_f` | A client fetching a file from the server's web redirect (`sv_wwwDownload`, with `sv_wwwDlDisconnected 0`) is still marked as downloading from the web after a map change. The new map's download request is then never answered. After `map_restart` or `fast_restart` the server reads that client's commands only while a server download is open, so the client's `wwwdl done` and `donedl` are dropped and it never gets the new gamestate. Either way the client waits on the connecting screen with no error until the player reconnects. | A new download request ends the earlier web download, and the commands of a client downloading from the web are read after a map restart as a server download's are. The download goes on through a map change or restart, the client gets the new gamestate when it is done, and the player joins. | Live Mac test on 127.0.0.1 (Original 1.3 server and client, a 3 MB mod over a slow local web server): `map`, `map_restart` and `fast_restart` during the download left the client waiting for 150 seconds before the change, and after it the client joined without help about 25 seconds later. Stopping and starting the server process still ends the download with the original's "Server Disconnected" and a working reconnect, before and after. The retail Mac 1.3 server takes the same two paths: its `SV_BeginDownload_f` leaves the flag set, and its `SV_ExecuteClientMessage` reads commands with an outdated id only while a download name is set. |
| Web download stall end | [`dl_main.c`](../../src/PC/qcommon/dl_main.c), `DL_BeginDownload`, `DL_DownloadLoop`, `DL_HeaderCb`, `DL_WriteCb` | Ends a download from a server's web address after 30 seconds without a header or data only in the Mac build. The Windows build has a 30-second limit for connecting and none after that, so a download that stops part way keeps the player on the download screen until they leave. | Every native build ends it after 30 seconds without a header or data, by the engine's own clock, and the download then fails or is tried again as below. (An ftp address is no longer downloaded: see Web download addresses.) | `tests/hardening/web_download.py`, which compiles `dl_main.c` as the Mac build and as the Windows build compile it: against `ac5ec7ac` the Windows projection of a stalled download was still running after 75 seconds in both editions, the Mac projection ended at 30 seconds; with only this change both ended at 30 seconds. With the Windows build's static libcurl under Wine, the code at `ac5ec7ac` was still waiting after 75 seconds; now it tries again after 31 seconds. |
| Web download retry, resume and checks | [`dl_main.c`](../../src/PC/qcommon/dl_main.c), `DL_StartRequest`, `DL_FirstBody`, `DL_WebTryFailed`, `DL_WebDone`, `DL_HasRoom`; `Sys_DiskFreeBytes` in [`linux_common.c`](../../src/unix/linux_common.c) and [`win_files.c`](../../src/win32/win_files.c) | One request. Any failure ends the web download and the game server then sends the file over the game connection, which is slow; a cut transfer is not continued. Whatever the web host answers with status 200 is installed as the file, a web page included, and a file of another size is used. Nothing checks the disk first. A failed download leaves its partial temporary file. | A temporary failure (the connection cut, a timeout, 30 seconds without data, or 502, 503 or 504) is tried once more after a second, continuing from the bytes already written with a Range request tied to the first answer's ETag or Last-Modified date (If-Range); a web server that ignores ranges, or whose file changed, sends it whole and the file starts again. 403, 404, a refused connection and an unsupported address are not retried. An answer that does not start as a zip archive is refused at its first bytes; the finished file must not be empty, must start as a zip archive and must have the size the game server announced. When the size is known and the disk has no room, nothing is written. A download that still fails is removed and falls back to the game server as before. The messages between client and server are unchanged, and zPAM files from CoD2x's own site keep their own rules. | `tests/hardening/web_download.py`, 16 cases in each of the Mac and Windows projections, both editions: 32 of 32 pass; against `ac5ec7ac` 28 of 32 fail (no second request, a web page and a file of the wrong size installed, partial files left, no disk check). The ftp case makes libcurl refuse ftp, as the Windows build's does, and fails within milliseconds; with the Windows build's own libcurl under Wine it fails in under 0.1 seconds, before and after this change, which before it left an empty file. Live Mac test (`tests/hardening/web_download_live.py`, our dedicated server and Metal client on 127.0.0.1, both editions): a cut transfer went on from the byte it had reached (206), a web server that ignored the range or whose file changed sent it whole, a 503 was tried again, a stall ended after 30 seconds and went on; a 404, a web page and a transfer cut twice fell back to the game connection; every case ended in the match with the server's file. Against `ac5ec7ac` each of these waited for the game connection instead, and the web page was installed and then asked for again 86 to 93 times in two minutes. Built with the Windows build's static libcurl and run under Wine, 16 of 16 cases pass in each edition. |
| A server that needs PunkBuster | [`cl_main_mp.c`](../../src/PC/client_mp/cl_main_mp.c), `CL_ConnectionlessPacket`; [`common.c`](../../src/PC/qcommon/common.c), `Com_SetErrorMessage`; [`ui_main_mp.c`](../../src/PC/ui_mp/ui_main_mp.c), `UI_RunMenuScript` | The server refuses with "PunkBuster must be Enabled before joining this server" and sends the player to the Multiplayer Options, where the original can turn it on. | This game has no PunkBuster, so nothing can be turned on. The error box is titled "This server needs PunkBuster" and says that the server lets nobody in without it, in the join from the game's own list as well. The server's sentence stays in the log. The game still tells the server truthfully that it has no PunkBuster. | `tests/online/run.py` suite `map_loading`, both editions: the refusal gives our sentence and the log keeps the server's; another refusal is shown as it came. |
| Web download failure reason | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_WWWDownload`, `CL_ParseWWWDownload` | "Download failure while getting '<address>'", in the console or, when the server disconnected the player for the download, in the error box, with no cause. | The same line ends with the cause when it is known: not found, the web server refused it, the address did not answer, no data for 30 seconds, the connection was cut, not a game file, the file is not the size the server announced, not enough disk space. "Failed to initialize download" names its cause too. No translated text is added. | Live Mac test: the error box reads "Download failure while getting '…': not found" for a missing file. |
| Server download address | [`sv_client_mp.c`](../../src/PC/server_mp/sv_client_mp.c), `SV_WWWRedirectClient`, `SV_WWWDownload_f` | Sends players `sv_wwwBaseURL` + "/" + file without looking at the address: an empty one gives a link with no host, one ending in "/" gives "//". The line for a failed web download names the file after the name was cleared, so it reads ''. | An empty address means no web redirect: the server sends the file over the game connection. An address ending in "/" gets no second one. The failure line names the address the player could not download. | Live Mac test with our dedicated server: with an empty address the client got the file over the game connection and played; with an address ending in "/" it fetched `…/whole/dl1022/dl1022.iwd` and played. |
| Refused download address | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_ParseWWWDownload` | (No refusal: the original follows any address.) Our client refuses an address that is not http, https or ftp, and a file name that leaves the game folder, but then answered the server with "fail" alone, which the server reads only after "ack", so the server dropped the player ("Server Disconnected"). | The client answers "ack" and then "fail", as when a download cannot start, and the server sends the file over the game connection. | Live Mac test: a server whose `sv_wwwBaseURL` has no "http://" ended in "Server Disconnected" against `ac5ec7ac` (seen there with an empty address, which our server no longer sends); now the player gets the file from the server and plays. |
| Transfer past 64 MB | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_ParseDownload`, `CL_DownloadBlockNumber` | The server numbers the 2,048-byte blocks of a transfer in 16 bits; the client compares the signed 16 bits with its own count, so from block 32,768 they never match: a map or mod sent by the game server stops for good at 64 MB, and later wrapped numbers can be taken for a redirect or a new file. | The block is the one the 16 bits stand for nearest the block expected, once a transfer is under way. Nothing changes in what travels between client and server. | `tests/hardening/download_block.c`: every block of a 200 MB transfer and both wraps. Live Mac test (`web_download_live.py`, sessions `large64` and `large128`, our dedicated server with no web address, `sv_fps 200` to send faster): against `ac5ec7ac` a 69,210,482-byte mod stopped at 67,104,768 bytes (32,767 blocks) in both editions; now a 136,319,346-byte mod (past both wraps) arrives whole and the player is in the match, in both editions. |
| Newly installed file | [`com_files.c`](../../src/PC/universal/com_files.c), `FS_ConditionalRestart`, `FS_IwdArrived`; [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c) | A downloaded file is mounted only when the whole batch ends. In the Original edition the file system restarts at a join only for a new game folder or checksum feed, so after one file arrived and the next failed, the next join asked for the first one again, without end. (The CoD2x edition restarts for its own reasons.) | A file installed from the web address or the game server marks the file system for a restart at the next join. | Live Mac test, session `more`, case `second-missing` (the mod from the web address, the map missing there), Original edition: against `ac5ec7ac` and without this change the server sent the mod over the game connection four times in two minutes, once after each failure of the map; with it, never, and the map comes over the game connection and the player is in the match (both editions). |
| Older copy on the web host | [`com_files.c`](../../src/PC/universal/com_files.c), `FS_DownloadMatchesServer`; [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_WWWDownload` | Whatever archive the web host sends under the file's name is installed. An older copy is still not the server's file, so the next join downloads it again, without end. | A file from the web address whose archive checksum (the one the file system computes) is not the one the server lists counts as a failed web download: it is removed, the player is told "not the version the server uses", and the game server sends the file. Files from CoD2x's own site keep their own checks. Together with the archive and size checks above, any wrong file from the web host ends in the game server's copy. | Live Mac test, case `older` (the host serves another version of the same size): against `ac5ec7ac` the client asked for it 92 times (Original) and 83 times (CoD2x) in two minutes; now once, with "not the version the server uses", then the game server sends it and the player is in the match, in both editions. |
| Web failure while disconnected | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_RetryWWWFromServer`, `CL_ReportWWWRetry`, `CL_WWWDownload` | When a server disconnects players during web downloads (`sv_wwwDlDisconnected`) and the download fails, the player gets "Download failure while getting …" and has to turn web downloads off and reconnect by hand; reconnecting as before fails the same way. | The client reconnects once; when the same server sends it to the same file within a minute, it answers that the web download failed, and the server sends the file over the game connection. A failure on the player's own disk (no room, cannot write) ends the join: see the next row. | Live Mac test, cases `missing-disconnected` and `second-missing-disconnected`: against `ac5ec7ac` an error box, and the same error after a reconnect by hand; now the file comes over the game connection and the player is in the match. |
| No room for a download (issue 1214) | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_DiskLacks`, `CL_CannotKeepFile`, used by `CL_ParseDownload`, `CL_ParseWWWDownload` and `CL_WWWDownload`; [`dl_main.c`](../../src/PC/qcommon/dl_main.c), `DL_FailureIsLocal` | A web download that does not fit on the disk is asked for again from the game server, which sends it slowly until the disk is full; the player then reads "the file could not be written", or only "Server Disconnected". A file from the game server is not checked against the disk at all. | The join ends at once when this computer cannot keep the file, whoever sends it. Before a file from the game server is written its size is compared with the free space, as for a web download. The error box reads "Not enough room for …. Free some space on this computer, then join again.", or "Could not save …. Check that the game can write to its folder, then join again." No second transfer starts and no partial file stays. Nothing changes in what travels between client and server. | Live Mac test, both editions, our dedicated server and the player's folder on a small disk: no room at the start, from the web address and from the game server; a disk that fills on the way; a server that lets the player go for the download; and room again. The box comes within a second, the folder holds no part of the file, and with room again the player gets the file and is in the match. Before, the slow transfer filled the disk first. `tests/hardening/download_parse.c` and `tests/online/www_download.c` hold the cases. |
| Next file before a reconnect | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_WWWDownload` | With `sv_wwwDlDisconnected`, after a file arrives the client starts the next file of the old list and the reconnect cancels it. | The batch ends there (the file system restarts for the new file) and the reconnect brings the new list. | Live Mac test, case `two-disconnected`: against `ac5ec7ac` the Original edition joined with only the custom map and without the mod; now both files arrive from the web address and the player is in the match, in both editions. The cancelled transfer itself leaves no line in either log, before or after. |
| Maps referenced by a non-pure CoD2x server | [`com_files.c`](../../src/PC/universal/com_files.c), `FS_NonPureReferencedIwd`, `FS_AddIwdFilesForGameDirectory` | CoD2x 1.4.6.8 uses the loaded archive list to admit a server's custom map from `main/`. A non-pure server leaves that list empty. The client can download a map from that server, leave the archive out of its search paths, and request it again indefinitely. | When the current remote non-pure server sends an empty loaded list, the client can also mount a referenced archive whose folder, name and checksum match the server's reference. This includes the checksum-suffixed name used when a different local copy exists. The existing pure-server, demo and Create Server rules still apply. | In a Mac Metal CoD2x session, a non-pure server's map in `main/` was requested again after installation before the change. After it, the client downloaded the archive once, played the map and rejoined without downloading it again. |
| Web download size limit | [`dl_main.c`](../../src/PC/qcommon/dl_main.c), `DL_WriteCb`, `DL_FirstBody`; [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_ParseDownload`, `CL_RefuseDownload`; [`files.c`](../../src/PC/qcommon/files.c), `FS_SV_DownloadProblem` | The size the game server announces is compared only when a download ends: a web reply without a length keeps writing past it while data arrives, a reply over 2 GB loses its progress and resume position, and over the game connection a negative or oversized block is written, a block the disk did not take is acknowledged, and the file is installed at the end whatever its length or content. | Nothing is written past the announced size (or the web server's own size, or 2 GB, the most the game's messages can carry), checked before each write, and a larger reply is refused at once. Over the game connection a negative block or one over 2,048 bytes, data past the announced size and a block the disk did not take end the download with the reason; the finished file is installed only with the announced size and as a game archive, otherwise it is removed and the player is told why. | `tests/hardening/web_download.py` cases `overlong`, `huge3`, `huge5` (and their https forms): against `becc74c2` the file grew to 9,003,008 bytes for a 614,532-byte announcement and the 3 GB and 5 GB replies were tried twice; now each fails at once with the file never past its size. `tests/hardening/run.py` test `download_parse`: against `becc74c2` a negative, an oversized and a past-the-size block, a refused write, a short file and a web page were each acknowledged or installed; now each is refused. |
| Web download addresses | [`dl_main.c`](../../src/PC/qcommon/dl_main.c), `DL_StartRequest` | The download follows a web server's redirect to another kind of address (libcurl allows ftp). The Mac build also downloads from an ftp address. | Every address of a download, the first and each redirect, must be http or https; an ftp address or redirect fails with "this kind of address is not supported" and the game server sends the file, as on Windows. A libcurl that cannot be held to that downloads nothing. | `web_download.py` cases `redirftp` and `https-redirftp`: against `becc74c2` the download connected to the ftp address after the redirect; now it never does. |
| Https web downloads (CoD2x edition) | [`dl_main.c`](../../src/PC/qcommon/dl_main.c), `DL_BeginDownload` | CoD2x 1.4.6.8's game cannot fetch an https address. Our CoD2x edition sent every https address down the path of CoD2x's own zPAM downloads, without retry, resume, the space and size checks or removal of a partial file. | Only the zPAM download's own marker picks that path. An https address of a server is an ordinary web download with every check an http one has. | `web_download.py` https cases, CoD2x edition: against `becc74c2` a cut, a 503 and a stall were not tried again, a web page, a missing file and a cut left files, a wrong size and no disk space were installed; now all pass, as in the Original edition. The test's TLS stand-in uses a certificate only the test program trusts, so the game itself was not pointed at it. |
| Outside web page request | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_ParseWWWDownload`; [`cl_web_question.c`](../../src/PC/client_mp/cl_web_question.c), [`cl_web_address.c`](../../src/PC/client_mp/cl_web_address.c), [`cl_box.c`](../../src/PC/client_mp/cl_box.c); `Sys_OpenWebPage` | A server can ask the client (flag 2 of its redirect) to fetch a file from a web page: the original opens whatever address the server sent with the system's handler and quits the game. CoD2x 1.4.6.8 does the same. | The connection ends as before, but the game keeps running and asks over the main menu, in the look of its own pop-ups: "Open this web page?", with the file, the host and the address. The page opens in the browser only on Yes. No is chosen at first, Escape means No, and a key or button that was already down, or is pressed in the first half second, does not count. Only http and https addresses are offered, with a plain host, no name or password before it and no character an address may not hold; the same checked copy is shown and opened. For any other address nothing is offered and the error box says so without showing it. | `tests/hardening/run.py` tests `web_address` (the table of addresses) and `www_redirect` (the request, the box, its keys and pointer, with a stand-in for the opening call). Against `becc74c2` an http and a file address were both handed to the system and a quit was queued; now nothing is opened without Yes, and with Yes exactly the address shown. |
| Download file creation | [`com_fileaccess.c`](../../src/PC/qcommon/com_fileaccess.c), `FS_FileOpenInside`; [`dl_main.c`](../../src/PC/qcommon/dl_main.c); [`files.c`](../../src/PC/qcommon/files.c), `FS_SV_FOpenDownloadWrite` | A download's temporary file is opened with an ordinary write, which follows a link of that name and replaces whatever it points to. | An older entry of that name (a file or a link) is removed first and the temporary file is created new. On Mac and Linux it is created exclusively, never through a link, and its folder must lie inside the game's writable folder; on Windows it is opened through the game's file layer, which refuses to write through a link, a junction or a hard link. | `web_download.py` cases `link` and `outside`: against `becc74c2` the file a link pointed to was overwritten and a file outside the folder was written; now neither. |
| Download names that do not fit | [`sv_client_mp.c`](../../src/PC/server_mp/sv_client_mp.c), `SV_BeginDownload_f`, `SV_WriteDownloadToClient`, `SV_WWWRedirectClient`; [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_ParseWWWDownload` | The server cuts a requested name to 64 bytes and looks for the cut name, and cuts its web address plus the name to 255 bytes; the client cuts a long address or local name. | The server refuses a name that does not fit with a console line and a reason for the player, and sends the file itself when its address would be cut; the client refuses an address or a local name that does not fit, and the server sends the file. | `run.py` tests `download_names` and `www_redirect`: against `becc74c2` a 70-byte name was looked up cut short and a 290-byte address was sent cut; now both are refused with their reasons. |
| zPAM files with downloads off (CoD2x edition) | [`sv_client_mp.c`](../../src/PC/server_mp/sv_client_mp.c), `SV_WriteDownloadToClient`; [`cod2x_zpam.c`](../../src/PC/server_mp/cod2x_zpam.c), `SV_Cod2xZpamManagedDownload` | With `sv_allowDownload 0` and `sv_wwwDownload 1` every file a player lacks is sent to the web address, as in the original and CoD2x 1.4.6.8. A competitive server's web address is zPAM's own site, which does not have the host's files. | With the server's downloads off only zPAM's own packs go to the web address; the host's own files are refused as the switch says. The Original edition keeps the original's order. | `run.py` test `download_names`: against `becc74c2` the host's map was redirected with downloads off; now only `zpam333.iwd` and `zpam_maps_v3.iwd` are. |
| Non-pure map after a drop (CoD2x edition) | [`com_files.c`](../../src/PC/universal/com_files.c), `FS_ConnectionIwdMounted`; [`cl_main_mp.c`](../../src/PC/client_mp/cl_main_mp.c), `CL_Disconnect`, `CL_ShutdownAll` | (Follows the row above.) The Disconnect command rebuilt the file system without the non-pure server's archive; a drop, a timeout or the server going away did not, so the menu read from it and Create Server offered its map. | Any end of the connection, except the disconnect a web download makes on purpose, releases the archive once the menus and renderer are shut down. | Mac Metal session with the server killed while the player was in the match: against `becc74c2` the menu's search path still held the archive and Create Server selected its map after "Server connection timed out"; now the archive is unloaded and Create Server reports the map missing. |
| Record of installed downloads | [`files.c`](../../src/PC/qcommon/files.c), `FS_RecordDownload`; [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_ParseDownload`, `CL_WWWDownload` | (No record.) | Each file a download installs is added to `server-downloads.txt` in the writable game folder: the line `cod2-unbound-downloads 1`, then `<size> <game path>` per file, written once the file is checked and in place, never through a link; errors are ignored. The launchers list only files that match it. | `run.py` test `download_record`. |
| Archive lifetime for thread locals | [`scr_vm.c`](../../src/PC/script/scr_vm.c), `VM_TerminateStack`, `VM_TrimStack`, `Scr_Init` | A canceled wait in the legacy 32-bit VM can leave cached locals behind after the thread ends or its locals are cleared. A later restore can select the old entry by its recycled thread ID. | Clears the cache entry when a saved stack is terminated or trimmed and resets the cache with the ID allocator. The next restore uses the live locals, including when cancellation resumes a caller. The cache is used by the legacy reference builds. | A 32-bit regression check using the VM code and test stand-ins failed four cancellation and trimming cases before the fix. All four, a normal resume and the caller handoff passed afterwards. |
| Script parser counter size | [`bss.c`](../../src/blobs/bss.c) and its [generated snapshot](../../build/lp64_gen/bss_native.c), `yy_start`, `yy_n_chars`, `yy_did_buffer_switch_on_eof`, `yyleng`, `yynerrs` | Defines the five counters with pointer-width storage. The parser accesses them as `int`. | Defines each counter as `int`. The native definitions agree on four bytes and the i386 size stays four bytes. No player-visible change was observed. | GCC 14 and GNU ld report five 4-to-8-byte discrepancies before the fix. Both Linux dedicated editions link with four-byte symbols after the fix. |
| Material colour fallback | [`r_material_load_obj.c`](../../src/PC/gfx_d3d/r_material_load_obj.c), `Material_SetPassShaderArguments_impl` | Compares a fallback sampler's name with `materialColor` after `Com_Parse` has read the following tokens into the same buffer, so the comparison never matches and the constant is dropped. | Reads the name before parsing on. A `materialColor` fallback constant reaches `env[0]`, where the native channel mixer reads its weights. | `Com_ParseExt` in `q_parse.c` returns the parse level's single `token` buffer. |
| Follow banner without a next snapshot | [`cg_draw_mp.c`](../../src/PC/cgame_mp/cg_draw_mp.c), `CG_DrawFollow` | Reads the next snapshot's player flags without checking that a next snapshot exists. | Draws no follow banner until a next snapshot arrives instead of reading through a null pointer. | `CG_DrawGrenadeWarnings` in the same file tests `cg->nextSnap` before using it. |
| Menu list bounds | [`ui_main_mp.c`](../../src/PC/ui_mp/ui_main_mp.c), `UI_BuildServerDisplayList` (both copies), `UI_OwnerDraw` and `UI_OwnerDrawWidth` for the Join Server Game Type header and the game type label, `UI_FeederSelection` for the Create Server map list | Reads the game type and map lists at the saved `ui_joinGametype`, `ui_gametype` and `ui_currentNetMap` settings, which accept any non-negative number. The Join Server filter has no check, and the Game Type header compares with `>` where `>=` is needed, so a value equal to the count passes. A value at or past the end of the list, from a config file or the console, read past it. Join Server crashed on opening, and choosing a map, which Create Server also does on opening, stopped the preview cinematic named past the map list and wrote over that entry or crashed. CoD2x already resets the Join Server game type when the client disconnects, so there a typed value reaches it but a saved one does not. | A Join Server game type past the list filters as All, and the header resets it to All, as it already did for larger values. A game type label past the list reads as an entry with no name, which the label shows as All. A map position past the list has no preview to stop. Valid values behave as before. | `tests/lp64/ui/join_gametype.py` compiles the filter (both copies), the header, the label and its width, and the map selection out of the source with the address and undefined-behaviour sanitizers. Against `eb30f239` ten of nineteen cases fail: a null read for a value equal to the count and an index outside the 32-entry or 128-entry array for larger ones. All pass after the change. Mac OpenGL game windows, original shader cache: at `eb30f239` the Original edition stopped with signal 11 in the owner draw on opening Join Server with the setting at 6, the count, and with a bus error in the map selection on opening Create Server with `ui_currentNetMap 1000000`. After the change both editions opened both menus, the header read All at 6 and 2147483647 and listed both local servers, and Deathmatch (5) still listed only the Deathmatch one. |
| Create Server list bounds | [`ui_main_mp.c`](../../src/PC/ui_mp/ui_main_mp.c), `UI_Init` (the Mac and Windows copy) for `ui_netGametype`, `UI_OwnerDraw` for the Create Server game type (owner draw 245), `UI_RunMenuScript` for `StartServer` and `voteTypeMap` | Registers `ui_netGametype` with the game type count as its upper limit, but registering it again when the menus load after a change of mod keeps the first limit. With fewer game types the saved choice could name an entry past the new list; with more, the new ones could not be chosen. The game type owner draw resets the setting only for a value past the count, so a value equal to the count read the entry after the last one. Start Server and the vote menu's map type read the map list at `ui_currentNetMap` without a check; voteMap beside them has one. | The limit follows the list each time the menus load, and a choice past it is clamped as the first registration clamps a saved value. The owner draw resets any value outside the list, as the Join Server header does. Start Server and the map type vote do nothing for a map position outside the list. Valid values behave as before. The browser build keeps its own copy of the menu loading code; its registration is unchanged. | `tests/lp64/ui/join_gametype.py` compiles the owner draw, the registration and the code after it up to the arena list, Start Server and the map type vote out of the source with the address and undefined-behaviour sanitizers, with a stand-in for the dvar system that keeps a setting's first limit as `Dvar_RegisterVariant_impl` in `dvar.c` does. Against `1c7352fd` eight of the thirteen new cases fail: a null read for the owner draw at the count, the limit kept at 8 for three game types and at 4 for nine, Start Server and the vote sending a command for the empty entry at the position equal to the count and reading outside the 128-entry list for 2147483647. All 32 cases pass after the change in both editions. Mac Metal game windows, both editions, shader cache built by the app's setup in a private home: Create Server opens with its game types and maps listed; Start Server with `ui_currentNetMap 1000000` starts nothing and the game stays up; with `mp_toujane` chosen it starts a listen server on that map. |
| Local servers on the first refresh | [`cl_main_pc_mp.c`](../../src/PC/client_mp/cl_main_pc_mp.c), `CL_ServerInfoPacket` | Records a newly found local server with its refresh mark cleared. A Local refresh marks every local slot before it broadcasts, and only marked servers are pinged and listed, so the servers that answered stayed off the list until a second refresh marked them again. | The new entry keeps the mark. The servers that answer a Local refresh are pinged and listed by that refresh, as in the Mac 1.3 game. | The Mac 1.3 `CL_ServerInfoPacket` writes the new entry's other fields but not the mark byte, which `LAN_MarkServerDirty` and `CL_LocalServers_f` address at the same offset; its `CL_LocalServers_f` keeps the mark through the clear, as ours does. `tests/online/browser_packets.c`: the new `lan-refresh` case and the changed `lan-reset` case fail at `1c7352fd` and pass after the change in both editions. Mac Metal game windows with three dedicated servers on this Mac, reached through relays on 127.0.0.1 because the test sandbox cannot broadcast (each relay hands the client its server's answer right after the refresh's broadcast and then carries the pings): the 0.5.0 release game printed `0 servers listed in browser` and `3 servers not listed` after the first refresh, sent no ping, and listed the three only after Quick Refresh; with the change both editions listed all three after the first refresh. A broadcast on a real local network was not run. |
| Favourites before their answer | [`ui_main_mp.c`](../../src/PC/ui_mp/ui_main_mp.c), `UI_BuildServerDisplayList` (the Mac and Windows copy) | Join Game › Favorites judges every favourite, also one that has not answered yet, by the filters. A Refresh builds the list at once, before any favourite is asked, so a favourite whose row is still empty (a new one) or held no players at the last refresh is rejected by "show empty servers" off and marked done, and the client never asks it: it stays off the list even when it has players. A favourite listed on an old answer that now answers with nobody on it stays listed, and the player total adds every favourite's old or empty player number on each pass, also for servers that have not answered. The Mac 1.3 game does the same. | A favourite that has not answered stays to be asked and is judged on its answer; one a filter rejects leaves the list. The player total counts a server once it has answered. Internet and Local lists are unchanged: they already skip servers that have not answered. | `tests/lp64/ui/favorites.py` compiles the function out of the source with the address and undefined-behaviour sanitizers and drives a Refresh with controlled answers: against `ac5ec7ac` four of six cases fail (the new favourite is never asked, the total counts old numbers, a now-empty or silent favourite stays listed), and all pass after the change in both editions. Mac Metal game windows, both editions, with three dedicated servers on this Mac (two players, empty, one player) and "show empty servers" off: before the change Refresh printed `0 servers listed in browser with 0 players` and `2` then `3 servers not listed`, and the list stayed empty; with the change `1 servers listed in browser with 2 players` for the first two favourites and `2 servers listed in browser with 3 players` once the third was added, the empty server staying hidden. |
| Voice encoder switches | [`encode.c`](../../src/PC/groupvoice/encode.c), `Encode_SetOptions` | Passes a one-byte `char` to the Speex encoder for its voice-activity and transmission switches, where the encoder reads four bytes. The extra three bytes are whatever sits beside the variable; the low byte is 1, so both switches read as on. The Mac build already passed an `int`. | Passes an `int` on every build. Both switches stay on, as before, and the encoder no longer reads past the variable. | The Speex encoder reads both options with `*(int *)ptr` (`nb_celp.c`, `sb_celp.c`). The Windows programs cross-compile in the `cod2-build-win` container with the same warnings as before. |
| Movie folder listing | [`cod2x_policy.c`](../../src/PC/qcommon/cod2x_policy.c), `Cod2x_ConfigGame`, used by `FS_BuildOSPath_Internal` | CoD2x edition: during playback of a recording the movie folder of the game folder is added to the search path, and every file of that folder except an archive is read from main. The folder's own listing asks for an empty path, which fell under the same rule, so the game listed main instead of movie and never loaded the archives kept there. CoD2x 1.4.6.8 applies the rule only when a file is opened, so it lists movie. | An empty path keeps the movie folder: the archives a recording needs are loaded from there, as in CoD2x. Other files of the folder are still read from main. | `tests/cod2x/test_policy.c` checks the empty path; it fails against `ac5ec7ac` and passes after the change. Mac Metal, CoD2x edition: a recording made on a custom map kept only in the game folder's `movie` folder stopped with `Couldn't load maps/mp/mp_e052m.d3dbsp` before the change, and played after it, the search path listing the archive as loaded from the movie folder. |
| Mounted gun floor placement | [`g_misc_mp.c`](../../src/PC/game_mp/g_misc_mp.c), `G_PlayerTurretPositionAndBlend`, and [`cg_players_mp.c`](../../src/PC/cgame_mp/cg_players_mp.c), `CG_PlayerTurretPositionAndBlend` | Uses a downward trace that stops on other players. A player moving under the gunner can lift them above the ground and leave them there after moving away. | The server and observing clients exclude player bodies from that trace. The ground and other solid surfaces still support the gunner. | Mac Metal with the original shader path, both editions: two local clients and a dedicated server tested the same gun on Toujane. In the 0.5.1 build the gunner rose from 158.125 to 218.125 units and stayed there after the second player moved away. With the change the gunner remained at 158.125 before, during and after contact. The observing client also showed the corrected placement. A separate Mac Original test restored the old trace mask on one side at a time. With the old server rule the current observer followed the lift and stayed at 218.000 after separation (server 218.125). With the corrected server a third player using the old rule briefly drew the gunner at 197.000 for three samples during overlap, then returned to 158.125. With both sides corrected every sample stayed at 158.125. These tests used local builds and a scripted overlap, without a retail executable. |

## Input hardening

These entries check what the network, a server, a map or a mod sends before the
engine uses it (issues 214, 215 and 216). Every build gets them, unguarded. The
tests are in [`tests/hardening`](../../tests/hardening/README.md); each one
fails on the code before the change. The Windows x64 servers still match the
licensed Windows 1.3 server on the two-bot Toujane replay, the eleven extra
retail cases and the Toujane snapshot wire. The Linux i386 objects were not
rebuilt for these entries: the local Linux image has no 32-bit C library.

| Entry | Source and functions | Upstream | CoD2 Unbound and player impact | Evidence |
| --- | --- | --- | --- | --- |
| Network input checks | [`net_hardening.c`](../../src/PC/qcommon/net_hardening.c), `NetHardening_ValidDownloadName`, `NetHardening_ReferencedIwd`, `NetHardening_ValidUrl`, `NetHardening_ReliableAckInWindow`, `NetHardening_PasswordMatches`, `NetHardening_SVC_RateLimit`, `NetHardening_SVC_RateLimitAddress` | The checks compiled only with `COD2_FEATURE_NET_HARDENING`, which no build sets. Its systeminfo filter refused every key a real server sends. | Always compiled. Download names may not leave the game folder; redirects must be http, https or ftp; the acknowledgement window and password compare used by the server checks below. The systeminfo filter is removed. | `net_hardening` test, with real map, mod, checksum-copy and `.tmp` names. |
| Network check declarations | [`net_hardening.h`](../../src/PC/qcommon/net_hardening.h) | Declared the checks only with the feature flag. | Declares them for every build. | Every build in the Windows matrix and the Mac and Linux targets compile against it. |
| Automatic downloads | [Game state](../../src/PC/client_mp/cl_parse_mp.c) and [in-game settings](../../src/PC/cgame_mp/cg_servercmds_mp.c) | Applying server settings can change the player's automatic download preference. | Only the player changes `cl_allowDownload`. The server still controls `sv_allowDownload`. | `tests/cod2x/host_lifecycle.py` checks both values during connection and subsequent updates in Original and CoD2x. |
| Client download names | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_ParseDownload`, `CL_ParseWWWDownload`, `CL_SystemInfoChanged` | Writes a download under whatever name and temporary file the server chose, and follows any redirect. | Refuses a name or temporary file that would leave the game folder and a redirect that is not http, https or ftp. Only a hostile server is refused. | `net_hardening` test; the download names a 1.3 server sends pass. |
| Systeminfo pair bounds | [`q_shared.c`](../../src/PC/universal/q_shared.c), `Info_NextPair` | Copies a systeminfo key and value without a bound. | Stops each copy at 8,191 bytes, inside the caller's 8,192-byte buffers. | Its only caller is `CL_SystemInfoChanged`; real systeminfo strings are far shorter. |
| Voice channel number | [`sv_main_mp.c`](../../src/PC/server_mp/sv_main_mp.c), `SV_VoicePacket` | Reads the connection qport as a signed short. Players assigned 32768 through 65535 can play but their voice never reaches teammates. | Matches the unsigned 16-bit value used for game traffic on every host and stops if the read failed. The wire format stays the same. | The voice relay test sends ten frames from qport 45000 to a teammate and checks local echo at 200. Original edition, Mac Metal clients and dedicated server on one Mac, each client reaching the server through a relay that gives it channel 45000 or 200 and sends synthetic Speex frames as that player: with the `ac5ec7ac` server the server's own `status` showed both channels and relayed 0 of 60 frames from 45000 and 58 of 58 from 200; with the change it relayed 60 of 60 both ways, the receiving client wrote the decoded voice (`winvoice_save_voice`), 0 frames reached a player who had muted the talker and 60 again after unmute. A listen host relayed both channels to its own player and to the other guest, and its player's mute held back only the muted guest. Real microphones were not used. |
| Queries and acknowledgements | [`sv_main_mp.c`](../../src/PC/server_mp/sv_main_mp.c), `SVC_Status`, `SVC_Info`, `SV_PacketEvent` | Answers every status and info query, and accepts a reliable acknowledgement any distance ahead of the server. `0x7fffffff` made the next update loop about two billion times and stopped the server. | An Original server answers at most about ten queries a second from one address and fifty in all; CoD2x keeps its own limiter. A packet whose acknowledgement lies outside sequence − 127 to sequence is dropped, as one that was too old already was. | `packet` and `net_hardening` tests. The Windows server smoke check still answers `getinfo` and `getstatus`. |
| Server client input | [`sv_client_mp.c`](../../src/PC/server_mp/sv_client_mp.c), `SV_WriteDownloadToClient`, `SV_BeginDownload_f`, `SV_DirectConnect`, `SV_ExecuteClientMessage`, `SV_AuthorizeIpPacket` | Opens any file a client asks to download, including the server config; resends the gamestate to an active client that sends another map's id; lets one address hold many unfinished connections; lets the empty password take reserved slots when none is set; drops a chat line sent within 800 ms after a settings update; formats the authorization reply with `sprintf`. | Sends only `.iwd` files listed in `sv_referencedIwdNames`, inside the game folder and not `_svr_`, and the stock IWD check now compares the name without `.iwd`; ignores such a packet from an active client; refuses a second unfinished connection from one internet address unless the first is downloading; needs a non-empty, correct private password, compared in constant time; leaves the flood window alone for `userinfo`; bounds the reply. | `download`, `client_message` and `connect` tests. The licensed Windows 1.3 server exempts only `team`, `score` and `mr` from the window at `0x455e9d` and runs `userinfo` from its command table at `0x5d43b8`, so it drops the chat line too. |
| Constant-time rcon | [`sv_main_pc_mp.c`](../../src/PC/server_mp/sv_main_pc_mp.c), `SVC_RemoteCommand` | Compares the rcon password with `strcmp`, whose time depends on the first wrong byte. | Compares in constant time. An empty rcon password is still refused, and the 500 ms limit is unchanged. | `net_hardening` test for the compare. |
| Map lump bounds | [`com_bsp_load_obj.c`](../../src/PC/qcommon/com_bsp_load_obj.c), `Com_LoadBsp` | Has an empty loop where lumps should be checked, so loaders trust any offset and length. | Refuses a map with a lump outside the file. An entity lump that runs past the end is cut at the end of the file and ends in a zero byte, and a part nothing here reads, such as the paths of single player's soldiers, is emptied, so those maps still load. | `bsp` test; all 54 maps in the stock IWDs load unchanged. |
| Static model text | [`cm_staticmodel_load_obj.c`](../../src/PC/qcommon/cm_staticmodel_load_obj.c), `CM_LoadStaticModels` | Copies entity keys and values into 64-byte buffers with `strcpy`. | Copies with `I_strncpyz`. | The longest such text in the 54 stock maps is 49 characters. |
| Mover times | [`g_scr_mover_mp.c`](../../src/PC/game_mp/g_scr_mover_mp.c), `SetupVelocityTrajectory`, `ScriptMover_Updatemove`, `ScriptMover_SetupMove` | A script time under 1 ms becomes a 0 ms duration that an accelerating or timed move divides by, giving infinite or not-a-number positions. | Where the duration is divided by, a positive time under 1 ms gives 1 ms. Other conversions are unchanged. | `mover` test; ordinary times convert as before. |
| Zero-length trajectories | [`bg_misc.c`](../../src/PC/bgame/bg_misc.c), `BG_EvaluateTrajectory`, `BG_EvaluateTrajectoryDelta` | Divides by a zero duration for accelerating, decelerating and sine moves. | Returns the start position for an accelerating or decelerating move of zero length, and evaluates a zero-length sine move at its start phase. | `mover` test. The Toujane replays and snapshot wire still match the licensed server. |
| printentities needs cheats | [`g_cmds_mp.c`](../../src/PC/game_mp/g_cmds_mp.c), `ClientCommand` | Any player can print the whole entity list to the server console and log. | Does nothing unless cheats are on, like `entitycount`. | `commands` test. |
| Hud enum error bound | [`g_hudelem_mp.c`](../../src/PC/game_mp/g_hudelem_mp.c), `HudElem_SetEnumString_impl` | Builds the error text from a script string with `sprintf` and appends the list of allowed values with a full-buffer allowance on each append. | Bounds both the initial message and the append. A long message fits the buffer and ordinary errors show the same text. | The Windows compiler diagnosed the append. The `format_calls` test checks its destination bound. |
| Animtree name bound | [`scr_animtree.c`](../../src/PC/script/scr_animtree.c), `Scr_LoadAnimTreeInternal` | Builds the animtree file name with `sprintf`. | Uses `Com_sprintf`; a cut name is not found through the existing error path. | Source inspection. |
| Field file name bound | [`scr_variable.c`](../../src/PC/script/scr_variable.c), `Scr_AddFields` | Builds the field file name with `sprintf`. | Uses `Com_sprintf`. | Source inspection. |
| Effect file name bound | [`FxScheduler_load_obj.c`](../../src/PC/EffectsCore/FxScheduler_load_obj.c), `FX_ParseEffectFile`, `FX_RegisterEffect` | Builds the effect file name with `sprintf`, and copies the name without its extension into 64 bytes whatever its length. | Uses `Com_sprintf`; a name of 64 characters or more after `fx/` is refused with a message and the default effect stands in, as for a missing file. | Source inspection; `fx_nesting` hardening test, red on `3104a255`. |
| String file name bound | [`stringed_interface.c`](../../src/PC/stringed/stringed_interface.c), `SE_R_ListFiles` | Builds two string file paths with `sprintf`. | Uses `Com_sprintf`. | Source inspection. |
| Accuracy graph name bound | [`g_weapon_load_obj.c`](../../src/PC/game/g_weapon_load_obj.c), `G_ParseWeaponAccurayGraphs` | Builds the graph file paths from weapon data with `sprintf`. | Uses `Com_sprintf`. | Source inspection. |
| Command reply and vote text | [`g_cmds_mp.c`](../../src/PC/game_mp/g_cmds_mp.c), `ClientCommand`, `Cmd_CallVote_f`, and [`g_main_mp.c`](../../src/PC/game_mp/g_main_mp.c), `CheckVote` | Builds responses and queued vote text through a shared scratch string. | Bounds the reply and keeps the closing quote. Queued votes have room for the command and terminating newline. | `format_calls` checks the reply and both vote paths. |
| Key hash of a joining player | [`sv_client_mp.c`](../../src/PC/server_mp/sv_client_mp.c), `SV_GetChallenge` | Asks the key server about a player by address only and leaves the hash of the key out. Two players behind one address can then get one number, and a temporary ban or `banClient` meets both or the wrong one. | Passes the hash on as the player sent it, on every platform and in both editions. The key server answers for that key, so each player has a number of their own. | The Mac 1.3 program passes the third word of `getchallenge` on (`0x17dc80`). Our Mac server and the original 1.3 Linux server, each with a stand-in key server: two players from one address had two numbers, one was kicked and refused, the other played on. |
| Authorization and match summary text | [`sv_client_mp.c`](../../src/PC/server_mp/sv_client_mp.c), `SV_AuthorizeRequest`, and [`sv_main_mp.c`](../../src/PC/server_mp/sv_main_mp.c), `SVC_GameCompleteStatus` | Formats replies through a shared scratch string and copies the game name without a destination bound. | Formats into caller-owned buffers with room for the fields the server already accepts. The match summary uses the same capacity as the ordinary status reply. | `format_calls` checks the game-name copy and both reply formatters. |
| Original edition item mask | [`cg_weapons.c`](../../src/PC/cgame_mp/cg_weapons.c), `CG_RegisterItems` | Original copies the item mask without a destination bound. | Original fits the item mask to the destination and reads only the supplied mask bytes. CoD2x retains its existing overflow error. | `format_calls` checks the Original bounds. `items` exercises the Original bounds and the CoD2x rejection under ASan. |
| Model and shellshock paths | [`cg_weapons.c`](../../src/PC/cgame_mp/cg_weapons.c), model registration, and [`cg_shellshock.c`](../../src/PC/cgame_mp/cg_shellshock.c), `CG_LoadShellShockDvars` | Builds client asset paths with an unbounded formatter or the shared scratch string. | Bounds these paths, preserving the shellshock extension. | `format_calls` checks seven model paths and the shellshock loader. |
| Map and arena names | [`files.c`](../../src/PC/qcommon/files.c), `FS_GetMapBaseName`, and [`ui_gameinfo_mp.c`](../../src/PC/ui_mp/ui_gameinfo_mp.c), `UI_LoadArenas` | Copies map base names and formats arena paths without destination bounds. | Fits the names to their buffers. Keeps the map prefix, extension and percent-character handling for ordinary names. | `format_calls` checks both bounds. |
| Impact effect diagnostics | [`cg_effects_load_obj.c`](../../src/PC/cgame/cg_effects_load_obj.c), `CG_RegisterImpactEffectsForDir` | Formats parser messages into the shared scratch string. | Cuts long diagnostic text to the size of a caller-owned buffer and reports the parse problem. | `format_calls` checks all four diagnostics. |
| Model detail names | [`xmodel_load_obj.c`](../../src/PC/xanim/xmodel_load_obj.c), `XModelLoad` | Copies detail names without a destination bound or a check that the name ends in the file. | Cuts the name to the storage limit and advances over the whole file field. Refuses incomplete configuration headers. | `format_calls` checks the file and destination bounds. |
| Damaged model and animation files | [`xmodel_load_obj.c`](../../src/PC/xanim/xmodel_load_obj.c), `XModelLoad`; [`xanim_load_obj.c`](../../src/PC/xanim/xanim_load_obj.c), `XAnimLoadFile` | Trusts every count, bone and vertex number in these files, which a custom map or a mod can bring along. A damaged file makes the loaders read past its end, ask for a block of a false size or write past their own blocks; the game crashes, stops or goes on with stray memory. A bone that is its own parent makes the walk up to the root run for ever, and a surface without triangles or with more than 5,450 vertices overruns the draw buffers. | Walks each file first. One that would lead outside is named in the console and treated like a missing file: the default model or animation stands in and the game goes on. A bone with an unknown hit group counts as having none. | `model_files` test: 41 of the first 59 checks fail before, and all 62 pass after, in both editions. All 1,533 models and 3,669 animations in the stock archives, and the 525 in the custom maps that were tried, load byte for byte as before; none has any of the refused values. A server that crashed or did not start with a damaged weapon model runs the map. |
| Damaged image files | [`r_image_wavelet.c`](../../src/PC/gfx_d3d/r_image_wavelet.c), `Wavelet_AdvanceBits`; [`r_image_load_obj.c`](../../src/PC/gfx_d3d/r_image_load_obj.c), `Image_LoadFromFile` | Knows how long an image file is and never compares it with the picture the header promises. A short one, or one whose sides do not fit its format, makes the loaders read past the end of the file or write past their own blocks; the game crashes or draws stray memory. | Checks the format, the sides, the largest size the graphics card takes and the length of every level before anything is created; a packed file, whose length cannot be worked out, is unpacked once to see that its data lasts. One that fails is named in the console and counts as missing, exactly as an image that is not there. A file that lacks no more than 16 bytes is still drawn, with zeroes in their place. | `image_files` test: 90 of 108 checks fail before, and all 128 pass after (20 of them only run where a short file is refused), in both editions. All 4,899 images in the stock archives reach the textures byte for byte as before, at two texture qualities, and so do the 1,901 in the custom maps that were tried; none is short. |
| Image levels a texture lacks | [`r_image_load_common.c`](../../src/PC/gfx_d3d/r_image_load_common.c), `Image_UploadData` | An image whose sides are no powers of two names one level more than its texture has. The failed lock goes unnoticed and the level is copied to a stray address. | A level that cannot be locked is left out. | `image_files` test: such an image ends the program before and loads after. No image in the stock archives or in the custom maps that were tried is like that. |
| Two bones of one name | [`dobj.c`](../../src/PC/xanim/dobj.c), `DObjCreateDuplicateParts` | In a model worn by another, a bone whose name a later bone of the same model repeats takes that later bone's place. If the later one hangs on it, the walk up to the root never ends and the game stands still. | A bone only takes the place of one before it. | `model_files` test: runs into its time limit before and passes after. None of the 1,197 bone files in the stock archives, and none of the 492 in the custom maps that were tried, repeats a name. |
| Bone bits of a joined model | [`dobj.c`](../../src/PC/xanim/dobj.c), `DObjGetSurfaces` | Shifts each surface's bone bits to the model's place among the joined bones and ors what is left of a word into the next one. For a model far back in the list that is a fifth word, behind the four every caller has. | Leaves that step out where there is no such word. What it added was always zero, since a joined model has 127 bones at most, so every surface keeps its bits. | Recordings played under AddressSanitizer with 200 jumps each, in both editions: one report in each run before, none after. |
| Cached static model triangles | [`r_staticmodelcache.c`](../../src/PC/gfx_d3d/r_staticmodelcache.c), `R_CacheStaticModelSurface` | Copies every triangle of a surface with up to 512 vertices into its place in the index cache, which has room for two triangles a vertex slot. More overwrite the next surface or run past the end. | Such a surface is not cached and is drawn on its own, as one with more than 512 vertices already is. | `static_model_cache` test: writes past the block before, passes after. No surface in the stock archives or in the custom maps that were tried has more. |
| Surface material names | [`r_model_load_obj.c`](../../src/PC/gfx_d3d/r_model_load_obj.c), `R_LoadXSkins` | Copies a model's surface material name without a destination bound. | Fits the name to the buffer used for material lookup. | `format_calls` checks the copy. |
| Localized messages and string table lines | [`stringed_hooks.c`](../../src/PC/stringed/stringed_hooks.c), `SEH_LocalizeTextMessage`, and [`stringed_ingame.c`](../../src/PC/stringed/stringed_ingame.c), `CStringEdPackage_ReadLine` | Copies message components and file lines without enforcing the actual storage sizes. When an insertion finds no matching placeholder (malformed text only), it is written over the last two characters of the message, or over its start when the message has one or two characters, followed by whatever the suffix buffer held from earlier use. | Fits message components and the assembled translation to their buffers. An insertion with no matching placeholder is appended to the message. The length check still sees the whole component, so an over-long message is reported as before and the developer warnings-as-errors setting still raises the original error. A clipped file line is consumed in full before reading the next line. | `format_text` checks clipping and the developer error. `format_compat` compiles the `7cac1520` and current functions side by side: identical output for every stock string-table line and value in the shapes server commands use and for generated messages with one to nine insertions in and out of order. |
| Subtitle and browser text | [`cl_cgame_mp.c`](../../src/PC/client_mp/cl_cgame_mp.c), `CL_SubtitlePrint`, and [`ui_main_mp.c`](../../src/PC/ui_mp/ui_main_mp.c), `UI_BuildServerDisplayList` | Formats localized labels through the shared scratch string. | Fits labels to their display buffers. | `format_calls` checks the subtitle and the browser labels. |
| Client text substitutions | [`ui_main_mp.c`](../../src/PC/ui_mp/ui_main_mp.c), `UI_ReplaceConversions`, and [`cl_cgame_mp.c`](../../src/PC/client_mp/cl_cgame_mp.c), `CL_GetServerCommand` | Copies substitutions without checking available space and passes finished text as a format. | Fits substitutions to the output, keeps undefined placeholders as literal text, and handles the completed message as text. A server-directed disconnect still disconnects, with the supplied reason shown as text. | `format_calls`, `ui_conversion` and `server_commands` check the bounds and handoff. `format_compat` compares the stock substitutions. |
| Scoreboard reply | [`g_cmds_mp.c`](../../src/PC/game_mp/g_cmds_mp.c), `DeathmatchScoreboardMessage` | Limits the score rows before adding the header through the shared scratch string. | Budgets for the header first. The reply contains complete rows and reports how many fit. | `format_calls` checks the row budget. `format_text` checks complete row output. |
| Menu precompiler bounds | [`l_precomp.c`](../../src/PC/botlib/l_precomp.c), `PC_Directive_include`, `PC_MergeTokenPaste`, `PC_CollapseIncludePathSeparators`, and [`l_script.c`](../../src/PC/botlib/l_script.c), `LoadScriptFile` | Menu files, which a server can supply in a downloaded IWD, can make an include name, a pasted token or a stored file name run past its buffer, and a doubled path separator copies a string onto itself. | Include names and pasted tokens are cut to their buffers, the stored file name is cut to its field, and the separator is removed with an overlapping move. An include whose cut name does not exist is refused through the existing "not found" error. | `menu_source` reads ordinary and oversized menus under ASan; `format_calls` checks the source. |
| Sound alias file names | [`com_sndalias_load_obj.c`](../../src/PC/universal/com_sndalias_load_obj.c), `Com_SoundAliasInitBuildDefaults`, `Com_LoadSoundAliasFile` | Copies the alias file name, which can come from a downloaded IWD, into a 64-byte field without a bound. | Cuts the stored name, used in messages, to the field. | `format_calls` checks both copies. |
| Names shown in error and loading text | [`com_bsp_load_obj.c`](../../src/PC/qcommon/com_bsp_load_obj.c), `Com_LoadBsp`, [`cg_info_mp.c`](../../src/PC/cgame_mp/cg_info_mp.c), `CG_LoadingString`, [`com_files.c`](../../src/PC/universal/com_files.c), the unpure-file error, [`cl_main_mp.c`](../../src/PC/client_mp/cl_main_mp.c), `CL_PlayDemo_f` | Formats a map, file or demo name into text and then uses that text as the format of the error or console line, so a `%` in a name a server chose is read as a directive. | Passes the name as text to the same format. Output is the same for names without `%`. | `bsp` checks the refused-map error; `format_calls` checks the source. |
| Game-type menu names | [`ui_shared_mp.c`](../../src/PC/ui_mp/ui_shared_mp.c), `Script_OpenForGameType`, `Script_CloseForGameType` | Uses the menu text as a format for the game type. | Uses it as a format only when its one directive is `%s` (with `%%` allowed); any other text is the menu name as written. Stock menus use `settings_%s` and behave as before. | `format_text` checks stock, plain and directive-bearing names. |
| Refused map clean-up | [`com_bsp_load_obj.c`](../../src/PC/qcommon/com_bsp_load_obj.c), `Com_LoadBsp` | Frees a map that is too short or has the wrong version, then the error's clean-up frees it again. | Clears the pointer after the first free, as the lump check already did. | `bsp` refuses both kinds of map and cleans up once. |
| Server list request | [`cl_main_pc_mp.c`](../../src/PC/client_mp/cl_main_pc_mp.c), `CL_GlobalServers_f` | Appends every command argument with `sprintf`, so a long `globalservers` command, which a menu can run, writes past the 1,024-byte request. | Cuts the arguments to the request, keeping room for the suffix the command adds. | `format_calls` checks the source. |
| Wrapped menu text lines | [`ui_shared_mp.c`](../../src/PC/ui_mp/ui_shared_mp.c), `Item_Text_Wrapped_Paint`, `Item_Text_AutoWrapped_Paint` | Copies each line of a menu item's text into a 1,024-byte buffer without a bound; translated text from a downloaded language file can have longer lines or a longer run without a space. | Draws such a line cut to the buffer. | `format_calls` checks the source of both painters. |
| Stock IWD names from a server | [`files.c`](../../src/PC/qcommon/files.c), `FS_iwIwd` (Original edition) | Copies each IWD name the server lists into a 64-byte buffer to test for stock localized files. | Treats a name whose folder part cannot fit as not stock, which is what the comparison concluded for such names, and cuts the copies to the buffer. | `format_calls` checks the source. |
| Demo message length | [`cl_main_mp.c`](../../src/PC/client_mp/cl_main_mp.c), `CL_ReadDemoMessage` | Ends playback at a message length of -1 and raises "demoMsglen > MAX_MSGLEN" for a length past the message buffer, with a signed comparison. Any other negative length passed and became the byte count of the file read, which in the Mac and Windows builds reads the rest of the file into the 128 KB buffer on the stack. A recording is a file players pass around, and the launcher opens recordings directly. | A negative length other than -1 raises the same error before anything is read: the player sees the error and is back at the main menu, as for a length past the buffer. Recordings the game writes hold only -1 or a length that fits, and play as before. The browser build's file read already returned nothing for a negative count, so there such a recording ended as truncated; by its source it now shows the same error. | `demo` test: against `e85c0e4c` the three negative lengths (-2, -65536 and the most negative value) fail with a stack-buffer-overflow write of the rest of the file; all ten cases pass after the change, in both editions. Mac Metal game windows, with the shader cache built by the app's setup named and the game's shaders compiled in process: a 50-second recording made with this build on a local server with test clients, and an older one, give the same `timedemo` frame counts before and after the change (1015 and 672) in both editions. A copy with one message length made negative shows the error and returns to the menu, and the recording then plays again. At `e85c0e4c` the same copy printed "Demo file was truncated." and the game stopped with a stack buffer overflow abort in `CL_ReadDemoMessage`. |
| Stalled map change | [`cl_main_mp.c`](../../src/PC/client_mp/cl_main_mp.c), `CL_SetupForNewServerMap`, `CL_Frame` | After the server's map-change notice the client waits on the loading screen for the new map's game state. When server packets keep arriving without it (a notice that arrives after the client has already entered the new map, or a game state that never gets through), the ordinary timeout never fires and the client waits until the player leaves and joins again. The licensed Windows 1.3 client has the same wait. | After 15 seconds of server traffic with no game state and no download progress, the client prints a line and reconnects to the same server once for that notice, as a player would by hand. A server that is still loading the map sends nothing, so that time does not count. The game state, a download moving on, or entering the map ends the wait. | `timeout` online test; local relay runs that hold the notice or drop every game state after it, with both editions' clients, wait for ever before and reconnect and load the map after; ordinary map changes unchanged. |
| Web download that cannot continue | [`dl_main.c`](../../src/PC/qcommon/dl_main.c), `DL_FirstBody`, `DL_RangeIsTheRest`, `DL_PartIsTheWhole`, `DL_WebTryFailed`, `DL_WebTryEnded` | (Follows Web download retry, resume and checks: the original never continues a cut transfer.) An answer to our request for the rest of a file that did not say where it starts, or that refused the range (416), ended the web download although the same web server could still send the file whole. A partial answer to a request for the whole file was taken for a whole file when the game server had announced no size. | A partial answer is added to the file only when it starts at the byte asked for and has the size of the file begun. Any other partial answer, one without data, or 416 is not used at all: the partial file is dropped and the whole file is asked for once, without `Range` or `If-Range`. If that request is cut, refused or answered with a part, the download ends with the reason and falls back to the game server as before. A part in answer to a request without a range is refused. A valid continuation still takes two requests. | `web_download.py` cases `cutnotag` to `partfirst-nosize`, both projections and editions: against `2267fd02` 24 of these 26 fail in each edition (two requests and no file, and half a file reported as done for `partfirst-nosize`); now all pass. |
| Two versions of a file in one download | [`dl_main.c`](../../src/PC/qcommon/dl_main.c), `DL_SameVersion`, `DL_HeaderCb` | (Follows the row above; the original never continues a cut transfer.) A web server can answer our request for the rest of a file with the rest of another version, in the right place and of the right size, although the request names the version begun (`If-Range`). The two halves were joined and reported as a finished download. | The answer's ETag, or its Last-Modified date when there is no strong ETag to compare, must be the one the file began with; an answer that names no version is still taken. Otherwise nothing of it is used and the whole file is asked for once, as above. | `web_download.py` cases `cutswap` to `https-cutswap`: against `2267fd02` 10 of these 14 fail in each edition, and the file reported as done is exactly the first half of one archive and the second half of the other; now all pass, and the file is the whole new version. Live Mac run: against `2267fd02` the game installed the mixed archive and joined the match with it; now both editions join with the server's file. |
| Compressed web downloads | [`dl_main.c`](../../src/PC/qcommon/dl_main.c), `DL_StoreGzip`, `DL_StoreBytes`, `DL_FileLimit`, `DL_FirstBody`, `DL_WebTryEnded` | A web server that compresses files although the game did not ask for it (`Content-Encoding: gzip`) has its compressed bytes saved as the file, which the game cannot read. Our builds refused such an answer ("not a game file") and the game server sent the file over the game connection. | The file is saved decompressed, once, by the zlib every build links, on every platform alike; the request itself still asks for no compression. The announced size, the size limit, the disk check, the archive check and the version check all apply to the decompressed file, before each write; compressed data that goes on without filling the file is refused too, and so is data with a wrong checksum or anything after its end. The answer's own length and ranges count compressed bytes, so they are not used: a cut compressed transfer starts over within the one retry, and a compressed part is never added to a file. Another coding, or more than one, is refused as before. zPAM files from CoD2x's own site keep their own rules. | `web_download.py` cases `gzip` to `https-gzipcut`, in both size directions (420,039 and 614,740 compressed bytes for a file of 614,532): against `2267fd02` 40 of these 48 fail in each edition; now all pass. |
| Unanswered file request | [`cl_main_mp.c`](../../src/PC/client_mp/cl_main_mp.c), `CL_WatchFileRequest`, `CL_Frame` | A client that asks the game server for a required file waits on the connecting screen until the file starts to arrive. When the server never answers the request, by itself or after its web address failed, but keeps sending, the ordinary timeout never fires and the player waits until they leave. | After 15 seconds of server traffic with no answer the client prints a line and reconnects once by itself; when the same server leaves the same file unanswered again, the join ends with "Download failure while getting '…'". A file that has started to arrive, a transfer from a web address, the time a server is silent (the ordinary timeout) and leaving do not count, and the next join starts afresh. | `timeout` online test, both editions. Live Mac runs with our dedicated server made to leave requests unanswered, on the same map: against `2267fd02` both editions still waited after 33 seconds with `cl_timeout 10`, for the first request with no web address, after a refused or missing web address, and in the CoD2x edition after its own site failed. Now each of these reconnects after 15 seconds and ends with the error after 31, or in the match when the second request is answered; an answer 12 seconds late and transfers of 20 seconds do not reconnect. |
| Slot of a dropped test client | [`sv_main_mp.c`](../../src/PC/server_mp/sv_main_mp.c), `SV_Frame` | The check of the clients after each server frame skips test clients (bots), which send no packets and must not time out, before the step that frees the slot of a dropped client. The slot of a kicked bot is never free again. | Skips a test client only while it is connected. Once dropped it gives its slot back after `sv_zombietime`, like any other client. | `run.py` test `test_clients`: against `e60eb1a9` the kicked test client keeps its slot; after the change the slot is free, playing and joining test clients are left alone, and a silent player still times out. |
| Bolted effect with the effects memory full | [`FxPrimitives.c`](../../src/PC/EffectsCore/FxPrimitives.c), `FxBoltFrame_Acquire` | Clears a new attachment frame only when the effects memory had room for it, but writes its fields either way. With the memory full an effect attached to a bone crashes the game. | Returns no frame. `FX_GetBoltingFrame` already leaves the effect out when there is none, as for a model without that bone. | `run.py` test `fx_memory`: against `e60eb1a9` the sanitizer stops at the write through the null pointer; after the change the effect is left out and the next one starts once memory is free. |
| Menus that fail to load | [`cl_main_mp.c`](../../src/PC/client_mp/cl_main_mp.c), `CL_ShutdownAll`, `CL_UnloadFailedMod`; [`common.c`](../../src/PC/qcommon/common.c), `Com_ShutdownInternal` | Marks the menus as started before it loads them, and the client's memory users as started only afterwards. The clean-up after an error looks at the second mark, so an error inside the menus' own load (a mod with a broken or oversized menu file) leaves menus that count as started, are never shut down and are never loaded again. The screen stays black, with no message and no menu, and starting a map from there crashes. | The clean-up shuts such menus down too, and the mod is unloaded, because its menus would fail a second time and that ends the game. The main menu comes back with the error shown. An error at any other moment is handled as before. | Mac Metal with the original shaders, both editions: joining a local server whose mod has a menu list over 32,768 bytes gave a black screen in the build of `e60eb1a9`, and `devmap mp_toujane` from there crashed. After the change the error is shown over the menu and the same map loads. In Original 1.3 choosing that mod in the Mods menu was black before; in both editions it returns to the menu with the message after. |
| Saved settings file | [`com_files.c`](../../src/PC/universal/com_files.c), `FS_IsSavedConfig`, `FS_BuildOSPath_Internal`, `FS_FOpenFileRead_Internal`, `FS_Restart` | When the game folder changes, runs `config_mp.cfg` (`config_mp_server.cfg` on a dedicated server) by its bare name through the whole search path. A file of that name in a mod folder, in `main` or in any archive, also one a server had the player download, replaces the player's name, binds and settings, and the game then saves them. The settings file of the active profile is also read from an archive or the mod folder, and in the Original edition written into the mod folder, so a change made on a mod server is missing at the next ordinary start. | Nothing is run when the game folder changes: the settings stay as they are. The active profile's `players/<profile>/config_mp.cfg`, and a dedicated server's `config_mp_server.cfg`, are read and written in `main` only and never come from an archive. A mod that ships its own `config_mp.cfg`, or a settings file for a profile name, no longer sets anything with it, and settings the Original edition or a dedicated server saved inside a mod folder are no longer read. A mod's `default_mp.cfg` works as before: it runs at a start with that mod and at a reset to defaults, and the player's own file runs after it. | `saved_config` test, client and dedicated: against `e60eb1a9` 6 checks fail for the Original client and for both servers, and 1 for the CoD2x client, which already kept the profile file in `main`. Live Mac runs, both editions, with the file in the mod's archive, in the mod's folder and in an archive in `main`: before, name, sensitivity and a bind were replaced in each, and the CoD2x edition had saved them into the player's file; now all three stay and a change made on the mod server is saved. Dedicated servers of both editions took their host name and player limit from the mod's archive before and from `main` now. |
| Round restart during a download | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_ServerIdWhileConnected`, `CL_SystemInfoFromCommand`, `CL_ParseServerMessage` | A server that restarts the round gives itself a new id and tells its clients in a server command. A client that is still downloading has no game module to run the command, so it keeps sending the old id. The server ignores its "donedl", and once the file has arrived the player is left on a black screen. | While connected without a game module, the client takes the id from the command itself, also when a long one comes in parts, and says so in the console. The join goes on when the file is there. Nothing changes in what travels, so it also works on servers without a fix of their own. | `server_id` test, both editions. Live Mac runs, both editions, with `fast_restart` during a transfer over the game connection: against `e60eb1a9` the file arrived and the client still showed a black screen after 28 seconds; now it is in the match after 13. The same during a web download from a server without the "Web download after a map restart" fix: 28 seconds and still waiting before, in the match after 9 now. `map_restart` and two restarts in a row also end in the match. |
| Finished download that cannot be saved | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_ParseDownload`, `CL_WWWDownload`; [`files.c`](../../src/PC/qcommon/files.c), `FS_SV_Rename`, `FS_SameFiles` | A finished file is moved to its name, and copied when it cannot be moved. Whether the copy arrived is not checked. With something at that name that cannot be replaced (a folder, a link to a folder, a locked file), the file is still missing, and the game fetches it again, without end and without a word. | After a copy the two files are compared. When the file is not there, the download ends with "Download failure while getting '…': the file could not be saved in the game folder", over the game connection and from a web address, and the game server is not asked for it again. A file that can be moved is handled as before. | `download_parse`, `download_record` and `www_download` tests, both editions. Found on Windows with a link to a folder at the file's name. |
| Round restart during a download, server | [`sv_client_mp.c`](../../src/PC/server_mp/sv_client_mp.c), `SV_ExecuteClientMessage`, `SV_BeginDownload_f`, `SV_SendClientGameState`, `SV_DownloadWait` | After `fast_restart` a client that was downloading sends the outdated id. Its first message after the last block is taken for that of a client done loading: the server puts it into the world and never reads its "donedl", and the player is left on a black screen. | From a client's download request until its next gamestate, its commands are read although the round restarted, so "donedl" gets the gamestate. Until the client uses the new id it counts as connecting: it is not put into the world, and gets a lost gamestate again. This holds only for a client that is still connecting (primed) and asked for a file; a client in the match, and one that downloaded nothing, are treated as before. Players of the original game and of CoD2x benefit on our servers. | `client_message` test, both editions: 6 checks fail against `ffc7afa7`. Live Mac runs, both editions, with a client without the entry above: `fast_restart` during a transfer over the game connection, and just after its last block, left it waiting after 28 seconds before, and in the match after 14 now. Two restarts in a row, `map_restart`, a web download, a download without a restart and a client with the entry above also end in the match. |
| Bans on a server the host plays on | [`sv_client_mp.c`](../../src/PC/server_mp/sv_client_mp.c), `SV_ReadBanList`, used by `SV_IsBannedGuid`, `SV_UnbanClient` and `SV_BanClient` | `banUser` and `banClient` write the player to `ban.txt`. With `sv_pure 1`, the default, a game that hosts and plays opens no loose text file once its own client has the server's archive list, so the list was never found again: a banned player came straight back in, and `unbanUser` did nothing. A dedicated server has no such list and was not affected. | When the search finds no list, it is read from the folder the game writes it to, that one file only. A ban holds, also after the server starts again. The Mac, Windows, Linux and browser builds have this; the 32-bit builds do not. | Played in the browser build, CoD2x edition, before the change: the list held the right number and the player came back at once; with `sv_pure 0` the same player was refused. The compiled functions keep and lift the bans in the Mac game and dedicated server of both editions when the search finds no list; the same check fails before the change. The change has not been played in a match yet. |
| Local server list on every network | [`cl_main_mp.c`](../../src/PC/client_mp/cl_main_mp.c), `CL_LocalServers_f`; [`win_net.c`](../../src/PC/win32/win_net.c), `Sys_GetBroadcastAddresses`, `Sys_SendPacket` (native builds) | Sends the query for local servers to 255.255.255.255 only. On a computer with more than one network (Wi-Fi and Ethernet, a virtual machine's network) the system sends it out on one of them, so servers on the others are never asked. | Sends it there first, as before, and then to the broadcast address of each active IPv4 network that has one, each address once and at most eight. The networks are read at every refresh. When they cannot be listed, the query goes out as before. A network that cannot be reached prints nothing. The browser build and the old configurations keep the original's single address. | `lan_query` online suite, both editions: with a stand-in list of interfaces the old source asks only 255.255.255.255. A server that shares two networks with the player, such as one on the player's own computer, answers from an address on each and is listed once for each. Finding a server from a second computer is not yet checked. |
| Game state arrival line | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_ParseGamestate` | Prints nothing when a game state arrives, so a log cannot tell a game state that never came from one that came and stopped later. | Prints one line when a game state arrives (outside demo playback) and one when its server settings are applied, with the message number, the connection state and whether the server is pure. Console text only. | Local relay runs of the stalled map change. |
| File read count | [`com_files.c`](../../src/PC/universal/com_files.c), `FS_Read` (the Mac and Windows copy) | Loops until the count reaches zero and passes the count to the system read, and to the IWD read, as an unsigned number. A negative count read the rest of the file into the caller's buffer. | A count below zero reads nothing and returns 0, as a count of zero did; the file position does not move. The browser build's copy already did this. | `file_read` test: against `1c7352fd` counts -1, -4096 and the most negative value give a heap-buffer-overflow write of the 4 KB file into a 64-byte buffer, and the IWD read is asked for 4294967295 and 2147483648 bytes; after the change none reads and the next ordinary read starts at the beginning, in both editions. |
| Files shorter than their header | [`com_sndalias_load_obj.c`](../../src/PC/universal/com_sndalias_load_obj.c), `Com_LoadVolumeFalloffCurve`, `Com_LoadSoundAliasFile` (volume groups); [`g_combat_mp.c`](../../src/PC/game_mp/g_combat_mp.c), `G_ParseHitLocDmgTable`; [`bg_weapons_load_obj.c`](../../src/PC/bgame/bg_weapons_load_obj.c), `BG_LoadWeaponDefInternal`; [`g_weapon_load_obj.c`](../../src/PC/game/g_weapon_load_obj.c), `G_ParseWeaponAccurayGraphs` | Each reads a fixed header word, compares it, then reads the file's length minus the header into an 8 KB stack buffer and ends it with a zero at that length. A file shorter than its header, which a mod can carry, is read only in part, so the compare also sees whatever the stack held; when that matched, the length went negative and the zero was written before the buffer. | A file whose header cannot be read whole is refused with the loader's existing message for a file that is not of its kind ("does not appear to be a …"): an error for the volume groups file and the damage table, as for a wrong header, and a warning that skips the file for the others. Game and mod files, which carry the whole header, load as before. | `file_read` test, which leaves the header word on the stack before each load as an earlier call can: against `1c7352fd` all five loaders write the zero at index -3 of their 8 KB buffer; after the change each is refused, and a header-only file, a genuine file and a wrong header read as before, in both editions. Mac Metal game windows: listen servers and dedicated servers on `mp_toujane`, `mp_carentan` and `mp_burgundy` load the stock weapons and damage table with no refusal. |
| More player slots during a match | [`dvar.c`](../../src/PC/universal/dvar.c), `Dvar_SetSizedLimit`, `Dvar_SetFromStringByName`; [`sv_init_mp.c`](../../src/PC/server_mp/sv_init_mp.c), `SV_Startup`, `SV_ChangeMaxClients`, `SV_Shutdown`; [`sv_ccmds_mp.c`](../../src/PC/server_mp/sv_ccmds_mp.c), `SV_MapRestart` | The player slots are made when a map loads, and the server loops over as many as `sv_maxclients` says at the moment. A script that raises it during a match, or a new value at the console followed by `fast_restart`, sends the loops past the slots and the server crashes. | A value above the slots there are waits for the next map, as one set at the console always did. `fast_restart` with a new value waiting loads the map in full, which is what the original does for a value set by a script. Lower values, and going back up to the slots there are, work at once as before. | `max_clients` hardening test: a read past the slots on `3104a255`, in both editions. Dedicated server on a Mac: both routes crashed it before; after the change it stays up and has 64 slots from the next map. |
| Client packets that cannot be right | [`sv_main_mp.c`](../../src/PC/server_mp/sv_main_mp.c), `SV_PacketEvent`, `SV_VoicePacket`, `SVC_Info`, `SVC_Status`; [`sv_client_mp.c`](../../src/PC/server_mp/sv_client_mp.c), `SV_ExecuteClientMessage`, `SV_NextDownload_f` | Moves a client to the port of any packet with its address and channel number, before looking at the packet, and of any voice packet. Accepts from a player in the game the acknowledgement of a message it never sent, runs any number of commands from one message, takes a download block as received that it has not read yet, and sends back a query's challenge of any length. | The port changes with a new, valid game packet only. A packet that acknowledges a message not yet sent is ignored once the player is in the game; a connecting client may still name a message of its last connection. The commands after the 128th in one message are left, the most a client can hold. The answer for an unread block is ignored. A query with a challenge over 128 characters gets no reply. Nobody is dropped by these checks. | `packet` and `client_message` hardening tests, red on `3104a255` in both editions. Real client behind a local relay, both editions: it stays in the match through two port changes, 40 percent loss, a gap of 1.5 s and a map change that lost its first game states; another sender with its channel number got server packets before and none after. A download from the game server arrives whole. |
| Sizes of file copies and movie reads | [`com_files.c`](../../src/PC/universal/com_files.c), `FS_CopyFile`; [`com_sndalias_load_obj.c`](../../src/PC/universal/com_sndalias_load_obj.c), `Com_CopyFinalStringEdFile`; [`mac_common.c`](../../src/Mac/Main/mac_common.c), `Sys_StreamedRead` | The copies take the position at the end of the file as its size. That is -1 when it cannot be told, as for a pipe, and was read as a very large number. The movie read multiplies a size and a count without a check; no caller passes sizes that overflow. | The copies stop with the message they already had for a short read. The movie read returns nothing for sizes that do not fit. The unused `G_ParseWeaponAccuracyGraph`, which wrote one byte past an array, is removed from `g_weapon_load_obj.c`. | `file_copy` hardening test, red on `3104a255` in both editions. |
| Table sizes in mods | [`xanim.c`](../../src/PC/xanim/xanim.c), `XAnimInsertClientNotify`; [`scr_compiler.c`](../../src/PC/script/scr_compiler.c), `Scr_CalcLocalVarsMergeBranchChildBlocks`; [`bg_animation_mp.c`](../../src/PC/bgame/bg_animation_mp.c), `BG_AnimParseAnimScript`; [`bg_weapons.c`](../../src/PC/bgame/bg_weapons.c), `BG_SetupWeaponDef` | Adds animation notes and an animation script's defines without comparing with the size of their tables. The 64-bit builds also leave out the limit for a script's local variables where branches meet, and the limit for weapons. | A 129th note in one frame is left out. A 17th define of one kind, a 65th local variable and a 128th weapon end the load with a message; the last two use the limits and texts of the 32-bit builds. The defines have an empty place after the 16th, where the search for a name stops. | Small runs of the four functions with an address checker: every number up to the limit gives the same result as before, one more ran past the end before and doesn't after. The game's own animation script has at most four defines of one kind, and its archives have 42 multiplayer weapons. |
| Damaged archives | [`unzip.c`](../../src/PC/zlib/unzip.c), `unzlocal_GetCurrentFileInfoInternal`, `unzReadCurrentFile`; [`com_files.c`](../../src/PC/universal/com_files.c), `FS_LoadIwd`, `FS_Read` | Takes the names, lengths and number of files in an IWD as its headers give them, also where they do not agree with what the archive holds. | Whatever the headers say, each file ends where its data ends, a name is cut to 255 characters, the archive has as many files as its list really names, and a file that claims more than 1 GB is not found. A read returns the number of bytes that were there and clears the rest of the buffer. An intact archive gives the same list, checksums and contents. | `archive` hardening test in both editions: made archives and 206,150 changed copies of a good one, red on `5f931d4d`. The 28 archives of an installed game give the same names, lengths, checksums and contents before and after. |
| Damaged maps | [`com_bsp_load_obj.c`](../../src/PC/qcommon/com_bsp_load_obj.c), `Com_LoadBsp`, `Com_CheckBspTables`; [`q_parse.c`](../../src/PC/universal/q_parse.c), `Com_ParseExt` | The collision code and the renderer follow the numbers in a map as the file gives them. A tree that loops never ends or runs the stack out, and most numbers that point outside their table are read, and some written, wherever they lead. | A map is refused with the message "The map ... is damaged" and the reason if a tree loops, is over 1024 levels deep (the deepest of the 54 stock maps has 69) or points outside its table, or if a leaf's brush, a brush's side or plane, a node's plane or a cell's surface tree is not there: these have no value that stands for nothing. It is also refused if one leaf or moving part lists over 4096 brushes (the most is 1155 in the stock maps and 1611 in 75 maps made by players) or all of them together over 131,072 (42,111 and 49,579), more than the loader can go through in a reasonable time. Any other wrong number is replaced in the loaded copy by one that names nothing, the map loads, and one console line says how many there were. A table that lies over another gets its own place, and entity text always ends. | `bsp` and `map_tables` hardening tests, red on `3104a255`; every stock map loads unchanged and without the line; a damaged map on a dedicated server. |
| Effects nested without end | [`GenericParser2.c`](../../src/PC/EffectsCore/GenericParser2.c), `GPGroup_Parse`; [`FxScheduler_load_obj.c`](../../src/PC/EffectsCore/FxScheduler_load_obj.c), `FX_ParseEffectFile`; [`FxScheduler.c`](../../src/PC/EffectsCore/FxScheduler.c), `FX_TryRegisterEffect` | Each group inside a group, and each effect that names another, is one call deeper with no limit. An effect that names itself is loaded again and again until the stack runs out. | Groups may be 32 deep and effects may name each other 32 deep (stock: 3 and 4). An effect past that, or one that names itself, is left out with a message and the default effect stands in, as for a missing file. With 256 effects loaded, a further one is refused before its file is read. An error while an effect loads clears the count of effects being loaded ([`common.c`](../../src/PC/qcommon/common.c), `Com_ErrorCleanup`). | `fx_nesting` hardening test, red on `3104a255`. |
| Numbers from a server that fit nothing | [`cg_ents_mp.c`](../../src/PC/cgame_mp/cg_ents_mp.c), `CG_CheckSnapshotNumbers`, `CG_WrongServerNumber`; [`cg_snapshot_mp.c`](../../src/PC/cgame_mp/cg_snapshot_mp.c); [`cg_event_mp.c`](../../src/PC/cgame_mp/cg_event_mp.c); [`cg_servercmds_mp.c`](../../src/PC/cgame_mp/cg_servercmds_mp.c); [`cg_weapons.c`](../../src/PC/cgame_mp/cg_weapons.c), `CG_SetupWeaponDef`; [`r_dpvs.c`](../../src/PC/gfx_d3d/r_dpvs.c), `R_GetFurtherCellList_r`; [`q_parse.c`](../../src/PC/universal/q_parse.c), `Com_ParseExt` | The client game follows most numbers in a snapshot, an event or a server command as an index without a check, and copies the weapon list into 127 places without a count. A wrong number is read, and for bodies and players written, wherever it leads. The list of visible cells and a table with an open quote have no end either. | A thing with a wrong moving part, model, body or player number is not drawn, makes no sound and is not in the way; a wrong weapon counts as none, a wrong surface as the default one; a wrong effect or command is ignored. One console line per map says so. A join, or a change of the list in a match, ends with a message at the 128th weapon. The list of visible cells ends at 1024 (stock maps have 58 at most); an open quote ends with the text. Right numbers, 127 weapons included, are untouched. | `server_numbers`, `far_cells` and `csv_text` hardening tests, red on `cd89e8f4`. |
| Menu files with mistakes | [`ui_shared_obj.c`](../../src/PC/ui/ui_shared_obj.c), [`ui_utils.c`](../../src/PC/ui/ui_utils.c), [`l_precomp.c`](../../src/PC/botlib/l_precomp.c), [`ui_shared_mp.c`](../../src/PC/ui_mp/ui_shared_mp.c), [`ui_main_mp.c`](../../src/PC/ui_mp/ui_main_mp.c) | Menu files are taken as they are, so one with a mistake can end the game or keep it busy. | A mistake ends in a message or is passed over, and the rest of the menu works; a menu that opened before opens as before. A text file over 4,095 characters shows its first 4,095, with a line in the log. An item of an unknown type still does nothing. A list of choices works also when the item got its type late. Limits on menus and definitions inside each other are more than ten times what the stock menus reach. Choosing to start a mod does nothing when there is none. The 138 menu files of the game and the one of CoD2x load, look and act as before, byte for byte, with the same memory use. | `tests/lp64/ui/run_menufiles.sh` drives the whole menu code with files made for it and with random ones, both editions, address and undefined-behaviour sanitizers; `tests/lp64/ui/join_gametype.py` for the mods list. Red on `71f3bed3`. |
| One local server on two networks | [`sv_main_mp.c`](../../src/PC/server_mp/sv_main_mp.c), `SVC_Info`; [`cl_main_pc_mp.c`](../../src/PC/client_mp/cl_main_pc_mp.c), `CL_ServerInfoPacket`; [`net_hardening.c`](../../src/PC/qcommon/net_hardening.c), `NetHardening_RunValue` | The local list tells servers apart by address only, so a server that shares two networks with the player is listed twice. | The answer to `getinfo` ends with the key `run`: 16 random digits made at each start from the system's random source, with no address, name or time in them. The local list drops a second answer with the same value and keeps the first address. The key is left out when the answer has no room for it. The original client and CoD2x read the keys they know and ignore it; a server without it is listed as before. | `server_twice` hardening test, red on `689589cc`. |

The shared `va()` limit and its error behavior remain in place.

## Other differences from the source check

| Entry | Source and functions | Upstream | CoD2 Unbound and player impact | Evidence |
| --- | --- | --- | --- | --- |
| Directory name alias | [`mac_common.c`](../../src/Mac/Main/mac_common.c), `Sys_ListFiles` | Reads `d->d_name` directly. | Reads the same directory entry through a local `name` alias. No legacy behavior change. | The stripped Linux i386 object matches upstream. |
| DPVS cell declaration | [`r_dpvs.c`](../../src/PC/gfx_d3d/r_dpvs.c), `R_AddWorldSurfacesDpvs_impl` | Initializes `cell` in its declaration. | Declares `cell` separately so the native code can select an alternate value. The legacy branch still makes the same call and assignment. No legacy player effect. | The stripped Linux i386 object matches upstream. |
| Vertex color block | [`rb_shade.c`](../../src/PC/gfx_d3d/rb_shade.c), `RB_CopyVerticesWithColorConvert` | Issues the conversion call as a bare statement. | Wraps the same call in an extra block in the legacy branch. No legacy player effect. | The stripped Linux i386 object matches upstream. |
| Server record layout and trace lines | [`sv_types.h`](../../src/headers/PC/server_mp/sv_types.h), `serverStatic_t`; [`mac_main.c`](../../src/Mac/Main/mac_main.c), `Sys_DirectXFatalError`, `cr_atexit_diag`; [`g_client_script_cmd_mp.c`](../../src/PC/game_mp/g_client_script_cmd_mp.c), `PlayerCmd_SetClientDvar`; [`ui_main_mp.c`](../../src/PC/ui_mp/ui_main_mp.c). The settings code in [`cg_servercmds_mp.c`](../../src/PC/cgame_mp/cg_servercmds_mp.c), [`cl_demo_seek.c`](../../src/PC/client_mp/cl_demo_seek.c) and [`dvar_cmds.c`](../../src/PC/qcommon/dvar_cmds.c) has its own row, "The player's settings while a recording plays". | Checks the layout of the server's record with fixed offsets. Writes its trace lines directly. | The browser build keeps the time of the last contact with the master server in the record, as the Mac and Windows builds do, so three layout checks add four bytes there and nothing elsewhere. Trace lines stand in the macros of `port_debug.h`, which always write them in the 32-bit builds. No legacy player effect. | The three C files of the first group compile to the same i386 assembly as v0.5.3 with Clang for Linux, for 1.0 and 1.3. The original's own compilers were not part of that comparison. |
| Depth target predicate | [`rb_state.c`](../../src/PC/gfx_d3d/rb_state.c), `RB_SetRenderTarget` | Places the closing parenthesis on the pointer-comparison line. | Places it after the native-only clauses. The legacy predicate is the same pointer comparison. No legacy player effect. | The stripped Linux i386 object matches upstream. |
| File handles and removal | [`com_files.c`](../../src/PC/universal/com_files.c), `FS_HandleForFile`, `FS_Shutdown`, `FS_Read`, `FS_DisplayPath`, `FS_OpenFileOverwrite`, `FS_WriteFile`, `FS_FOpenTextFileWrite`, `FS_FOpenFileAppend` | Spells the handle bounds as 61 and 74 and calls `remove` directly on write failure. | Expresses the same bounds arithmetically and calls `FS_Remove`, which forwards to libc `remove` on the legacy path. No legacy player effect. | The stripped Linux i386 object matches upstream. |
| Sound global expression | [`snd_driver.c`](../../src/PC/win32/snd_driver.c), `SND_StartAlias2DSample`, `SND_StartAlias3DSample`, `SND_StartAliasStreamOnChannel`, `SND_Update3DChannel`, `SND_InitDriver`, `SND_SetStreamChannelFromSaveInfo` | Dereferences the imported sound-global pointer directly. | Parenthesizes the same dereference in the macro that selects the native or legacy pointer. No legacy player effect. | The stripped Linux i386 object matches upstream. |
| Ban-list symbol spelling | [`bss.c`](../../src/blobs/bss.c), file-scope `g_banIPs_dvar` alias | Emits the ELF symbol spelling in the assembly alias even on Apple i386. | Emits leading underscores for Mach-O and 32-bit native PE, matching those ABIs. This affects symbol resolution at link time. | Both Apple i386 source projections show the prefix change. The Linux i386 object matches upstream. Mach-O i386 linking was outside the comparison. |
| Bloom at a cutoff of 1 | [`rb_backend.c`](../../src/PC/gfx_d3d/rb_backend.c), `RB_ApplyLatePostEffectsCmd` | Divides by one minus the cutoff, so a cutoff of exactly 1 hands the shader an infinite scale. Pure white is not a number there and gets no bloom. | Passes a scale of 1 at that cutoff; pure white blooms, as it does just below it. Every other cutoff keeps its value. | `post_effects` test, case `bloom-cutoff`: fails before and passes after in both editions. With white fog on Burgundy the white areas glow after the change on Metal and OpenGL. At the default cutoff the frames are byte-identical. |
| Whole view at odd display sizes | [`cg_view_mp.c`](../../src/PC/cgame_mp/cg_view_mp.c), `CG_CalcViewValues` | Rounds the view down to an even width and height at every `cg_viewsize`. On a display with an odd side, such as 1728 x 1117, which a 16-inch MacBook Pro starts with, the view is then one pixel smaller than the display, and the last row keeps the clear color. The Mac and Windows builds treat it as a partial view and leave out glow and blur. | At `cg_viewsize` 100 the view is the display, in every build of the port, the browser's included. Smaller views are still rounded. | On the Mac, a recording paused on Toujane, with a test copy of the 0.5.3 game that offers 1280 x 657 and 1728 x 1117. Before, with Direct3D 9, turning glow or `r_blur` on changed no pixel, and the last row was nearly white with both renderers. After, glow and blur change the picture as they do at 1280 x 720, and the last row belongs to the scene, with both renderers and in both editions. At 1280 x 720 the Original edition's pictures are byte-identical. Metal only; OpenGL and Windows use the same code and were not run. The legacy builds are unchanged. |
| Icons in the world in a smaller view | [`rb_backend.c`](../../src/PC/gfx_d3d/rb_backend.c), `RB_SetViewportCmd` | A viewport command marks the state as 3D and leaves the matrices as they are. The client sends one before its icons whenever its view is smaller than the display. After glow or the sun's glare, head icons and objective markers are then drawn with the flat matrices and don't appear. | Loads the view's matrices with the mark in every build of the port, the browser's included. | `tests/browser/flat_to_world.c`: fails before and passes after in both editions. Seen in a browser on a recording at 1280 x 657 (no icons before the fix) and 1280 x 656 (icons). On the Mac with Direct3D 9 at `cg_viewsize` 99 and at odd sizes, both editions: no icons before, all of them after. DirectX 7 always showed them. The legacy builds are unchanged. |
| Far distance at the fog's start | [`rb_fog.c`](../../src/PC/gfx_d3d/rb_fog.c), `RB_SetIteratorFog` | `r_zfar`, a cheat-protected setting, replaces the far end of the map's fog. Set to exactly the fog's near distance it makes the range zero and the fog constants infinite. | The fog then keeps the map's own far end; the setting still limits the view distance. Every other value works as before. | `fog_mapping` test: fails before and passes after. On Burgundy with fog from 500 to 3,000 and `r_zfar 500` the whole world was drawn in the fog's colour on Metal and OpenGL; it is drawn normally after the change. |

## Votes at the deadline

Native Linux and Windows hosts match their original servers by multiplying
the abstention count by the stored weight in double precision before
rounding up. Mac hosts and the browser keep the single-precision product.
This matters with five abstentions and a weight of 0.2. Two yes votes and
no votes against then fail on Linux and Windows and pass on Mac. The default
weight of 0.5 and votes decided early are unaffected. See the
[server comparison](parity.md#comparing-with-the-original-linux-13-server)
and the vote expiry case in `tests/lp64/game/main_votes.c`.

## Closing the Linux launcher during a game

The Linux client can keep running after the launcher closes its log pipes.
Previously, printing the next console message could end the game with
`SIGPIPE`. The client now ignores that signal so the write fails without
interrupting play. The dedicated server keeps its existing signal handling.
The client check in [tests/linux/launcher.py](../../tests/linux/launcher.py)
closes the output pipes, waits for a new frame and checks for a normal exit.

## Recording playback controls

| Entry | Source and functions | Original behavior | CoD2 Unbound and player impact | Evidence |
| --- | --- | --- | --- | --- |
| Recording pause, speed and step (issue 1139) | [`cl_demo_control.c`](../../src/PC/client_mp/cl_demo_control.c), `CL_DemoControlAdvance`; [`cl_cgame_mp.c`](../../src/PC/client_mp/cl_cgame_mp.c), `CL_SetCGameTime`; [`cl_main_mp.c`](../../src/PC/client_mp/cl_main_mp.c), `CL_Frame`, `CL_Disconnect`; [`cg_draw_mp.c`](../../src/PC/cgame_mp/cg_draw_mp.c), `CG_DrawDisconnect`; [`snd.c`](../../src/PC/snd.c), `SND_Update` | Demo playback uses the client clock. | After the first recording control, playback tracks an independent target server time with fractional milliseconds. `demo_pause` toggles playback, `demo_speed` selects 0.1× through 4×, and `demo_step` advances one snapshot and pauses. Sound follows speeds from 0.5× to 2× and is silent at the other speeds. Pausing holds the picture and sound channels without a connection warning. | The client-clock and timeout tests cover the recording clock, round reset and live packet handling. Whole-recording Mac OpenGL traces match the prior build with the controls unused. Paused pictures taken ten seconds apart are identical on Mac OpenGL and Metal. The clock stays paused after stepping across a round restart on Metal. These checks cover both editions. |
| Jumping in a recording (issue 1139) | [`cl_demo_seek.c`](../../src/PC/client_mp/cl_demo_seek.c), `CL_DemoSeek`, `CL_DemoSeekFrame`, `CL_DemoHoldAtEnd`, `CL_DemoStartAt`; [`cl_cgame_mp.c`](../../src/PC/client_mp/cl_cgame_mp.c), `CL_SetCGameTime`, `CL_GetServerCommand`; [`cl_main_mp.c`](../../src/PC/client_mp/cl_main_mp.c), `CL_PlayDemo_f`, `CL_ReadDemoMessage`; [`msg_mp.c`](../../src/PC/qcommon/msg_mp.c), `MSG_UnpackByTable`; one-line checks in [`cg_ents_mp.c`](../../src/PC/cgame_mp/cg_ents_mp.c), [`cg_event_mp.c`](../../src/PC/cgame_mp/cg_event_mp.c), [`cg_main_mp.c`](../../src/PC/cgame_mp/cg_main_mp.c), [`cg_marks_mp.c`](../../src/PC/cgame_mp/cg_marks_mp.c), [`cg_servercmds_mp.c`](../../src/PC/cgame_mp/cg_servercmds_mp.c), [`cg_view_mp.c`](../../src/PC/cgame_mp/cg_view_mp.c), [`cg_newDraw_mp.c`](../../src/PC/cgame_mp/cg_newDraw_mp.c), [`Fxexport.c`](../../src/PC/EffectsCore/Fxexport.c), [`r_scene.c`](../../src/PC/gfx_d3d/r_scene.c), [`snd.c`](../../src/PC/snd.c), [`cl_keys_mp.c`](../../src/PC/client_mp/cl_keys_mp.c), [`cl_scrn_mp.c`](../../src/PC/client_mp/cl_scrn_mp.c) (`SCR_UpdateScreen`) and [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c) | A recording plays from its first message to its last and then returns to the menu. | `demo_seek <milliseconds>` goes to that time of the recording, forward or back and over a map change; `demo_round next` and `demo_round previous` go to a round's start; `demo <name> <milliseconds>` starts there. Every message up to the target is read and every snapshot taken without being drawn. For a jump back an earlier state is put back first. One is kept for about every half minute that is played or jumped over ([`cl_demo_places.c`](../../src/PC/client_mp/cl_demo_places.c)), as its difference from the state after the map's first message; a jump goes to the last one that leaves room for the frames before the target, and without one to that first state. All of them together take at most 64 MB, in the browser 24 MB. When they no longer fit, every other one goes. A kept state has the client, the game module, the settings the recording has changed, the music it plays, the loudness and echo it has set, and what each weapon in hand is doing ([`cg_weapons.c`](../../src/PC/cgame_mp/cg_weapons.c), `CG_KeepViewWeapons`). Which movement a weapon starts depends on the one it had last, and the view can turn with it. No frame is drawn from inside a jump, also when an item is loaded that the recording's own list leaves out; such a frame ended by clearing state the jump still needed. The last thirty seconds run as frames that are not drawn, because only a frame moves a player's legs: before, a player who had been running for longer than five seconds stood at another point of the step than in straight playback. The last five seconds run with effects and kill lines, without sound. Bullet holes and other marks are as old as the round, so each is noted once with the snapshot it came with (`CL_DemoMark`), and the newest 1,024, all the game shows, are made again five seconds before the target. An effect that a jump leaves out still gives its marks ([`FxScheduler.c`](../../src/PC/EffectsCore/FxScheduler.c), `FxScheduler_PlayEffect`), by the distance from the recording player. At most 32,768 are kept for a map, 2 MB of the 64; then the older half goes. A muzzle flash can still be lit after a jump and out in straight playback, or the other way round: it starts with the first frame after its shot, so its start differs by up to a frame between two straight playbacks as well. Escape stops a long jump where it is. Once a control has been used, the last picture stays at the end, and a damaged recording stops at its last good moment with one line in the console. A new map inside a recording starts the playback clock afresh; before, a controlled clock kept the old map's time. The Mac and Windows builds have this; the 32-bit builds do not. | The `demo_seek` and `demo_unpack` tests cover every kind of jump, both ends, damaged and overlong recordings and the table for unpacking. The `demo_places` test covers what is kept: any state comes back word for word, the room is never passed, and what is thinned out still reaches from the start to the end. On Metal, in both editions, 14 recordings were compared at 50 moments each, a jump against straight playback. Positions, entities, config strings, scores, clock and sound levels are equal, whether the jump begins at a kept state or at the start of the map, and so are the weapon in hand and the movement it plays. The view is equal to within half a degree. Players and bodies are equal too: 353 players and 222 bodies at 80 moments of two recordings stand at the same point of their movement as in a straight playback that runs through to the moment. The straight playback has to be one without a stop, because a stopped picture moves the legs a little; an earlier comparison stopped at every moment and found 341 of 3,640 players different. Before issue 1257 the weapon was held up to 1.9 degrees differently, against 0.15 degrees between two straight playbacks. A return now restores the shared weapon and scope idle clock from nearby frames already watched. Skipped snapshots missed its advances and longer frames round them differently. The clock test checks an exact and an in-between time and a new map. In the same bomb recording on Mac Metal with game shaders, at 51,980 ms the idle clock after a jump was 27,163 ms behind straight playback before the fix. Now the clock and all three weapon angles match. At 35,888 ms the clock matches and the angles differ by at most 0.00030 degrees. At those two times the mean absolute difference per colour channel across the 800 × 600 pictures fell from 3.91 to 2.29 and from 10.81 to 6.03 out of 255. The earlier series did not identify which frame had the largest angle error. Marks at 78 moments: 8,004 in straight playback, of which 27 are missing after a jump and 39 are others, all where the game has no room for more; before, 6,706 were missing. Bob, sway and compass follow the length of the frames, and the camera's shake starts at a random phase; those differ between two straight playbacks as well. How far shadows reach follows the time between two drawn frames. It starts afresh at the end of a jump (`R_ResetShadowCookies`), because a long jump counted as one frame and left the players without shadows. Marks and entities can lie at other addresses. The game notes when a part of the HUD was last shown as it draws it, and a jump draws nothing, so these times can differ after a jump, and a part that fades can be seen a little longer or shorter. 400 random jumps and 60 damaged recordings with the address sanitizer gave no report from this code. A recording played without any control gives the same line of numbers for every frame as the build before. |
| The player's settings while a recording plays | [`cl_demo_seek.c`](../../src/PC/client_mp/cl_demo_seek.c), `CL_DemoRememberDvar`, `CL_DemoDvarChanged`, `CL_DemoSavedValue`, `CL_DemoSeekReset`; [`cg_servercmds_mp.c`](../../src/PC/cgame_mp/cg_servercmds_mp.c), `CG_SetClientDvarFromServer`; [`dvar_cmds.c`](../../src/PC/qcommon/dvar_cmds.c), `Dvar_WriteVariables` | A server can set a setting of the player's game, and the command that does it is part of the recording. Watching the recording sets it again, the game saves it, and it stays after the recording. | The recording still sets it for as long as it plays. The player's file keeps the value from before, also while the recording plays, so a crash or a closed tab in the middle changes nothing. On leaving, the setting itself goes back as well. A setting that the player changes while watching stays changed. On a server nothing is different. The Mac, Windows and browser builds have this; the 32-bit builds do not and get two functions that do nothing in [`cl_demo_seek.h`](../../src/PC/client_mp/cl_demo_seek.h). | The `demo_settings` test runs the real server command, settings and writer: during playback, after leaving, after quitting without another frame, over a map change, after a jump back to the start and to a kept state, for a value outside a setting's limits and for a setting that waits for a restart. |
| Recording cameras (issue 1139) | [`cg_demo_camera.c`](../../src/PC/cgame_mp/cg_demo_camera.c), `CL_DemoCameraAllowed`, `CG_DemoCameraUpdate`; [`cg_view_mp.c`](../../src/PC/cgame_mp/cg_view_mp.c), `CG_OffsetThirdPersonView`; [`cg_players_mp.c`](../../src/PC/cgame_mp/cg_players_mp.c), `CG_Player`, `CG_PlayerFloatSprite` | Playback opens from the recording player's viewpoint. | `demo_camera` selects the recording player, follow camera or free camera. `demo_follow` switches players. Follow uses the third-person wall trace and holds its view if the player is absent. When a new map begins without the followed player, the picture is the recording player's until they are seen there, and a line says so; the same line is said when a free camera's place lies outside the new map. Free camera moves within map bounds on wall time, including while paused. Both camera controls require local recording playback. A player whose eyes are closer than 40 units to such a camera is not drawn. Neither is an icon over a player within 64 units of it. | The `demo_camera` hardening test covers command refusal in connected, recording, and timedemo states, pointer capture, free movement at all six playback speeds, map bounds, a followed player leaving and reappearing, a new map without them, and icons near the camera. On Mac OpenGL a recording of two maps was watched before and after with a player of the first map followed and with a free camera outside the first map's limits. |
| Recording control bar (issue 1139) | [`cg_demo_bar.c`](../../src/PC/cgame_mp/cg_demo_bar.c), [`cg_demo_bar_layout.c`](../../src/PC/cgame_mp/cg_demo_bar_layout.c); [`cl_keys_mp.c`](../../src/PC/client_mp/cl_keys_mp.c), `CL_KeyEvent`; [`cl_demo_control.c`](../../src/PC/client_mp/cl_demo_control.c), `CL_DemoLeave_f`; [`cl_input.c`](../../src/PC/client_mp/cl_input.c), `CL_MouseEvent`; [`cl_scrn_mp.c`](../../src/PC/client_mp/cl_scrn_mp.c), `SCR_UpdateFrame`; [`cg_draw_mp.c`](../../src/PC/cgame_mp/cg_draw_mp.c), `CG_Draw2D`; [`cg_hudelem_mp.c`](../../src/PC/cgame_mp/cg_hudelem_mp.c), `CG_Draw2dHudElems`; [`ui_shared_mp.c`](../../src/PC/ui_mp/ui_shared_mp.c), `Menu_Paint` | A recording has no controls. Almost any key opens the main menu over it, and at its end the game goes back to the menu. | Moving the mouse shows a bar with a time line, the rounds, kills and bombs on it, and the controls; it goes after three seconds and is never in a screenshot. While it is there, what the HUD draws in the lower part of the screen is left out. Until a control is used every key does what it did. After that the bar's keys work with the bar hidden too, other keys no longer open the menu, and at the end the last picture stays with "Watch Again" and "Leave". "Leave" is `demo_leave`: it quits a game that was started with the recording on its command line, and otherwise goes to the main menu as a recording's own end does, without the error box `disconnect` puts there. Escape, the console and the function keys never change. The pictures are the game's own, looked up by name; without them plain fills are drawn. | The `demo_bar` hardening test covers the places, the marks and the keys. A scripted player used every control by mouse and by key in all three cameras, over rounds, a change of maps, the end and a damaged recording, in both editions. Playback with the bar unused matches the build without it pose for pose. |
| What a recording says about its players (issue 1178) | [`demo_facts.c`](../../src/PC/qcommon/demo_facts.c), [`demo_facts.h`](../../src/PC/qcommon/demo_facts.h) | The original game reads a recording only to play it. | The project's own reader also lists shots and grenades for each player and round, who played a round from its start, and which kills were of the player's own team. The recording player's shots come from the magazine in every snapshot, except where a new life began since the one before (issue 1253); those of others are what the server sent, so the least. Playing a recording is unchanged: the game itself doesn't use these lists. | Every one of 2,496 kills in 12 recordings has the team kill the server's log has. The recording player's 287 shots of one recording are the same counted by events and by the magazine. In a recording of an hour, four shots of a player who never fired are gone; the answers for 13 others are the same as before. `tests/hardening/demo_facts.c`, with 55,000 damaged files in both editions. |
| Where everyone was in a recording (issue 1179) | [`demo_facts.c`](../../src/PC/qcommon/demo_facts.c), [`demo_facts.h`](../../src/PC/qcommon/demo_facts.h) | The original game reads a recording only to play it. | When asked to, the project's own reader keeps four places a second of every living player the server was sending, the ways of grenades, the bomb sites and the bomb, who was in the match and when, and where a kill's victim and killer had just been. What wasn't sent stays a gap; a kill cam is left out. Playing a recording is unchanged: the game itself doesn't ask. | Without the option the reader's answer is byte for byte what it was in all ten recordings, in the same time. In recordings of both editions made for this, all eight grenades thrown are found and begin 46 to 48 units from the player who threw them. `tests/hardening/demo_facts.c`, with 55,000 damaged files in both editions. |

## Native audio output

| Entry | Source and functions | Previous native output | Current native output | Evidence |
| --- | --- | --- | --- | --- |
| Mixer lock contention | [`macos_audio.c`](../../src/platform/macos_audio.c), `RenderOutput`, `PrepareSample`, `AIL_load_sample_buffer` | A busy audio lock made the Mac and Windows callbacks return a full buffer of zeros and left the playback cursor where it was. | Game-side decoding and cleanup run outside the mixer lock. Each callback mixes the published audio state directly into the requested buffer, including while a game-side operation holds the control lock. | The device-free native output test holds the control lock while rendering eight buffers. The old code returned eight silent buffers. The current callback returns the expected consecutive source samples. |

## Windows Direct3D 9 rendering

| Entry | Source and functions | Reconciled behavior | Windows Direct3D 9 behavior | Evidence |
| --- | --- | --- | --- | --- |
| Dynamic vertex colours | [`rb_shade.c`](../../src/PC/gfx_d3d/rb_shade.c), `RB_CopyVerticesWithColorConvert` | The byte converter reverses the mark's A, R, G, B bytes. The native OpenGL path rotates them to R, G, B, A for two vertex layouts. | Strides `0x20` and `0x44` use the byte converter and supply B, G, R, A to Direct3D. | Mark producer and vertex upload source. |
| Uncached skinned vertex colours | [`rb_tess.c`](../../src/PC/gfx_d3d/rb_tess.c), `RB_TessXModelSkinned`, and [`rb_shade.c`](../../src/PC/gfx_d3d/rb_shade.c), `RB_CopyVerticesWithColorConvert` | Cached skinned colours reach the device unchanged. The dynamic upload converted colours for the same skinned data when the cache was bypassed. | Skinned vertices retain the colour bytes emitted by skinning in both paths, in every build. Linux and Windows Direct3D builds mark them so that the upload leaves them alone. Other builds reverse the bytes first, and the upload puts them back. Other vertices in a mixed draw batch keep their existing conversion. Without this a soldier's red and blue were exchanged with `r_skinCache` 0, and also with the default setting once a frame held more than the cache's 131,072 vertices, about 21 to 27 soldiers close by. | On the Mac, 11 pictures of a paused recording for each of OpenGL and Metal, DX7 and DX9, both editions: with the cache off they differed from those with it on, now they are the same (Metal: up to 25 pixels differ by 7 of 255 at most). With the cache made small on purpose the same holds. With the default setting every byte is as before. |
| Adapter video modes | [`r_init.c`](../../src/PC/gfx_d3d/r_init.c), `R_InitNativeDisplayModes` | The Windows menu took a shared list that included fixed sizes. | Lists unique sizes of at least 640 × 480 from the selected Direct3D adapter and enumerates its refresh rates. A window uses the adapter under its saved position. | Mode enumeration, enum registration and adapter selection source. |
| Resolution the display lacks | [`dvar.c`](../../src/PC/universal/dvar.c), `Dvar_SetFromStringFromSource`; [`common.c`](../../src/PC/qcommon/common.c), end of `Com_Init`; [`r_init.c`](../../src/PC/gfx_d3d/r_init.c), `R_RegisterAdapterEnum` | Refuses an `r_mode` outside the list with two lines, the second of them empty (the list is built and its end is printed), and then sets the reset value, the smallest size, which is saved. A saved size the display no longer offers becomes the smallest size without a word. | A display can change between two starts, so until startup is over a saved size and a launch command step down to the largest size that fits, with a line that says so. After startup the original enum rejection and reset apply. | `display_mode` test, both editions. |
| Fatal error box (issue 1185) | [`mac_main.c`](../../src/Mac/Main/mac_main.c), `Sys_Error`; [`common.c`](../../src/PC/qcommon/common.c), `Com_Init`, `Com_ErrorCleanup` | The original Windows game writes a fatal error into its console window and waits there until the player closes it. The native build closed that window with the game, so a start that failed ended without a word. | The client gives back the renderer and the mouse, then shows the error in a box in front of everything and ends after OK. Dedicated servers show no box. `COD2_CRASH_NOPOPUP` leaves it out for checks without a person. | The installed CoD2x client on Windows 11, a join without a CD key from Hosting and from Servers, in a window and full screen: the box is in front and has the focus, the game ends after OK. Borderless: the box is in front, the focus stayed with the launcher. |
| Second copy and unclean end, Original 1.3 (issue 146) | [`mac_main.c`](../../src/Mac/Main/mac_main.c), `WinMain`, `Sys_NormalExit`, `Sys_Quit`; [`win_paths.c`](../../src/win32/win_paths.c), `Win_BeginSession`, `Win_EndSession` | The original Windows game (0x466270) keeps the number of its process in `__CoD2MP_s` beside the program and deletes the file when it ends properly. A second copy ends without a word while a program of the same name has that number; after an unclean end the game asks whether to run in safe mode. The native build did neither: two copies ran side by side and saved to the same settings file. | The client keeps `.running` in its writable folder and holds a lock on it, which Windows gives back when the process is gone, so a number given to another program cannot be mistaken for the game. The question, its three answers and the silent end are the original's, as on the Mac. The file belongs to the folder: a copy started with another `fs_homepath` runs beside the first. When the file cannot be opened, the game starts all the same. CoD2x leaves the check out, as it does itself. Dedicated servers have none. A start from the launcher, whose Home says when a game ended badly, and `COD2_CRASH_NOPOPUP`, for checks without a person, skip the question. | Windows 11, both builds on one profile. Before: two copies ran, and nothing was asked after a forced end. Now: the second copy ends at once, a forced end brings the question, Cancel keeps it for the next start, No keeps the settings, Yes runs `safemode_mp.cfg`, a proper end leaves no file; a copy with its own `fs_homepath` and a dedicated server run beside the game. A start from the launcher after a forced end went straight into the game. |
| JPEG texture colours | [`win_jpeg.c`](../../src/win32/win_jpeg.c), `WinJpeg_Decode` | Widens the JPEG library's R, G, B rows with an opaque alpha channel. | Widens to B, G, R, A for `D3DFMT_A8R8G8B8`, preserving the picture's red and blue channels. | JPEG component definitions and the raw image upload format. |
| Saved-screen blur | [`rb_backend.c`](../../src/PC/gfx_d3d/rb_backend.c), `RB_BlendSavedScreenCmd` | The quad reverses the vertical coordinates for a bottom-row-first screen copy. | Uses top-to-bottom coordinates for the top-row-first Direct3D copy and the existing half-pixel-biased 2D projection. | The `StretchRect` copy, saved target dimensions and `RB_Set2D` projection. |
| Hardware gamma opt-out | [`r_init.c`](../../src/PC/gfx_d3d/r_init.c), `R_SetColorMappings`, and [`win_d3d9.c`](../../src/win32/win_d3d9.c) | The reconciled backend skips setting gamma when `r_ignorehwgamma` is on. The native backend bypassed that check and forced gamma support. | Respects the device capability and the dvar for startup and live changes. Restores the saved ramp when the player opts out or closes the device. | Native startup, dvar update and shutdown paths. |
| Hardware gamma recovery | [`win_d3d9.c`](../../src/win32/win_d3d9.c), `Win_D3D9_CheckGammaRamp`, and [`r_init.c`](../../src/PC/gfx_d3d/r_init.c), device recovery | Submits a ramp without reading back the result. | Checks the swap-chain ramp after a gamma change, renderer restart, device reset or focus return. Reapplies a mismatched ramp and bounds retries when the driver declines it. | Direct3D ramp readback and renderer lifecycle source. |
| Multisample quality | [`win_d3d9.c`](../../src/win32/win_d3d9.c), `Win_D3D9_MultisampleLevels`, and [`r_init.c`](../../src/PC/gfx_d3d/r_init.c), device creation and reset | Uses the highest quality level reported for the back-buffer format. The Windows build previously always selected index zero. | Uses the highest level supported by both the back buffer and its depth-stencil surface on the selected adapter. A driver that reports fewer depth levels can limit the selection. Device reset uses the quality selected at creation. | Startup logs the reported color level count, the usable count and the selected index. Physical driver results are pending. |
| GPU synchronization | [`rb_backend.c`](../../src/PC/gfx_d3d/rb_backend.c), `RB_IsGpuFenceFinished` and `RB_ExecuteRenderCommands`, and [`r_init.c`](../../src/PC/gfx_d3d/r_init.c), device creation and reset | The Windows build polled a stand-in that always completed. | A device-owned event query implements the beginning-of-scene and before-present waits. Explicit waits stop if a driver keeps returning pending past the signed cycle limit. If the driver cannot create an event query, the renderer logs that and continues. | Query lifecycle and frame call sites. Hardware timing and device recovery checks are pending. |
| Player shadows | [`r_shadowcookie.c`](../../src/PC/gfx_d3d/r_shadowcookie.c), `R_AddShadowCookie`, and [`rb_backend.c`](../../src/PC/gfx_d3d/rb_backend.c), `RB_BlurShadowCookieCmd` | Draws the caster flipped for a bottom-row-first target, looks it up unflipped and blurs with flipped ranges. | Draws the caster unflipped, flips the lookup and uses the unflipped blur ranges for the top-row-first target, as the original does. The Windows build previously mirrored each shadow inside its box. | [`run_shadow_cookie.py`](../../tests/lp64/renderer/run_shadow_cookie.py) places a caster's points and looks them up on both target layouts. On a physical Windows 10 PC, on the same frames of a Toujane recording, the shadow's correlation with the original's went from 0.50 to 0.97 in third person and from 0.18 to 0.97 beside another player, in both editions. With shadows off, in DirectX 7 mode and in the rooms of Carentan, before and after are equal in every pixel. The Mac's Metal renderer uses the same code (issue 1117): in both editions the centre of the darkened area moved from 4 to 15 pixels away from the original's to 0.2 to 5, at 1024x576; on Burgundy it moved from 19 pixels away from OpenGL's to 2. OpenGL keeps its code. |
| Viewport constants | [`rb_state.c`](../../src/PC/gfx_d3d/rb_state.c), `RB_UpdateViewportConstants` | Flips the vertical centre and passes texture bounds in `renderTargetSize`. | Leaves the vertical centre unflipped and passes the target's size and its inverse, the original's values. The stock game's views are vertically centred and its shaders read only the inverse, so its picture is unchanged. | [`viewport_constants.c`](../../tests/lp64/renderer/viewport_constants.c) built for both target layouts. The Mac's Metal renderer passes the same values (issue 1130); eighteen frames on Toujane (both editions), Burgundy and Carentan with glow, distortion and soft smoke on are byte-identical before and after. |
| CoD2x film colour | [`r_cod2x_film.c`](../../src/PC/gfx_d3d/r_cod2x_film.c), [`r_rendercmds.c`](../../src/PC/gfx_d3d/r_rendercmds.c), [`win_film.c`](../../src/win32/win_film.c) | The Mac clients apply the enabled film controls to the completed scene before the HUD. | The Windows CoD2x Direct3D 9 client applies the same controls. It uses scene depth for separate sky saturation when depth is available. DirectX 7 mode skips the pass. | A Direct3D 9 device under Wine compiled the film shader, read back the expected world and sky pixels from the graded region, and kept the surrounding pixels, alpha, viewport and shader constants. Physical Windows colour and multisample comparisons are pending. |
| Spectator glow behind cover (issue 42) | [Direct3D 9 spectator pass](../../src/PC/gfx_d3d/r_cod2x_xray_d3d9.inc) and [team colours](../../src/PC/cgame_mp/cg_cod2x_spectator.c) | Two rings of light coloured the interior of a player behind cover. A blank X-ray colour skipped the personal team colour. | The preview leaves the scene inside the silhouette alone except for the health indicator. It draws a soft halo and a brighter core outside, with the centre fade in virtual screen units. An explicit X-ray colour takes priority over personal and server team colours. | [Device test](../../tests/cod2x/xray_device147.cpp) measures the interior, outer gradient and uncovered edges. [State test](../../tests/cod2x/test_xray147.c) fails a blur pass and checks surface restoration. [Spectator test](../../tests/cod2x/test_radar_engine.c) checks colour selection. |
| Spectator outlines with multisampling (issue 42) | [`r_cod2x_xray_d3d9.inc`](../../src/PC/gfx_d3d/r_cod2x_xray_d3d9.inc), `xrCompose` | Multiplying coverage by the hidden fraction left a coloured edge on a visible player. | The CoD2x revision 7 pass subtracts visible coverage from the player and health masks on Windows, Linux and Metal. | [Device test](../../tests/cod2x/xray_device147.cpp) with and without four samples, both teams and both visibility settings. |

### Kept differences from the original's Direct3D 9 renderer

The original renderer's code was read for each of these (issue 834). They are
left as they are on purpose.

| Entry | Source and functions | Original 1.3 | Windows Direct3D 9 build and player impact | Reason |
| --- | --- | --- | --- | --- |
| Depth clear with several multisample quality levels | [`r_scene.c`](../../src/PC/gfx_d3d/r_scene.c), `R_AddClearCommandsForFrameBuffer` | With a quality level above zero and either Shadows or soft smoke edges on, clears colour alone at the start of the scene. | Every 64-bit build clears colour, depth and stencil in every frame. | The earlier depth passes draw into the single-sample depth buffer, so the multisampled one would keep the previous frame's depth. A driver that reports one quality level never took this path. With that path forced on a PC whose driver reports one level, the world vanished behind the clear colour; with the full clear the picture is whole (issue 1118). |
| Video memory figure | [`r_texturemem.c`](../../src/PC/gfx_d3d/r_texturemem.c), `R_AvailableTextureMemory`, and [`macos_display.c`](../../src/platform/macos_display.c), `MacDisplay_GetVideoMemoryInfo` | Asks DirectDraw for the graphics card's memory and caps Direct3D's texture figure with it. | Caps Direct3D's own figure with an eighth of system memory, at most 1 GB. Automatic texture detail is full from 300 MB on, so a PC with 2.4 GB of memory or more gets the detail that Direct3D's figure allows. A card with less memory of its own can get finer textures than the original chose. | DirectDraw's figure is 32 bits wide and does not describe integrated or large cards. Texture detail can be set by hand. |
| Depth buffer size in a window | [`r_rendertarget.c`](../../src/PC/gfx_d3d/r_rendertarget.c), `R_InitRenderTargets` | In a window, makes the depth buffers as large as the whole desktop. | Makes them as large as the picture. No visible effect. | Direct3D needs a depth buffer at least as large as the picture; both are, and the buffers are made again whenever the size changes. The smaller one uses less graphics memory. |
| Vertex layout a shader cannot use | [`rb_shade.c`](../../src/PC/gfx_d3d/rb_shade.c), `RB_DrawSingleTechnique` | Stops the game with a fatal error that names the vertex type, shader and material. | Leaves that draw out and writes the same three names to the console once per material. | A faulty material in a custom map or mod costs one surface instead of the match, and the log still names it. |
| Renderer setting default | [`r_dvars.c`](../../src/PC/gfx_d3d/r_dvars.c), `r_rendererPreference` | Defaults to `none`, which picks Direct3D 9 when the card can run it, else Direct3D 7. | Defaults to `dx9`, which picks the same renderer in both cases. Only the startup line that gives the reason differs. | Same result. |
| Full screen refresh rate | [`r_dvars.c`](../../src/PC/gfx_d3d/r_dvars.c) and [`r_init.c`](../../src/PC/gfx_d3d/r_init.c) | A temporary list containing only 60 Hz discarded the saved refresh rate before the display modes were read. | Native clients register the rate against the display list. When full screen needs a different rate for the chosen size, the menu shows the selected rate. | The display fixture covers 50, 60 and 75 Hz across two sizes and a video restart. |
| Full screen setting | [`r_dvars.c`](../../src/PC/gfx_d3d/r_dvars.c), `r_fullscreen` | The renderer marks it read-only, so the console refuses a change while the game runs. | Can be changed from the console and applies at the next `vid_restart`. Saved as in the original. | Lets a player leave full screen without restarting the game. |
| Window position and detail range settings | [`r_dvars.c`](../../src/PC/gfx_d3d/r_dvars.c), `vid_xpos`, `vid_ypos`, `r_lodScale` | Position from -4096 to 4096; detail scale from 1 to 4. | Original 1.3 has the same defaults and ranges. The CoD2x edition uses CoD2x's: position from -100000 to 100000, detail scale from 0 to 1 and saved. | Follows each edition's own reference. |
| Second renderer thread setting | [`r_dvars.c`](../../src/PC/gfx_d3d/r_dvars.c) | Registers `r_smp_backend`, on, for a second renderer thread that runs only when `r_smp_backend_allowed` is on. | Does not register it. `r_smp_backend_allowed` stays off. No effect on the picture. | The renderer runs on one thread here. |
| Exact halves in renderer rounding | `floorf(x + 0.5f)` in the renderer sources, for example [`rb_imagefilter.c`](../../src/PC/gfx_d3d/rb_imagefilter.c), [`r_sky.c`](../../src/PC/gfx_d3d/r_sky.c), [`r_water.c`](../../src/PC/gfx_d3d/r_water.c) and [`rb_tess.c`](../../src/PC/gfx_d3d/rb_tess.c) | Rounds a value that lies exactly between two integers to the even one. | About sixty places round it up. The result differs by one step (one of 255 in a colour, one millisecond in a fade, one blur sample or cylinder segment), and only when the value is an exact half. Text and HUD positions already round as the original does. | A shared change to image loading, water and lighting for a difference of one step was not worth its risk. |

## Windows input and script text

- The CoD2x Windows raw input handler drops absolute-position mouse reports in
  both raw modes. A handler test delivers mixed relative and absolute records.
- Windows script floats and vector components use three exponent digits in
  scientific notation, matching Original 1.3. The [script number test](../../tests/fixes13/script_number_text.py)
  covers the three-digit Windows output and the shared format.

## Compiler declarations and unused values

The Windows warning review added declarations for the trajectory cosine,
script weapon comparison, obituary version and dedicated-mode check. It
removed unused results from void renderer and preference helpers and an
unused attachment mask. Animation text ends with a character zero and
Huffman link slots use integer zero. The Windows socket option passes the integer
buffer through the byte pointer its API takes. These edits preserve the
values passed by existing callers.

Fourteen functions were declared with one type where they are called and
another where they are defined, such as a byte against an integer. The
declarations now stand in `headers/PC/shared_calls.h`, which both sides read.
The optimised browser build turns such a call into a stop, so a hosted match
ended when a player touched a trigger that fires once. The stand-ins for
Apple's functions take the types their callers use. In the other builds only
the width of a returned value changes.
`tests/browser/call_types.py` looks for new mismatches.

## Native dedicated server privacy

The native Original and CoD2x servers treat `dedicated 1` as unlisted. A
status or challenge packet cannot trigger the stock master lookup, and
unlisted challenges are answered by the server without using Activision's
authorization service. CoD2x also skips master address lookups and scheduled
server and zPAM update checks in this mode. This applies to the native
engine on Windows and macOS, including when their launchers host a LAN
server. Public hosting retains the existing master and update behavior.

## CoD2x dedicated zPAM updates

CoD2x 1.4.6.8 updates zPAM under the game folder. CoD2 Unbound writes the
verified archives and update state to the dedicated server's own
`fs_homepath/main`. On Mac and Linux that folder must be the home's own plain
`main` (a link to any other folder is refused), and every step of the update
checks that it is still that folder. Archives already installed in the game folder can
start the server. At a map change, the server can mount the updated
archives from its home. Hosting keeps the accepted update when it
restarts the same competitive server.

## Native CoD2x hardware checksum

[`Com_CheckSetRecommended`](../../src/PC/qcommon/common.c) reads the archived
`sys_configSum` numerically before saving the CoD2x hardware record. At that
point a profile can have loaded it as an unregistered string. Reading the
integer union member directly stored bits from the string pointer as the
checksum. A saved zero or a checksum from an Original session now survives a
CoD2x start unchanged. CoD2x continues to skip the recommended settings table.

## Browser legacy effect channel scale

In #923 the browser normalized the keys of older effects and then applied the same inverse scale a second time. At `505938ad`, the browser takes the Mac and Windows calculation in `FxChannel_CreateViaMigration`. The curve keys use the inverse and the scale range retains the original magnitude. The pointer layout and the legacy native paths are unchanged.

The heavy smoke size channel on macOS grew from 18.5 to 45 at the midpoint of the range. In Chrome 156 the previous browser path produced 0.00514 to 0.0125. All 601 samples in each edition now match the Mac within 0.00001. The regression test in `tests/browser/fx_migration.c` also covers constant, decreasing and unit scales. All four WebAssembly configurations passed. Eight Mac and two Windows cross-build object comparisons preserved the native code sections.

## Browser menu macro expansion

A mod can form a button label's setting name by joining a quoted prefix to a
quoted number with `##`. The old wasm32 path treated both `#` and `##` as
requests to turn a parameter into text. The four buttons in issue #983 had
outlines but no labels. The browser now uses the desktop `PC_ExpandDefine`
implementation, which leaves `##` for `PC_MergeTokenPaste`. Token layout and
the legacy i386 path stay unchanged.

The menu source regression covers quoted suffixes, identifier pasting and a
single `#`. It failed on the old wasm32 code and passed on the updated code
and Mac arm64. An offline comparison with the same mod popup showed all four
test labels on Mac and in both browser editions. On the occupied Original
server, all four downloaded archives matched by SHA-256 across the two runs.
Chrome showed the four server labels after the change. Eight Mac objects
and two Windows client objects matched the previous build.

## Browser function declarations

Browser callers use the shared prototypes in `headers/dvar_register.h`, either directly or through `web/dvar_register.h`. Five callers in the shared registration review matched their preprocessed bodies on main after excluding the registration declarations and giving the compiler the same source file names. Clang targeting wasm32 checked the shared declarations against the registry and both Mac wrappers in Original and CoD2x with both patch settings. The server command file also changes CoD2x behavior and needs a separate review.

Five more files needed prototype corrections. Offhand settings and the retail key editor use the registry's unsigned short flags. Message decoding passes a `char` to `I_CleanChar`. Animation tree loading uses the parser's `Scr_AddSourceBuffer` signature, and the script VM header declares the integer argument to `Scr_InitSystem`. In all four browser projections the compiler accepted each revised declaration alongside the active definition and rejected the previous declaration. The key editor shares a file with the server list, so its current review also covers the changes below.

The wasm32 compiler checked both renderer text export types against the definitions in `r_font.c` and verified pointer slots 71 and 74 used by `GetRefAPI`. It also checked the screen draw callback types against those exports and compiled the screen caller alongside the actual main-thread query definition. In both editions and patch settings the old export header failed both type checks. The old screen caller failed both callback checks and conflicted with the main-thread query definition.

The recording indicator uses completed kilobytes and the edition’s font scale. For ten file positions from zero through the maximum signed 32-bit file position, the browser painter submitted the same label and scale as the arm64 painter in both editions. The CoD2x scale of 0.2 matches the released 1.4.6.8 patch.

The main-based release check matches both revisions of each caller and checks the shared header against the reviewed revision. Each source review applies only to the named browser files. The catalog below lists the paths and revisions.

Two files of this review change more than a declaration. `Sys_SnapVector` in `win_shared.c` rounds to the nearest whole number, as the Mac build does. The browser cut the fraction off before, so a hosted match moved players slightly differently. `macos_compat.c` makes the WebGL context in the thread that runs the game, prepares the drawing programs with it and keeps it when the video system restarts.

The review at `306a28da` covers two new declarations in `webgl2_compat.h`: one for binding a vertex layout, which the engine's own name now leads to, and one for the number of vertices a draw may name. Screenshots include this header and use neither.

## Browser server list and favourites

The page fetches the directory and signals the game thread to populate the Internet list. The game still queries the selected servers for their details. In 1.3 the browser packs voice and the advertised PunkBuster flag into bits 0 and 1 of byte 32. This keeps the cache record at 144 bytes and preserves old voice-only entries. The browser sorts maps by display name and uses separate columns for the server flag and ping. The 1.0 layout keeps ping in column 9.

The browser reserves the same 16 typed ping records as the native client. It starts up to 28 directory queries in 1,050 ms, leaving space for other requests within the relay’s limit. Waiting for a slot keeps the refresh active and does not count towards a server’s ping. Both editions listed all 64 local test servers on two consecutive refreshes in headless Chrome 156 on macOS.

The fallback for an empty directory message uses the engine patch version. Both editions passed the cache and sorting tests. The Mac arm64 and wasm32 list builders agreed on the results of all 8,640 combinations of ten filter settings for five test servers. Chrome on macOS showed the expected players, scores and pings for each server in both editions. A favourite saved from Internet remained selectable after a full browser restart and returned the same dedicated server details.

## Browser server ports and settings without a number

Two differences from the Mac's Original 1.3 are kept on purpose.

`NET_AdrToString` in `net_chan_mp.c` writes a port above 32767 as it is. Original 1.3 writes it as a negative number, and so does the Mac outside the CoD2x edition. The page reads a server's address from this text before a join, and a favourite saved from the server list is kept in it. Neither can use a negative port.

`dvar.c` does not take a value that is not a number, such as `nan` or `inf`. `Dvar_FloatInDomain` refuses it, as it does a value out of range. Where the game brings a value into range, `Dvar_ClampFloatToDomain` and `Dvar_ClampVectorToDomainWithReset` take the setting's reset value instead, or zero or the lowest allowed value when that is no number either. On the Mac `nan` passes the range check and stays.

## Browser multiplayer compass markers

The browser reads teammates and packed compass positions from the next snapshot, as the native client does. A teammate action marker fades over the direction arrow. Free-for-all skips the teammate pass. The previous browser code read the older snapshot and kept the action marker opaque through the fade. The draw-call test in `tests/browser/compass_markers.c` checks both ways of receiving a position, the fade endpoints and midpoint, and filtering of local players and spectators.

## Browser multiplayer scoreboard

The browser uses the native client-info array, scoreboard column order and widths, team ping column, six border rectangles and expired-fade return. The original Mac 1.3 column table is at 0x36e6e0, the team ping placement at 0x1c5a0a and the expired-fade return at 0x1c76cb. A draw-call comparison on arm64 and wasm32 checked both editions, all 64 client slots and row widths of 374 and 382. The keyless Beltot match check holds and releases the scores binding and verifies the panel and return to gameplay. In both editions, the DX7 panel showed the two team flags, the local player and separate score, deaths and ping columns.

## Browser render-target storage

The browser allocates separate full-size images for the post-sun and saved-screen captures and releases each at renderer shutdown. The previous build shared both with the dynamic shadow image. In a Farmhouse replay, red, green and blue writes to the three textures read back as blue in all three. Both revised editions retained the three colors and restarted from 800×600 to 1024×768 before playing the demo. The renderer fixture checks independence and release counts across two initializations.

## Browser brightness

The browser applies the game's brightness ramp to the finished canvas. Passing
the 16-bit values straight to the SVG filter left some colours one step too
dark in Brave and Firefox. The [browser ramp](../../src/web/seams/r_init/04.inc)
now rounds each entry to the nearest 8-bit value, as the [Linux pass](../../src/platform/linux_gamma.c)
does. Interior values sit 1/1024 of a step above that level so conversion to
a float followed by truncation preserves the same byte as rounding. Black and
white stay exact. Normal brightness and the hardware gamma opt-out still
remove the filter. [The test](../../tests/browser/display_size.mjs) covers every
16-bit input with both conversions.

## Browser Gaussian and glow filters

WebGL allocates color targets at their requested dimensions, so each pass samples the full normalized texture extent. The browser uses the native per-axis radius, unsigned viewport height, empty-pass source selection and residual-radius comparisons. Eight filter construction cases passed on arm64 and wasm32 in both editions. A four-corner WebGL readback on Chrome, Edge, Firefox and Safari checked 200×150 and 201×151 targets and a 256×128 control. The previous wasm32 code missed three corners per pass on both non-power-of-two targets. The revised passes sampled all four in each orientation.

The 15 December review at `2e80224b` includes the shared pass limit from #557. The other changes since the prior review select the native Windows orientation for Direct3D 9. The WebGL path and its dependencies are unchanged by those Windows edits. The filter test checks capacities zero through sixteen with and without downsampling. Both wasm32 editions and the Mac test passed. In live Firefox DX9 matches, Original with one sample and CoD2x with four retained every byte in the three full scene copies checked per edition.

## Browser Farmhouse DX9 replay

At 12,050 ms in the outdoor CoD2x demo, the 800×600 Chrome 156 WebGL 2
capture on macOS and the Mac OpenGL capture with the original shaders
differed by 0.01855 RGB levels out of 255 on average. No patch was visible
at normal size. In the 232×206 first-person crop at (398, 324), one pixel
at (405, 453) differed by eight levels in its largest channel. Two hedge
pixels at (40, 248) and (163, 264) differed by 45 and nine levels with
glow enabled. These isolated differences remain in this view. Switching
glow off left the same three locations above or at the eight-level threshold.

## Browser scripted multiplayer HUD

The browser shares the port's scripted HUD placement, timing, snapshot selection and draw order. Separate stock and CoD2x Farmhouse matches each recorded overlapping server-created HUD elements. At 800×600 in DX9, each browser replay and its Mac counterpart drew exactly 5,000 magenta and 10,000 cyan pixels at the reference coordinates. The compiled HUD checks also cover the clock needle, player names, fractional countdown, fade and waypoints.

Browser hosts use the native script field conversions, method lookup, type changes and movement resets. The stock and CoD2x host fixtures cover 13 cases and agree with the Mac arm64 sanitizer tests. In fresh matches, both browser hosts returned the expected font, alpha and color and rounded the half-byte inputs to even.

## Browser multiplayer loading stages

The 1 January review at `7c4e91e75` covers the thin HTML shell, the typed startup script and the compiled controls stylesheet (issue 1068). The shell keeps the fallback message, links and inert engine placeholder. The startup script verifies the build before running the engine. It owns the file picker, profile, launch arguments, network callbacks and shutdown. React draws the loading panel. The engine still owns the canvas and reads input directly.

The picker requests access during the click and permits the same choice again after a failed read. Removing a cache cannot leave it offered as a usable copy. Repeated Retry Save clicks share a single pending sync. Failure to close the optional report no longer repeats a successful save, and canceling a server start stops its pending frame request. The input, launch and connection checks run against the built script. The themed controls matched the earlier pictures and computed layouts in all 16 comparisons.

The 1 January review at `34d5a15e1` covers the page and its two scripts and stylesheet. The display callbacks still read the canvas and engine directly. Home now buffers the latest standalone status while its own card is visible. A visible card updates its text and byte counts even if the browser suspends painting. Save Log records fixed causes and HTTP codes without file paths or text from a server. A missing page script leaves a named error and a working Reload link.

In Brave, both editions exposed the title and explanation to accessibility tools in all 15 standalone states. The recovery controls worked with Tab and Shift-Tab. Escape left the explanation on screen. Ten alternating warm starts per version and edition showed no later median first painted game frame. Reload, Quit and a second start also worked.

The 1 January review at `20c5b5d42` covers the page, its startup helpers, the new React card and the stylesheet. The standalone card uses the launcher's heading, controls, progress bar and colours. The canvas, input listeners, display sizing and game arguments stay with the engine. A direct start from the cache no longer asks for permission to open the old folder too. The sharing alert clears when a match opens and a failed stop no longer reports a sharing failure.

In Brave, both editions showed all 14 folder and error states at desktop and phone widths, plus a working fallback when the new script was unavailable. The download label and progress control both read 73% for the same notification. Both editions still verify the build before consuming a launch request. The profile lock covers the final writes and a denied request cancels the delayed notice about another tab.

The browser forwards each nonempty engine loading string to the page on the main thread. The engine still copies the string into the retail loading screen, prints it and refreshes the screen. The host check in Chrome verifies all 13 notifications and their page messages when a player starts a Beltot server from the retail menu. A keyless Chrome replay in each edition displayed all 13 Farmhouse stages in native Mac order, including inline models before server models. In both runs the shader display reported 150 material stages loaded, zero failed and ten of ten GPU programs linked, including scene depth, soft particles and the debug normal display.

The 25 December review at `af540807` found one changed dependency, the page. Its changes concern full screen, the raw mouse and one more startup argument. The loading messages and what shows them are unchanged.

The 25 December review at `4bfefaea` found one changed dependency, the page. Its changes concern a page that is left and a hosted server that ends with an error. The loading messages and what shows them are unchanged.

## Browser card for a server that needs PunkBuster

When a server started from the launcher sends the player away for PunkBuster, the game thread tells the page so next to the wrong password flag it already had (`host_main_loop.c`). The page's starting card then names the reason, keeps the server's own sentence, which the game prints, behind Show Details, and closes the game. A server joined from the game's own menu shows the game's error box, as on the other systems.

The 25 December review at `8d342129` read this against the fifteen reviews that depend on `cl_main_mp.c`, `common.c`, `ui_main_mp.c` or `shell.html`. In the engine only the text of that one refusal and the title of its box changed, for every system. In the page, the connection callback has one more argument and the game's printed lines are also checked for that sentence. Drawing, voice, recordings, startup arguments, keyboard input and the server list are unchanged.

## Browser host chat recipients and status replies

Browser-hosted chat checks all configured player slots. A wasm32 test followed global and team chat through the game and server command functions, including occupied slot 63, lower-slot reuse and the dead-chat setting. UDP status reads scores by slot after game initialization and sends zero before it. It reports a mod for an impure server, a custom game directory or a referenced non-stock archive. The original Wasm response always sent a score of zero and inverted the game-directory check. A keyless Chrome host on Farmhouse returned test-player scores 10, 11 and 12 through the UDP relay, then returned −7 for the new occupant of slot 1. The same game command source queues a fast restart for restart votes and clears voting flags across all configured slots. In two consecutive votes with slot 1 vacant, both higher-numbered clients could vote once each in stock and CoD2x.

In Chrome on El Alamein, the browser host called two restart votes in each edition. The guest pressed F2 first. Both screens showed “Vote failed” and the server ID stayed at 16. The guest then pressed F1. Both screens showed “Vote passed” and the ID advanced to 17. The guest returned to play and the host still answered after the guest left. These were separate browser processes on one Mac using loopback. The server’s 1.3 information reply also includes the same final setting as the desktop build. The separate voice channel change described above still requires the legacy build comparison.

## Browser stream playback and Web Audio

The browser opens the SDL audio device on the page and detaches its callbacks before shutdown. The mixer briefly retries a busy lock without blocking the page. The page mixes resident audio without waiting for a decoder thread. Long regular MP3s use a packet index and a bounded ring of decoded samples. Other supported streams use their full decoded length. Seeking retains the cached audio but starts the downsampling history at the requested frame, as the desktop stream worker does.

The spatial audio driver uses the adjusted playback rate for both the mixer and the duration it reports to the compass. The previous wasm32 path used the original rate for the timer. The spatial duration test in `tests/browser/entity_events.py` checks the channel and compass times with a synthetic sample at three playback rates. This change leaves stream decoding and the Web Audio output path untouched.

On December 15 the first frame after a pitched seek matched the desktop minimp3 path on all 71 local tracks. The comparison used the Windows port's decoder and worker code compiled on macOS. Chrome and Firefox matched the WebAssembly test hashes for all seven playback windows per track. Both installed editions produced stereo output in Chrome and quit normally. The compiled native mixer code was unchanged in four Mac and two Windows configurations.

Keep the browser MP3 timeline aligned with the original Windows decoder (#950). On December 20 the first 16,384 frames of all 70 non-silent tracks had their strongest correlation at zero shift in both channels. Core Audio was 529 frames earlier at 44.1 kHz. The silent track cannot establish timing. On five full-length tracks, the browser also aligned with windows taken from the Windows decoder output at the requested seek, end and loop positions. Advancing every track by 529 frames would change the ending of the rain ambience.

Stream duration is a separate difference. Both current mixers report decoded frame time. The original Windows library under Wine reported 72–73 ms more on all 71 files. Removing only the leading and trailing tags on temporary copies of two tracks reduced that estimate by 64 and 8 ms respectively. The decoded music was identical. Keep loop boundaries at the end of the decoded audio. A seek specified as a fraction of the reported duration can still start at a different position.

## Browser archive installation

The browser declares `DL_InstallArchive` for both direct and redirected downloads. The game connection still needs to install files when HTTP redirects are disabled. The browser uses a copy fallback when browser storage cannot rename an archive. Mac and Windows keep their existing declarations and installation paths.

The 16 December review at `071b0cf2` covers the three Emscripten declarations in `www_download.h`. The client reconstructs the server’s full download block number when the wire counter wraps (#967). Both download routes install through the same function. The browser checks redirected archives against the requested version (#972) and releases the matching partial after a successful transfer through the game connection (#973). The client also handles the CoD2x source and rebuilds the list on reconnect (#975, #976). A new game state can arrive before the last download completes. The filesystem now checks for completed installs before comparing the required archives again (#980). It clears the marker on startup after rebuilding the search paths. Mac and Windows do not use these declarations.

In `d17c7c3e` the browser also declares `DL_CanRetryFromServer` (#981). The desktop client reports an error if a mirror fails after the server disconnected the player. For a missing, stale or unreachable file, the browser can reconnect once. It reports the failure on the next redirect only if the server and archive still match within 60 seconds. The game server decides whether to supply the file directly. This preserves the saved web download preference. Cancellation, storage errors, access denials and HTTP 429 do not trigger this recovery.

The follow-up review at `d52068a9` (#989) found one change in the five dependencies since `d17c7c3e`. For a valid requested archive, the browser acknowledges a malformed redirect before reporting failure. This lets the server offer the game transfer without opening the address. The archive declarations, installer and file checks are unchanged. Chrome 156 on macOS received the file directly in Original 1.3 and CoD2x and verified the stored bytes in both cases.

On December 15 the installer passed move, copy, existing-file and failed-install checks with redirects compiled out in both editions. With redirects enabled, Chrome verified two different maps with the same name after an interruption. Original 1.3 and CoD2x also reached a local match after restarting Chrome when a host omitted its file validator. Both installed files matched their server digests.

The follow-up review at `25e0db14` found one change among the installer dependencies. The browser retries HTTP 408 and 500 once. With the relay timeout handling in `b8e439b3`, both editions recovered in Chrome from a temporary error at byte 131,072 after a browser restart. When the file host stayed unavailable, both accepted the archive over the game connection and rejoined without another transfer. The installed files matched the server digests. See #960.

On December 16 at `cb9a1769`, the four declarations were unchanged from `d52068a9`. They appear only in the two WebAssembly editions for both patch settings. The block counter, installation and archive change tracking implementations are unchanged. The retry decision now also accepts an interrupted response after the web host's retry failed (#996). The worker continues matching partial responses without using the retry (#994). The review now includes the partial cache header because the worker can reclaim older incomplete files when they cover a browser storage shortfall (#999).

In Chrome 156 and Firefox 161 on macOS, a simulated shortage of 4,096 bytes with real browser storage removed one older partial. The second server's map installed and the first resumed at byte 131,072. Both maps matched their expected contents. With regular storage estimates, both Chrome game editions resumed a 3,146,004-byte mod after restarting the browser, entered a local match and verified its digest after Quit. The Mac and Windows client parser object comparisons matched. All four WebAssembly download configurations compiled.

On 16 December, the review at `7a2a9d0b` found one changed dependency since `cb9a1769`. A completed response without an IWD signature now takes the same recovery path as a mismatched archive. Local read errors still stop the download. The four browser declarations and the retry limit are unchanged. In Chrome 156 on macOS, both editions recovered from an HTTP 200 error page on Brecourt and again on Toujane after the server replaced its mod under the same filename. Each join used one direct transfer. Both stored versions matched their expected SHA-256 digests after Quit.

The 16 December review at `cddcf846` covers the downloader change since `7a2a9d0b`. When a file host omits Content-Length, the worker can use the size from the game redirect to check available space. This estimate does not determine the archive checksum or the end of the stream. A full reply with a matching strong ETag can keep the previously verified prefix and length. The four declarations, native code and retry count are unchanged. Chrome 156 and Firefox 161 on macOS retained the same 131,072 bytes across two full replies to a range request, including an interruption before that offset. Both editions in Chrome joined Brecourt and then Toujane after a mod changed under the same name. Both stored hashes matched after Quit.

The 16 December review at `5e818b9c` covers the download cache and writer since `cddcf846`. The worker now checks available storage before reserving space for a new or resumed transfer. The first chunk triggers the slot and byte limits. This order prevents a delayed storage estimate from charging the same shortage twice. A failed reservation keeps the saved prefix. A failed write still discards it. Chrome 156 and Firefox 161 on macOS kept the newer partial downloads when removing the oldest one met both limits. Chrome kept all 64 when their combined size could not cover the shortage. The four browser declarations and the native parser are unchanged.

The browser reads archives with fewer and larger requests, because each one crosses to another thread. It keeps the file lists of the open archives in memory, up to 8 MB in total, and reads up to 256 KB at a time. An entry's header and its first block come in one read. Archives beyond the limit are read from storage as before. The checks for damaged archives are the same code as on Mac and Windows. Their test cases also passed on the browser's own path, compiled natively and for wasm32.

When a server names a web address that fails and then never sends the file, the engine's own watch ends the wait. It reconnects once after 15 seconds and then reports an error (`cl_main_mp.c`). Until a web address is named, the browser times the request itself.

After the game has asked a server for a file, the browser sends the server nothing else until the answer is there (`cl_main_mp/01.inc`, `cl_input.c`). A server disguises each message with the last command it has from the player, and the relay fetches a web address only when it can read the server's answer under the request itself. A player who joined a CoD2x match in competitive mode for the first time spoiled that: the server's settings raise `rate` and `snaps`, the game sent its changed settings right behind the request, and the relay refused the address with 403. The file then came over the game connection, far slower. The changed settings and any other command now follow the answer, in their order and none lost. They also go out when the attempt ends without an answer. Mac and Windows send them at once, as before; they fetch the address themselves.

The 25 December review at `7587c929` read this against the eleven other reviews that depend on `cl_main_mp.c`, `cl_input.c`, `cl_parse_mp.c` or their browser files. The change decides only when a command leaves while a file request is open. It touches nothing in the installation of archives, the start, the server list, the controls or the match summaries. Voice packets go out on their own and only in a match, and a recording sends nothing. `tests/browser/file_request.c` runs the engine's packet code on both sides, for both editions, and gives the server's answers to the relay. In Brave on Windows 11 a new profile then joined the server that had refused it twice, and fetched three files with 260 MB from the web address.

A join ends with a message when the browser cannot store a server's file. "Not enough room" names the file and asks the player to free some space. "Could not save" covers a browser that makes no new file, and also suggests restarting it. The client leaves the server instead of asking it for its own transfer, which would end the same way, only slower. What was stored of a file that did not fit is removed. An interrupted download keeps its part, as before. A write that stores less than it was given counts as a full disk at once (`cl_parse_mp.c`, `web_download.c`). With 34 MB free and a 52 MB map, Chrome and Firefox on macOS showed the message within three seconds. With room again, the same browser downloaded the map and played it without a restart. A server without a web address sends the file itself; when that cannot be stored, the join ends with the older message about browser storage.

## Browser mod selection

The mod list keeps a terminating zero after each folder name and description. The browser uses the same base game title and mod records as the desktop clients. The December 15 review of the host and arena dependencies found changes only in the mod list writer, display and selection. Host chat, status replies and arena mode handling are unchanged. In Chrome, both editions launched a mod from the second row, hosted Beltot and transferred the required archive to a guest. CoD2x opens the list with Mods. Original 1.3 exposes it through `/openmenu mods_menu`.

## Browser arena game modes

The browser reads the retail arena field `gametype` used by the native port. In the retail Create Server menu, both browser editions showed a Deathmatch-only test map when Deathmatch was selected and hid it for the other four modes. Sixteen map filtering cases per edition covered retained selections, fallback to the first visible map and an empty list. A separate comparison exercised 480 combinations of visibility, game mode and current selection per edition on Mac arm64, Node and headless Chrome 156. The hosted list count and the game’s selection logic agreed for all five game modes.

The launcher now uses the same 15 English titles as the stock arena file. Both the title and map ID found the same server in Chrome for Original 1.3 on Beltot and CoD2x on El Alamein. The arena loader, map visibility, first visible selection, map count and title lookup still match the tested code. After the saved selection and game type limit fixes, both editions passed four registration cases each in Chrome.

The browser connection screen matches game type and map IDs against the same fields as the native menu. It draws the translated game type and the map title, keeping unknown IDs for custom content. In both editions the DX7 and DX9 Beltot loading screens showed “Team Deathmatch” and “Beltot, France”. The rest of each captured frame matched the earlier browser build pixel for pixel.

At `7f7682e5` (#862), the two dependencies changed since `88aa3711` handle Internet server rows, sorting, selection, joining and refresh timing. The arena loader, game type registration, map feeder and game type filter predicate are unchanged. The browser server list test passed all five game types and 8,640 filter combinations.

## Browser CoD2x map-change callbacks

The browser CoD2x server uses the same map-change callback declarations as native CoD2x. In keyless local matches, the two hosts agreed on the source, flags, player count, veto or allow result and number of game initializations for fast restart, map restart, map, map rotation and shutdown. A mod with no callback restarted normally. The stock browser builds omit the four declarations with either patch setting.

## Browser world vertex colors

The map stores vertex colors in BGRA order. The Mac GL and browser renderers upload those colors in RGBA order. A byte comparison on arm64 and both WebAssembly editions checked the 68-byte DX9 layout and the compact 32-byte DX7 layout with 0, 1 and 257 vertices. Both layouts preserved alpha, the other uploaded fields and the original map data.

WebGL keeps a copy of the static map vertices until the buffer is locked, replaced or released. It expands each color channel with the same floating-point division used for streamed draws. A WebGL readback test checked both formats in Chrome and Firefox, including a separate color array and a new map buffer at the same address. In Chrome, five Toujane views per renderer and edition matched the streamed path byte for byte.

The browser also uses the desktop map lighting fields and records all seven reset values on world load. A fast restart updates the server settings without loading the map again. Restoring the startup defaults there turned the sunlight green. The world lighting test checks the values passed to the renderer and the reset calls. In Chrome on Brecourt, the tree at the right edge of the frame kept its color after a restart vote in both editions with DX7 and DX9.

The static DXT upload declaration added to the host header has no effect on the world buffer calls. The vertex data, light settings and their upload functions are unchanged.

DX9 point lights read the same vertex color, tangent frame and texture coordinates as the directional pass. The browser now preserves the alpha-only write mask when clearing the destination before a light. The next pass uses the light's position, color, radius and attenuation texture, including fog and blended layers. The WebGL pixel check covers the clear, two opacity values and the edge of the light. On three Carentan views with a controlled light the change in RGB matched the Mac exactly on 99.37% to 99.999% of pixels per view, rounded. Smaller differences remain under #345. DX7 skips the pass on both platforms.

In 40 DX9 comparisons on Carentan and Toujane (#290), Chrome and Mac OpenGL showed the same baked brightness and highlight shape at normal size. Both editions used 800 × 600, one sample, gamma 1 and glow off. A separate Mac run without static models identified the affected pixels. Over those pixels the mean absolute RGB channel difference at full detail was 0.0195 of 255 in Original 1.3 and 0.0365 in CoD2x. Some edge pixels differed by up to 85. Reducing the specular texture detail by one level changed the measured static scenery by the same amount on both platforms to within one channel level.

The DX9 browser renderer applies the projected shadow mask to lightmaps and moving probes. The static model programs in the reference set do not sample it. On Toujane at 38,800 and 39,800 ms, the right-edge palm patch in Chrome with CoD2x at 800 × 600 now matches Mac OpenGL in all 275 pixels. Previously 204 pixels changed with shadows enabled. At 1920 × 1080 with two samples, the 45 × 20 patch starting at (1635, 794) stays unchanged at 38,800 ms in both editions, matching the archived Mac and Windows comparisons. Both ground regions still respond to shadows. The Windows images came from Wine with DXVK and have no independent frame time readback.

Moving shadows still differ slightly from Mac OpenGL (#289). In the 600 × 315 player region starting at (800, 540), the shadow centers differed by 0.49 to 0.75 pixels across seven views from 14,950 to 16,450 ms. The two masks overlapped by 96.07% to 97.32% of their union, counting pixels darkened by more than 16 levels in mean RGB. Total darkening in that region differed by at most 0.53%. At 16,700 ms both shadows fell below the threshold and a faint difference remained. Both were gone at 16,950 and 17,200 ms. Original 1.3 and CoD2x gave the same measurements in Chrome on macOS at 1920 × 1080 with two samples.

The review at `306a28da` covers two shorter ways through the same drawing. The usual vertex layouts, with positions and texture coordinates as floats and colors as four bytes, are copied in one loop that writes the same bytes as the general conversion. Any other layout still takes the general one. A batch of the world, which lies on the card, no longer has all its indices read first. The draw call says how many vertices it may name. That number applies to one draw only, and a draw that does not fit inside the world takes the old way. WebGL checks each index itself. The world vertex test draws with and without the number.

## Browser DX9 model detail

On Breakout at 39,750 ms, the directional model detail pass left the entire third-person image unchanged in Original 1.3 (#468). In the 7 × 6 region starting at (1138, 398), the mean absolute channel difference from the Windows DX9 capture under Wine with DXVK was 0.83 of 255. The maximum was 3 with or without model detail. In the full 1920 × 1080 image the mean was 0.097. An earlier draw trace showed no model detail lookup there. The last smoke layer covered all 42 pixels. The same test changed 95,118 pixels across the overview, road and first-person images, bringing each closer to Windows.

On Toujane the detail pass improved all five views against the Windows reference (#467). At 39,800 ms the third-person mean fell from 0.41016 to 0.40945. The sandbag material uses the burlap texture at 32 × 32 scale. Across the 262 affected sandbag pixels the mean fell from 3.08 to 1.81 with detail enabled. Comparing the earlier browser draw before the mist layer with the finished Windows image gives 22.90 instead. The saved Windows image does not show its intermediate layers. At the lower weapon edge (1032, 1055), a channel still differs by 138 levels. Toggling detail changes that pixel by just one level.

Flags are drawn whole and take the sun on both sides, because the opacity stored in a flag is the distance from its pole. The screen of a concussion fades with its own opacity and loses a quarter of its color. Heat haze is left out, since the browser has no program for it.

## Browser static 2D textures

The browser loads each compressed 2D mip level directly from its image file. It checks the block count against the file length and restores the previous texture binding after upload. The previous browser path first filled a second buffer with zeroes, then replaced each level through a lock. A file supplies the complete level before the texture can be drawn. The browser can release those bytes with the file. Dynamic textures, cube maps and volume slices keep their own storage.

The browser sets the last available mip level just as the native GL renderer does. It removes deleted names from its material bindings so a later image cannot inherit a cached binding. A synthetic chain checks DXT1, DXT3 and DXT5 on WebGL with S3TC and with software decoding. The two paths produced the same colors on all 48 sampled levels in Chrome, including single levels and reduced chains.

In Chrome for Testing 156 on an Apple silicon Mac, the two editions each loaded 7,345 compressed levels through spawn on Beltot. The old and new texture payload checksums agreed at six points from the main menu through disconnect. On the Carentan replay, five frames per edition and renderer matched the saved browser frames byte for byte at 1920 × 1080 in DX7 and DX9.

The file loader shares the desktop header length check, BGR channel order and generated image calculations for the light grid, sun, water and specular maps. The earlier native and WebAssembly comparison matched 24 generated faces byte for byte. The browser also accounts for the depth of each volume mip and checks all slices before upload. The volume fixture checks two slices and a smaller level in nine formats.

For wavelet images the browser now shares the native staging size at every mip level, six zero bytes of lookahead and cube detection after texture setup. The loader test compares small one-channel and two-channel mip levels and six distinct cube faces. The native and wasm32 decoders also agreed on the upload checksums for 244 levels in 25 stock images. The point-light programs leave compressed texture upload, mip bounds and vertex color conversion unchanged.

At `306a28da` the drawing layer changes the texture unit only when something happens on it. Each upload in the texture files follows a bind, and the bind goes to the right unit first. The upload functions of the layer do the same. Formats, sizes and mip levels are unchanged.

## Browser pixel centers and R32F texture mapping

The browser uses the Mac GL half-texel offset for screen sampling and projection. The wasm32 pixel-center check verifies sample positions and depth at 640×480, 1280×720 and 1920×1080. The viewport check verifies the shader bounds, scale and vertical origin for full-screen, clipped and one-pixel viewports. On a 1280×720 target the previous code divided the horizontal bound by 2048 and returned 0.624756. Using the allocated width gives 0.999609. Single-channel 32-bit floating-point surfaces use R32F with RED/FLOAT uploads. Chrome, Edge, Firefox and Safari preserved 17.25 in a framebuffer readback on the Mac.

## Browser frame pacing

The browser pumps input and network events on every animation callback. A capped frame uses the display timestamp to choose the refresh nearest its deadline. The hidden-tab host clock and browsers without worker animation frames use the monotonic timer. With `com_maxfps` at 0, the browser's default, the game follows the display and draws one frame per refresh; only a cap above the display's rate, with `r_swapInterval` 0, runs on a timer. In a match on the screen a new frame waits while the graphics chip still has two unfinished ones, whoever sets the pace, so that a slow chip doesn't show the player's input several frames late. Input and packets are read meanwhile, and a waiting frame keeps its place on the cap's clock. The menu, loading, recordings and hidden tabs don't have this limit. In eight stock and CoD2x Chrome runs at 30 FPS on a 60 Hz display, each of 432 measured frame intervals spanned two refreshes. The uncapped stock run rendered every refresh, and the 24 FPS run alternated two and three refreshes. Both editions answered UDP status queries while hidden and resumed the retail console on returning to the foreground.

The game reads a clock that only goes forward (`MacWin32.c`). A change of the computer's time during a match no longer moves the game's time.

## Browser packets to a server on the local network

The game sends a server on the local network one packet for every frame and leaves `cl_maxpackets` out. In a browser those packets pass the relay, which takes 400 a second from each player and drops the rest until the second is over. With 600 frames a second the server heard nothing for up to 450 ms, again and again. The browser build now leaves 4 ms between two such packets, so at most 250 go out in a second, and no move is lost: the next packet carries all since the last. A server in the same page has no relay and still gets one for every frame. Servers on the Internet follow `cl_maxpackets` as before. `tests/browser/local_packets.c` counts the packets of the engine's own code at 30 to 1,000 frames a second.

## Browser GPU and memory detection for recommended settings

The retail table reads the WebGL renderer description before creating the game window. On the same Mac, Chrome and Edge identified the Apple M6, Firefox returned a generalized Apple M1 description and Safari returned “Apple GPU.” A controlled GeForce FX 5900 description selected the retail DX7, 800×600, four-sample row in both browser editions. A masked renderer selected the wildcard row. A worker check in all four browsers verified bounded output, the unknown-GPU fallback, and the engine’s existing SIMD capability return value.

The browser supplies the device memory estimate in MiB to the retail configuration table. When the browser omits the estimate, the game uses the larger of 512 MiB and the current WebAssembly heap. The 512 MiB value selects the retail recommendation row for a desktop browser. This fallback excludes any claim about installed RAM. The original 256 MiB startup heap caused Firefox to reduce all three automatic DX9 texture settings to low on a machine that ran both editions at full detail. A browser-provided estimate still takes precedence, including one below 512 MiB. The graphics memory budget is separate. In the full Chrome game, a retail reset selected the 512 MB row and 44 kHz audio in stock and CoD2x, matching native audio on the same machine.

Whatever row the table gives a card, the browser then sets the eight values of the table's best picture: glow, heat distortion, soft smoke and shadows on, four dynamic lights, sorted effects, the renderer chosen by the game and no separate depth pass for models. The table is from 2005 and gives nearly every card of today its last row, with those four off. The desktop launchers set the same eight at a first start. This holds for a new profile made in the game's menu and for Yes to the question about changed hardware too. A saved profile keeps what it says, and an imported loadout or a launch option comes after it.

Stock initializes recommended settings on first launch and preserves custom settings when upgrading an existing browser profile. With an outdated checksum or changed hardware, accepting the Chrome confirmation selected 640×480 and declining preserved 1024×768. CoD2x records hardware at startup and preserves the profile's existing checksum and graphics preferences.

The 25 December review at `4bfefaea` found one changed dependency, `common.c`. Only its error path has a new browser part. The detection and the question about recommended settings are unchanged.

## Browser automatic texture detail

The browser shares the native port's Windows 1.3 texture tiers. At a 256 MB texture budget the DX7 renderer selected full detail for all three maps. DX9 selected full detail for color and normal maps and one mip level lower for specular maps. With each edition and renderer, the automatic and corresponding manual settings produced byte-identical 800×600 Farmhouse captures. The Mac reported a 1024 MB texture budget on the same machine. In each edition, switching only the DX9 specular maps to full detail changed 5,473 pixels in the same 800×600 frame. Issue #762 tracks the browser budget.

## Browser games on a phone

In both editions, a tab with touch controls fits the picture inside the
visible viewport, including when the keyboard pans it. The margins are
black. Turning the phone or changing the browser bars also changes the
native render size between frames. The old canvas could extend 55 CSS
pixels past each edge of a 330-pixel-tall tab.

The [size selection](../../src/web/seams/r_init/01.inc) uses the tab even
before a phone grants full screen. The screen may still report portrait
dimensions. A desktop keeps the previous full screen estimate and both
viewport lengths. Explicit resolutions and render scale still work as
before. The [display tests](../../tests/browser/display_size.mjs) cover
the pending request and [the page tests](../../tests/browser/fullscreen.mjs)
cover the turn, keyboard and cleanup. The upright defaults separate the
touch buttons without moving a player's saved edits. The console key,
chat and menu input paths are unchanged.

## Browser display modes and archived graphics settings

Fresh browser profiles start windowed at native resolution with manual texture quality enabled. Stock and CoD2x saved all five preset-managed settings, four texture settings, resolution and window mode across separate Chrome processes. Both rendered at the selected 1024×768 after restart. A separate dimension-selection test covered all eighteen fixed modes and native device-pixel sizing. In-game soft-particle rendering remains tracked in #614.

While the browser holds the mouse, a single jump of at least 384 pixels and more than eight times every movement in the last 100 ms is held back after at least three samples. Another movement of at least 64 pixels within 40 ms sends both in order. A pause or a new capture starts fresh. This rejects an isolated jump like the one injected into a Chromium capture for issue 890. A single genuine movement with the same pattern is indistinguishable.

When the page receives Escape, the browser shell passes the first press to the game and filters auto-repeat. With Keyboard Lock granted in Chrome, a short press and a press with ten injected repeats each opened the pause menu once in both editions. Firefox consumed Escape and left fullscreen. Losing pointer lock opened the pause menu once, and the game restored windowed mode in the saved profile. These tests used automated keyboard input. The browser's physical hold-to-exit gesture still needs a separate check.

The 25 December review at `af540807` covers full screen by the first click or key. With `r_fullscreen` 1 the first click or key in the game asks the browser for full screen, and after Escape has left it the next one does. The page's own buttons and panels, Escape, the F keys and shortcuts do not count. What the same press does to the mouse goes first, because full screen uses up the browser's gesture. The button is there only once the browser has refused. Leaving no longer sets `r_fullscreen` to 0, so a 0 that a video restart brings is the player's own and ends it. The two functions that set it from the page are gone from `r_init`'s browser part. The page's own code did all this in a headless Chromium on a small page. In a CoD2x match in Brave on Windows 11, at `7a4bb5f6`, the first click filled the screen, and after leaving it the next click brought it back, without the button. The settings themselves (`r_dvars.c`) are unchanged.

Some browsers tell a page a made-up size for the screen until full screen is on. The browser's picture then takes the real size without `vid_restart`, which the game refuses while it runs a server: between two frames the page's request (`src/web/fit_display.c`) makes the window, the scene and the renderer's own targets again (`r_init`'s browser part) and writes the size where `CL_InitRenderer`, `UI_Init` and `CG_Init` had copied it. Nothing that was loaded is loaded again. In Brave on macOS the menu and a match looked the same after it as after a `vid_restart` at the same size, with Direct3D 9 and with DirectX 7, and a match hosted in the tab filled the screen while its guest played on. Mac and Windows get the size from the system and keep the original way.

The 25 December review at `488525c3` covers this, the first picture of Original 1.3 and the leftovers of the 0.6.0 pages. The reviews that depend on the page, `common.c`, `r_init.c` or `CDirect3DDevice.c` and their browser files were read against it. The page no longer sends `vid_restart` by itself and asks for the new size instead; the start arguments and their order are as before. `r_init`'s scene and aspect ratio are made by the same lines as before, now from two places. Mouse, keys and the way a frame is handed out are unchanged.

The 26 December review at `8c4b6038` covers the models that stay on the graphics card and the later start of a picture. The reviews that depend on `CDirect3DVertexBuffer.c`, `CDirect3DDevice.c`, `webgl2_compat.c`, the frame clock or their browser files were read against it. A lock of the cache of placed models marks the written part instead of forgetting a buffer; every other lock does what it did. DX7 hands the colors of these models over in place, blue first, and the page's layer reads them so. The start of a picture moves only in a match on the screen, while an earlier one is still being drawn.

The second 26 December review, at `506d70dc`, covers the words for a mod with too many menus. The browser version says them too; the limit is the same. The other changes since then (reads that count as a sign of life for the freeze watch, the end of a join on a full disk, the log line of a fatal error) are compiled only into the native programs. In `cod2_platform.h`, `cl_parse_mp.c`, `common.c` and `mac_main.c` a browser build sees nothing new, so the reviews that depend on them stand.

The 25 December review at `4bfefaea` found one changed dependency, the page. Its changes concern a page that is left and a hosted server that ends with an error. The display modes and settings are unchanged.

## Browser DX9 float-depth program image

The browser reserves program image 12 for the full-size DX9 float-depth target. The image list uses the expanded table length. A wasm32 allocation check in each edition registered distinct raw and float-depth images under their expected names. The scene depth shader reproduces the retail far clear, interpolated D3D clip-space depth and alpha-tested coverage, including scrolling textures. R32F readbacks passed on Chrome, Edge, Firefox and Safari on the Mac. Both browser editions rendered the Farmhouse depth prepass into an 800×600 float target and bound that depth texture for feathered smoke draws. Issue #614 tracks the remaining visual comparison.

## Browser decal depth and surface slope

The browser uses both WebGL 2 polygon offset terms. The default one-step decal uses a slope factor of −1 and a constant offset of −256. The projection conversion maps Direct3D clip depth to the full OpenGL range. A bias of −1/65536 therefore spans 256 steps in 24-bit window depth. The slope term already measures window depth.

On Carentan at 800×600, two flat surfaces differ by 210.66 depth steps at (500,253). Six retail Windows 1.3 DX9 runs at snapshot 755 put the visibility threshold between bias −0.80 and −0.85, consistent with 210.66 / 256. At the default −1, the decal covers all 210 samples of the window patch. Halving the constant hides it. Native Mac OpenGL still applies the half factor (#1097).

In Chrome 156 on macOS, both editions retained all 24 pixels of the Farmhouse row 305 fix at 13,650 ms. Against the preceding browser build, six pixel samples changed by more than 32 levels across nine ordinary DX9 views. The corresponding nine debug and off views had 725 such changes. A physical Windows retail comparison of those Farmhouse frames remains open. The reference client exited before its first screenshot.

### Earlier slope comparison at half bias

The following measurements describe the earlier change from (0, −256) to (−1, −128). They predate the full-range correction.

In nine 800×600 DX9 Farmhouse captures per edition (#746), Chrome on macOS and Mac OpenGL showed the same four debug views and the disabled control at matching scene times. Enabling slope support reduced the number of pixels differing by more than 32 levels in any channel from 2,843 to 130 per edition. The 24-pixel discrepancy on row 305 at 13,650 ms disappeared. Remaining differences above that threshold formed groups of at most two adjacent pixels. Individual channels at edges can still differ by 255 levels. Mean absolute RGB error stayed below 0.014 levels in each full frame.

For ordinary movement with the default bob limit of 1.25, the same nine scene times in Original 1.3 and CoD2x gave the following results per edition. The reference was Mac OpenGL and the browser was Chrome 156 on macOS. Each scene crop measures 700×250. The last column counts pixels across all nine crops where a channel differs by at least 8 levels.

| Renderer | Mean absolute RGB error in full frames (0–255) | Mean in scene crops | Pixels before → after |
| --- | ---: | ---: | ---: |
| DX7 (#745) | 0.04333 | 0.02302 | 292 → 87 |
| DX9 (#693) | 0.00844 | 0.00141 | 166 → 52 |

At that threshold the largest connected group in a crop contains three pixels. No patch was visible at normal size in the reviewed frames. Foliage edges can still differ by up to 57 levels. At (280, 295) in frame 20, DX7 shows the brighter leaf in Chrome and DX9 shows it on Mac. The two triangles tie in the isolated draw on both systems, so the last triangle wins there. The final native draw order in the game remains unconfirmed. Reordering the entire batch corrected one edge while introducing a difference elsewhere, so the browser retains the game’s ordering.

## Browser weapon attachments

The browser barrel table now points at the four script strings assigned on map load. The old table contained zeroes. The attachment transform also puts the axes before the translation when passing a pose to the matrix routines. A rotated pose at (10, 20, 30) with a bone at local (2, 3, 4) now gives world (7, 22, 34). The same transform already ran on Mac and Windows.

In the 800×600 Farmhouse MG42 replay, Chrome 156 on macOS and native Mac OpenGL processed ten firing events in Original 1.3 and nine in CoD2x. In both DX7 and DX9 the flash and trailing smoke reappeared. Mean absolute RGB error at frame 100 fell from 9.65–11.50 to 0.012–0.035 levels out of 255 across the four comparisons. The flash center was still faint at frame 70.

At `01908499` the browser uses the preceding position to draw a moving streak, converts its endpoint to world coordinates once and reads the material’s columns across the texture. The MG42 uses four images in a single row. The former line renderer sampled a horizontal slice of all four images at once.

At frame 70 the mean absolute RGB error in the flash region (334–465, 517–599) fell from 3.59–8.04 to 0.0017–0.075 levels out of 255. No visible streaks remained in the four paired views. The browser and Mac agreed on every pixel above red 155 and green 45 except (380, 587) in CoD2x DX7, where the browser measured (155, 110, 67) and Mac (156, 110, 68). The largest DX9 difference in this region was nine levels at (339, 596), outside the pixels changed by the fix. The other eight sampled frames per combination were unchanged from the preceding browser build.

## Browser grenade debris

At `8cac2156` the browser uses the same axis order as the desktop clients for debris emitted around a cylinder. The reversed cross product sent dirt into the ground. The wasm32 regression case now measures +400 units per second vertically where it previously measured −400.

In the Farmhouse replay, a fixed third-person view at 345 degrees and range 300 shows the fireball, dirt and smoke against the tank. Chrome Headless Shell 156 on macOS with ANGLE Metal and native Mac OpenGL used 800×600, with depth feathering and distortion both enabled for DX9. At frame 185 in Original 1.3, mean absolute RGB error fell from 3.84772 to 0.05528 in DX7 and from 3.67521 to 0.01520 in DX9. No patch was visible in the fireball or smoke at normal size.

Across eleven frame pairs per configuration, the highest full-frame means out of 255 were 0.05977 and 0.01804 for Original DX7 and DX9, and 0.13703 and 0.10338 for CoD2x DX7 and DX9. The 500×520 region starting at (300, 0) peaked at 0.06782. Small DX7 differences remain near the lower tank edge. The largest CoD2x differences occur around the compass even before detonation, up to 101 levels in one channel. Excluding the lower-left 150×148 pixels, the largest mean was 0.06257. The comparison for #291 covers the effects. The cause of the compass difference is unresolved.

## Browser DX9 sleeve threads

The translucent threads on the first-person uniform retain a small edge difference (#689). In the controlled Farmhouse replay at 10,000 ms, Chrome 156 on macOS and Mac OpenGL differed by more than one level at five of the 185 high-contrast thread pixels in both Original 1.3 and CoD2x. The maximum difference in a channel was 13 out of 255. Mean absolute RGB error was 0.1622 on those 185 pixels, 0.0054 over the 98×92 sleeve region, and 0.0073 over the full 800×600 image. No patch was visible at normal size.

At (404, 452), overlapping triangles cover the same pixel. Replaying the captured browser geometry one triangle at a time in Mac OpenGL and WebGL gave matching texture coordinates, derivatives and mip choices for the six samples at the five positions. This isolated check did not reproduce the difference in the complete draw. The earlier full-game texture controls showed mip choices differing in both directions. The original filter and texture levels are retained.

## Browser DX7 smoke intensity

In the Farmhouse replay at 800×600 with 128-unit fog, glow on and the crosshair off, the Original and CoD2x frames agreed with each other. Against native Mac, Chrome 156 on macOS averaged 0.02051 levels of absolute RGB error out of 255 with smoke and 0.02020 without. No patch stood out at normal size. Both had the same smoke bounds and peak change of 162. Of 98,432 affected pixels, 690 differed in smoke contribution by one level and two by two levels.

At a threshold of 12 levels, six pixels counted only on Mac and one only in Chrome (#688). Four crossed because the clear background differed by one red level. Three had the same background and differed by one blue level after smoke. Replaying Chrome’s two layers on the same backgrounds in native OpenGL reproduced Chrome’s RGB values at all nine sampled positions with dithering on and off. The remaining small differences in the original frames do not justify adjusting blend strength.

## Browser rotation around an axis

The browser uses the Mac perpendicular basis, angle conversion and component summation in `RotatePointAroundVector`. The previous basis reversed the direction of rotation. Of 240 rotated points, 134 differed from the Mac by more than 0.000003 units in each browser edition. The corrected stock and CoD2x results each matched within 0.000001 units. In the Farmhouse grenade-smoke replay the previously mirrored cylinder positions matched the Mac within 0.001 units across all fully captured samples.

## Browser visibility-plane caches

A plane marked `0xff` still needs testing. The browser now uses the Mac comparison in the frustum, occluder and bounding-box traversal paths and skips a plane accepted at a smaller ancestor level. The previous comparison admitted an outside box at the root and submitted a hedge over the Farmhouse sky in dense fog. Both WebAssembly editions pass the native plane-cache and traversal fixture. In a 240×60 region of that sky opening, the root-mean-square RGB difference from the matching Mac capture fell from 105.66 to 0.023 levels in both editions with glow enabled on both clients.

## Browser DX9 outdoor height map

The browser uses the Mac map dimensions of 512×512 and encodes the height from a downward collision trace. The wasm32 fixture checks every texel in both editions, including hits at fractions 0, 0.25, 0.5 and 1, which give height bytes 255, 191, 127 and 0. It also checks the matrix that maps world coordinates into the height texture.

## Browser CoD2x film controls

The browser CoD2x renderer applies the shared film settings before the HUD. The program and its scene copy use WebGL 2. Carentan replay comparisons cover both renderer modes with film off, grayscale, channel tint and sky-only grading. A same-size RGB8 to RGBA8 switch in the multisample pass originally retained the old RGB8 copy, producing a stale frame. The regression test changes the scene format twice and reads back both the graded color and the original destination alpha. Chrome, Edge, Firefox and Safari passed all three 4× MSAA cases. Each browser also preserved the graded color and alpha after switching from a float depth texture back to the multisampled scene.

At `306a28da` the drawing layer leaves a vertex layout bound after its draw. The film's full-screen pass reads no vertex arrays, and it restores the texture unit and texture it found. With contrast, saturation and sky saturation changed, a build of `306a28da` and one of its base gave the same picture in every pixel at one moment of a recorded match in Chrome.

## Browser CoD2x profile and archive selection

CoD2x reads and saves the active multiplayer profile in main when a mod is active. The browser uses the native tokenizer for server archive names. During a demo, listing the movie directory preserves its name so the filesystem can find the player's movie packs. Loose demo files still resolve under main. The arm64 and wasm32 policy tests cover the active and inactive profile, quoted archive names, version-dependent stock files and server-list clearing. The full browser client read a config contained only in a movie archive during playback. The same console command reported the file missing before playback and after disconnect. This archive check also passed with native CoD2x playback settings enabled in Chrome. Natural demo completion restored the prior developer value, and an ordinary listen match restored its own cheat restrictions. Movie archive visibility in the immediate nextdemo callback is tracked separately in #695.

The 25 December review at `4bfefaea` found one changed dependency, the browser part of `FS_AddGameDirectory`. A page that starts its own server leaves the player's downloads out from the first look at the folder, not only once the server runs. Which profile and which of zPAM's archives are chosen is unchanged.

## Browser DX7 light-grid lookup and directional lighting

The browser reads the native unsigned grid keys and uses the preceding grid point when a lookup falls between entries. The light fitter uses the typed ambient material flag, reserves space for the sun light and derives the other lights from eight native basis directions. The original Wasm projection failed a grid sample between two points. The later projection with an empty direction table returned no diffuse component for a directional sample. An arm64 and wasm32 fixture checked exact points, samples before, between and after them, the ambient-only material, a one-light budget and all eight directional samples. Both browser editions produced the native direction and intensity values. In the 800×600 stock Farmhouse replay, the rifle and crate crops improved from 4.798 and 5.186 to 0.153 and 0.118 mean absolute RGB error against Mac. In the 1920×1080 Toujane replay, both editions improved the early Webley cylinder from 4.563 to 0.396.

The review of `r_shadowcookie.c` belongs here because it uses the same light directions. The browser compiles the player shadows of the Mac build: which players cast one, how it fades with distance and how it is blurred.

## Browser grass lighting in Carentan

The DX9 renderer keeps both lighting contributions on cached grass models. In the Carentan street replay at 19,750 ms, the old browser image was visibly darker than the Windows reference between the truck and the shed. In the 230 × 150 region starting at (810, 640), the mean absolute RGB channel error fell from 13.35 to 0.22 on a 0–255 scale. Chrome on macOS produced the same pixels in this region for Original 1.3 and CoD2x at 1920 × 1080 with one sample per pixel. The corresponding DX7 error against Windows was 0.32.

Keep the native alpha test for standing grass. In the Original DX9 replay, 223 of the 34,500 pixels differed from Windows by more than eight levels in at least one channel. Moving the cutoff from 128 to 127.5 or 128.5 increased that count to 250 or 240 respectively. Both changes also increased the difference from the Mac image. The cause of the remaining pixel differences is unresolved.

## Browser offhand HUD opacity

The grenade name, icon and count use the alpha returned by the HUD fade function. The earlier Wasm draws initialized only the RGB components. In an 800×600 CoD2x Farmhouse replay, the grenade HUD crop's mean absolute RGB error against the Mac capture fell from 4.233 to 0.799 on a 0–255 scale. Both editions completed the replay in Chrome. The offhand dvar declaration retains the reviewed unsigned-short flags parameter.

## Browser console toggle and menu keyboard input

The review at `67ef65331` also covers the input file as it stood at
`4e9a3b95d`. Its three browser changes handle legacy names, SDL text and
phone keyboard input. All three require `COD2_CODX_147`. With it off,
the input code matches that base for both editions and both patch settings.

The 1 January review at `254ceef93` covers the optional CoD2x 1.4.7 client. It adds UTF-8 input from SDL and the phone keyboard, menu selection for recordings, binds and profiles, a check of the private menu archives, and a link back to the launcher. The link carries only the tab name. The new spectator controls also depend on this switch. With it off, both browser editions retain the input, spectator and host code reviewed earlier. The release gate's projections matched for both patch settings across the changed sources and their C dependencies. The release HTML, JavaScript and Wasm matched main byte for byte in the merge comparison.

The typed page entry owns pointer capture, full screen and recording controls. They still run on the original input event. A late full screen grant after Quit can end while the browser is already leaving the page. A refusal to exit at that point no longer leaves an unhandled error. The page also tolerates a blocked background timer and shows a notice if sharing a match fails.

On a private loopback server, both editions downloaded ten archives, disconnected, rejoined, received a kick, played a new recording and returned to Home. The browser tests exercise the shipped listeners, including raw mouse fallback, the keyboard and touch, and verify that the final disconnect packets use the existing route.


The browser reads the physical Shift key when handling backtick. Shift with an open console toggles expanded output and keeps the prompt active. Stock and CoD2x each passed all eight combinations of Shift, a backtick binding and an open or closed console. In both renderer modes the retail output window and its scrollbar appeared and disappeared on successive Shift–backtick presses. The release compiler also selects the retail keyboard handler for menu input in both editions. After a failed runtime request and a restart in Chrome, both editions accepted commands in the expanded and compact consoles and restored the original menu binding after an edit.

The browser uses the Mac wheel policy. Each SDL wheel event with vertical motion sends one key press and release, regardless of magnitude. In Chrome, both editions accepted fractional and large wheel movements in the controls menu and during play. Horizontal and zero-motion events triggered no action.

For languages with a single-byte encoding, the browser converts typed and pasted characters to the code page for the selected language. Both editions matched the Mac encoder for 1,068 character and language combinations across Windows-1252, 1250, 1251 and 874. In Chrome, the English profile and the local server retained all ten letters of `ZoéÅØÑŒŠžŸ`. The chat message kept the same letters. The sender label follows the game's existing ASCII filter. The paste check used a synthetic event. Double-byte language packs still need separate verification.

The 14 December review at `afb878d8` checked the three changed guards in `cl_keys_mp.c`. Both browser editions now select the same twenty extended key labels and French number row as the Mac with either patch setting. The Mac selections are unchanged. Blur, Escape and paste now enter the SDL queue before the game thread processes them. The input test and all seven browser includes match the version that passed the typed and pasted character, wheel, blur and Escape checks in both editions. The Chrome multiplayer test also retained keyboard focus and pointer capture while switching spectator targets and returning to free movement.

The 15 December review at `39cb4688` covers the page change for #922. The console key now uses the same brief capture window as a keyboard menu selection. The game must request mouse look again while the canvas still has focus and the pointer is over it. In Chrome 156 on macOS, both editions stayed unlocked for five seconds before the change. The next click also switched the player being followed. After the change, closing the console restored mouse look without a click and kept the same player selected. Closing it over Options left the pointer free. Both input translation units compiled for all four browser configurations. The other dependencies and the keyboard handler match the prior review.

The 15 December startup check at `2de805f5` adds a marker for threaded builds and tests shared memory availability before graphics initialization. The six added lines in the page leave input handling unchanged. The keyboard handler and all other dependencies still match `39cb4688`. The console mouse-look test passed, and both editions reached the folder picker after isolation was restored and the page reloaded.

The 15 December review at `dce45a4f` covers the download panel handoff in #936 and #937. Only the page’s connection callback changed among the keyboard dependencies. A direct join gives the canvas focus during the transfer and restores loading feedback when it ends. In Chrome 156, both editions accepted movement and console reconnect after HTTP and in-game downloads. The key handlers, labels and bindings are unchanged.

The 15 December review at `2de4b4b4` covers launch recovery in #940. The page recognizes Chrome's storage error and consumes the launch request just before entering the engine. The input handlers and all other keyboard dependencies are unchanged. In Chrome 156, both editions accepted movement and showed the scoreboard after an interrupted Join and Reload.

The 15 December check at `9d6281cd` covers #961. The page’s connection callback now clears a web error when file data arrives over the game connection. The keyboard handlers are unchanged. In Chrome, both editions accepted the console Quit command after a server transfer, returned to the launcher, joined again with the installed file and accepted Quit a second time.

The 25 December review at `af540807` covers full screen by the first click or key, and the raw mouse. The page listens for the whole press of the main button on the picture and for keys that reach it; both go to the game as before, and the request for full screen comes after them. An unlocked mouse during that request is not taken for Escape. Escape ends a request that still waits. When the raw mouse setting changes during capture, the page asks the browser again for the same capture; if the browser refuses, the old one stays. The console key, the keyboard and both input sources are unchanged.

The 25 December review at `4bfefaea` found one changed dependency, the page. Its changes concern a page that is left and a hosted server that ends with an error. The console key and the keyboard are unchanged.

## Browser console viewport height

The browser shares the native viewport-height getter used for console sizing. Setting an actual viewport and reading it back on arm64 and wasm32 produced the same console scales in both editions, including 1 at 1080 lines, 4/3 at 1440 and 2 at 2160. A 1080-line viewport inside a 2160-line display still yielded 1. The browser follows the retail single-precision operation order for screen placement, including the reciprocal multiply used by Windows 1.3 to scale the height. All ten placement values matched the Mac across 384 viewport and alignment cases. At 800×600 the timer matched all 211 bright pixels in both editions and renderers.

## Browser multiplayer movement and weapon state

The browser uses the native movement and weapon timers. Movement updates the movement and animation clocks, and the weapon step owns the firing cooldown and delayed actions. In each edition, 8,832 timer cases on arm64 and wasm32 checked 23 weapon states across the expiry boundary, including semiautomatic trigger holds and release. Earlier keyless matches also verified semiautomatic fire and reload.

Browser movement uses the native stride cycle and surface event rules. Each wasm32 edition passed 98,304 combinations of stance, speed, frame duration and starting cycle, and emitted three footsteps over 333 movement steps at 3 ms. In real Farmhouse replays the stock browser and Mac reported matching asphalt and grass footsteps, and CoD2x reported matching dirt footsteps. Previously, a browser host recorded a zero stride cycle even at 189.5 units per second.

Weapon changes use the native selection and completion rules, including the mantle predicate's return type. In each edition, 29,440 direct state transitions on arm64 and wasm32 produced the same selected weapon, state, timers, animation, spread, event and animation callbacks. The comparison covers mantle suppression, ordinary and alternate weapon requests, active action timers, unchanged weapons and unavailable slots.

Sliding along walls, climbing steps and the prone check use the same code as the Mac build in `bg_slidemove.c`. That covers the number of planes a player can slide along, the speed kept after a step, the size of the step shown by the camera, and landing on another player.

## Browser server brush and entity collision

Both browser editions use the native map brush partitions, capsule contact calculations and sight hit identifiers. Across all 15 retail multiplayer maps, each edition matched its native build on 1.8 million complete collision results. The comparison covered point and capsule sweeps, point and capsule sight, point contents and stationary contacts. In a Farmhouse listen match the player stayed on the rotating brush at all 18 sampled positions and settled at the native height after leaving it. The sector tests also checked the child split axis and propagation of positive and negative entity sight identifiers.

On Farmhouse the deathmatch upper floor is inline brush model 13. Browser physics and bullet traces originally missed it and hit the basement at Z −127.875. Both browser editions now register the inline model in the entity state, retain dynamic boxes in the collision sectors and use one-based sector links. Their bounds checks use opposite signs for the two planes of each axis. Both hit the same floor as the Mac at Z 262.125. The collision checks cover 2,007 box traces per edition and sector insertion, query and unlink for player zero and the highest entity index.

## Browser multiplayer use selection

The browser reads the usable content bit, sorts the full candidate list before removing ineligible items and applies the native team and player restrictions to use hints. Both editions passed the use-list fixture and nine team/user combinations. On the Farmhouse upper floor the use key mounted the MG42, the attack button fired it and the second use dismounted. The camera matched the native mounted position and yaw.

Since issue 1247 things at the same distance stand in the order of the original's own sort, in the browser as on Mac and Windows. The ranking of equal players in `g_main_mp.c` changed in the same way; the random seed, the shotgun spread and the chat replies that are reviewed beside that file don't read it, and the player's end-frame state shows the hint for the same thing the use key takes.

## Browser player end-frame state

The browser server updates damage eligibility independently of mounted activity. It copies the session viewmodel into player state, chooses dead movement from the attachment, clears the loop sound and takes the animation direction from the entity angles. Stock and CoD2x each passed all 12 player end-frame cases, including preservation of damage feedback and the event sequence. The live mounted test also verified that ordinary player frames preserve interaction with the MG42.

The host uses the native player event numbers for firing, melee, offhand use and binocular notifications. Rechambering produces no second shot. Landing damage scales with maximum health. Both editions passed the event, fall, and wrapped-queue cases. In a Farmhouse match, each host emitted one grenade and the same binocular enter and exit notifications as the Mac.

## Browser CoD2x shotgun spread

The browser host reads the registered game setting and uses the independent CoD2x random stream for the eight-impact pattern and its fallback. In fresh Farmhouse matches, changing the setting reproduced the corresponding eight native impact locations in each mode. A seven-impact test asset reproduced all seven native locations. Stock and CoD2x each passed 135 deterministic game-code cases covering dispatch, endpoints, damage and stream selection.

## Browser server item movement and attachment points

After an entity runs its think callback, the host checks whether a dropped item or corpse still exists before settling it. The corpse landing transform uses all three rotation components. Tagged weapon drops inherit their owner's angles and use the native random draw order for spin. Stock and CoD2x passed the live and freed entity cases and the deterministic drop checks on arm64 and Wasm.

The browser server includes the entity translation when converting a bone's point or matrix to world coordinates. Both calls returned the same expected position for a rotated bone on a translated entity. In Farmhouse the tagged M1 landed within 0.63 game units of the corresponding Mac observations, down from more than 43 units. Both editions also mounted and released the MG42 after the matrix change.

## Browser player and corpse animation

The browser advances each snapshot model before prediction and processes its animation notes once. The player and corpse render paths use the updated model. Snapshot resets use the eight initialized corpse slots and the native clone flag. Arm64 and Wasm checks cover the timing, held-weapon flag and corpse slot boundaries in both editions. Matched Farmhouse demo frames show the same character pose on Mac and Chrome.

When following a player, the browser checks the same snapshot flag as the desktop client (0x400000). The snapshot test also checks that 0x40 alone does not trigger the transition. Both editions read the player and viewer teams from the current client records. CoD2x 1.4.6.8 applies its icon scale and offset to the ordinary teammate sprites. On Farmhouse, Chrome and the Mac OpenGL client showed the icon for the followed player’s team and hid it when the server disabled teammate icons. The additional spectator labels require a later CoD2x revision.

Animations blend, loop and report their notes with the rules of the Mac build (`xanim.c`). The older browser rules could drop or repeat a note, and with it the sound of a step or a reload. A finished animation could keep its weight. A bone with more than 4,096 keys stood still.

## Browser graphics device and texture memory

Device creation records the requested framebuffer dimensions and creates the browser GL context before initializing the device. Both multiplayer editions started in DX9, switched through the retail console to DX7, and hosted a match from the menu on hardware and software WebGL. DX9 draws use the program identifier stored in the vertex shader.

The display adapter supplies video memory in bytes. Wasm checks in both editions verified the program identifier and the texture memory calculation with equal, constrained and unknown video memory. The equal-budget case returned 256 MiB. With 256 MiB of video memory and a 512 MiB device report, the renderer reserved 16 MiB and returned 240 MiB.

Textures reach WebGL through one upload function of the host layer. A texture can also take a copy of the back buffer, scaled to its own size (`CDirect3DSurface.c`).

`r_aaAlpha` smooths the edges of leaves, fences and wire when anti-aliasing is on. WebGL 2 cannot repeat the alpha test for each sample, so "supersample" is drawn as "dither". A material that subtracts, or takes the smaller or larger value, is drawn that way instead of black. The map loader joins at most two by two lightmaps, as on the Mac, to stay within the memory of the Original edition.

The review at `306a28da` covers the two declarations `webgl2_compat.h` gained, for binding a vertex layout and for the number of vertices a draw may name. The device gives that number right before each indexed draw: the first vertex plus the count of the same call. Creating the device and its textures did not change.

## Browser fixed drawing programs

The game has eight small drawing programs of its own for the sky, plain surfaces and lightmaps. The browser recognises each by its whole text in `D3DXShader.c` and draws it with a WebGL program of the same kind. Any other text is not taken for one of them. A shader's constant table is empty in the browser, because its WebGL programs carry their own constants.

The review at `306a28da` covers the later change of vertex layouts and texture units in the drawing layer. Choosing a program and its constants did not change. Preparing the programs still ends with no layout bound.

## Browser skinned vertices and sprite projection

Skinned model colors arrive in BGRA order. The browser converts them to the dynamic tessellation buffer's input format when it draws a model outside the vertex cache. In a Farmhouse replay, cached and uncached uniforms retain the same color in stock and CoD2x on DX7 and DX9. Both browser vertex cache slots receive 16-byte-aligned buffers, as required by the engine's lock routine. Alternating draws use both slots.

The third 26 December review, at `3d2c2b6d`, covers `rb_tess.c`: the conversion moved from the browser's own part into the function that the Mac and OpenGL builds now use as well. The browser draws the same colors as before.

The same tessellator uses the native camera calculation for minimum-size and fixed-height sprites. DX7 and DX9 checks at 16, 128 and 512 world units matched the expected projected radius within 0.002 units. The renderer skipped the sprite behind the camera.

A world sprite following a HUD batch restores the camera projection. The DX9 browser renderer also respects the plain unlit technique selected for player head icons. Applying scene fog to that technique dimmed the chat balloon with distance. World surfaces can still select the linear and exponential fog variants.

In controlled Farmhouse captures at 800×600, the Mac OpenGL client and Chrome 156 on macOS drew the chat balloon at the same bounds in both editions. Reversing the draw order of icons at 96 and 512 units left the icon regions unchanged. With scene fog enabled, all 103 pixels of the distant balloon matched on DX9. Near the camera, the largest remaining difference was one level per color channel.

## Browser renderer commands and sun settings

The browser registers the engine handlers for loading and saving sun settings, printing and flushing the static model cache, and reloading material textures. The old command slots were empty. Both editions passed the nine registration and removal checks and the eight native sun cases compiled for wasm32. On Farmhouse, both editions saved the same sun file as the Mac client. The cache reported 39.60% allocated in Chrome and 39.65% on Mac before the flush. Both reported zero afterward. Reloading an unknown material gave the same diagnostic apart from the final period, which the browser omits.

## Browser sun sprites and flares

The DX9 sprite uses a direction with W equal to zero. WebGL now preserves that component, so moving the camera does not translate the sun. The flare uses the view and projection pushed by the renderer, even after a CoD2x HUD pass. Three-component positions still use W equal to one.

In Chrome 156 on macOS and native Mac OpenGL, toggling sun drawing with the Farmhouse sun file missing left the central 360×220 sky region unchanged. At 800×600 the mean absolute RGB differences for those frames were 0.0014 out of 255 in DX7 and at most 0.0059 in DX9. Loading a test sun facing the camera produced the disc and flare in DX9. After correcting fog on the unlit pass, the full-frame mean differences were 0.0056 for Original and 0.0057 for CoD2x. The largest channel difference in the central sky region was one level. No visible patch remained at normal size. In DX7 the test sun left the image unchanged on both clients.

The missing materials `american` and `menuback_cw` drew the same default pattern in every 80×80 test rectangle. Both clients rejected the absent `beep` sample before playback. In separate wasm32 tests, local requests by name and by alias list passed the active snapshot's player number and origin to the sound system.

Walls, models and players cover the sun. WebGL only says whether anything of a drawing was visible, and only after the game has returned. The browser therefore asks about the sun in sixteen pieces, counts the visible ones and uses the answer in a later frame, without waiting. The Mac asks without waiting too. The sun test covers late answers.

The review at `306a28da` covers the later change of vertex layouts and texture units in the drawing layer. The questions about the sun's visibility and their late answers did not change.

## Browser mover collision masks

Browser hosts trace with the pushed entity's collision mask and apply the native corpse exclusion bit. Both editions passed the push, missile-owner, mask and jitter cases. In a Farmhouse listen match both kept the player grounded as a floor brush rotated two degrees, matching the native player yaw. The seven-unit horizontal displacement difference remains tracked in issue 771. During the same rotation test the stock release emitted 26 mover diagnostic lines before the logging change. Both releases now emit zero, and debug builds retain the trace.

## Browser JPEG capture and texture decoding

The browser renderer uses the linked jpeg-6 library's types for encoding and decoding. In both multiplayer editions, the retail screenshot command produced a decodable 800×600 JPEG within a mean RGB difference of 1.62 levels out of 255 of the same-frame TGA. The release codec objects also passed an RGB-to-RGBA round trip, a decoded-size limit and a bounded-output check.

## Browser multiplayer event dispatch

The browser selects a one-shot map effect from the registered table and passes both the forward and up directions to the scheduler. Dropping the up direction loses the rotation around the forward axis. In a keyless Farmhouse game, three colored effects shared one origin and forward direction. Reversing the two side directions swapped the cyan and magenta markers while the green marker stayed above them. In Original and CoD2x, on both DX7 and DX9, the centers of the marker masks in Chrome were within 0.05 pixels of the native Mac centers at 800×600.

The browser also uses the native event logic for sound selection, camera shake and obituary messages with the browser's own structure sizes. Both editions passed the ten Mac event cases on wasm32. These tests check dispatch and arguments. They do not compare the sound output or the entire rendered frame.

At the December 14 review, the event source still matched the previous review. The changes in the script dependency affect declarations, animation arguments, CoD2x method lookup and debug logging. The fourteen script routines checked for effects, timing, shell shock and sound were unchanged. Both wasm32 editions passed the ten event cases again.

In a local Beltot match, a Chrome 156 guest with extra logging received the same timing values from a Firefox 161 host and a native Mac dedicated server. Original and CoD2x both rounded a 562.5 ms camera shake to 562 ms and an 812.5 ms shell shock to 812 ms. The guest received the music start and a 312 ms stop fade. The ambience start and stop deadlines were 1062 ms and 562 ms after the respective script calls. Audible output requires a separate check.

## Browser moving platforms and looped effect dispatch

A recurring map effect uses the distance from the predicted player to the emitter. At the cutoff it stops emitting. A zero cutoff keeps it active. In a local Farmhouse match, the spectator camera sat eight units above the player. With a five-unit cutoff, raising the player eight units exchanged the visible markers. Moving onto a third emitter confirmed that its absence at exactly five units was due to distance. Original 1.3 and CoD2x gave the same visibility results on native Mac and Chrome in both DX7 and DX9. Across the 16 full frames, mean absolute error per color channel ranged from 1.0211 to 1.3125 out of 255. Every pair exceeded the target of less than one.

For moving platforms, the next state identifies the mover and the position difference is computed before adding the input position. The browser uses its own structure layout to find corpse records. The solid field identifies brush models for drawing and loop sound placement. The low byte of a packed light is red. Both wasm32 editions passed checks for mover transitions, rounding, corpse slots, sound origins and light channels.

The browser now uses the animation definitions' return and argument types, including the root index between the animation index and the goal weight. The message dependency selects the two-argument big-string writer. The moving platform and looped effect routines are unchanged since the prior review. In the same Beltot comparison, both hosts sent a 312 ms repeat for a 312.5 ms interval in both editions. The guest recorded six consecutive intervals of 312 ms per match. The existing dispatch, orientation, distance and host timing checks also passed in both wasm32 editions.

At `29c79e53` (#491), the only change among the dependencies since `35026119` is in `MSG_WriteDeltaUsercmdKey`. The client now includes changed buttons and slots even when the time delta fits in a byte. Entity processing, snapshot decoding and effect dispatch are unchanged. In a live Toujane match, both browser editions matched the Mac for all 303 samples of position, ground contact, active slot and count.

## Browser script compiler and script memory

The browser compiles and runs scripts with the code of the Mac build. Before, it had a shorter routine for linking functions, and two tables of comparison and arithmetic operators were in another order. A script path was read as a plain name. Every `.size` kept a reference to its text, so the text table filled up from map to map.

Script memory hands out free blocks in the Mac's order and never enters a block twice. A branch that joins more than 64 local variables ends the load with a message. Error messages have the same line breaks as on the Mac. The script tests cover messages, errors and memory in both editions.

## Browser player prediction

Browser prediction uses the native argument types for command view angles and trigger box traces. It initializes the movement flag before checking for acknowledged commands, corrects the mover from physics time to the previous frame time, and uses the native arithmetic for error decay and scoped view offset. Losing reticle zoom clears the offset latch. The arm64 and wasm32 prediction checks cover command and snapshot angles, platform motion, acknowledged commands, trigger traces and zoom reentry in both editions. Separate mover checks cover entry, exit and preservation of small player offsets on large map coordinates. Temporary player and solid box models retain their entity contents across both capsule argument values. Tests exercise matching and excluded masks. In live games both editions stopped against another player and moved forward after the path cleared.

On Farmhouse, the camera coordinates on both the Mac client and Chrome truncated to -2507 and -2506 during a single stop against another player (issue 779). Both editions used a local listen server at 20 Hz and a 30 fps limit. The comparison used normal timing and a separate run with fixedtime set to 33. At each movement command time during contact, the server stopped near -2508.13 and the client predicted about -2507.13. The camera applied a correction that faded over 100 ms. The viewpos command truncates the camera coordinate toward zero, so sampling at different points during the correction can change the integer by one. Both clients reached -2473.26 after the other player moved away.

A change of player state plays each event once. The browser now skips the event that is exactly four back, as the Mac build does (`cg_playerstate_mp.c`).

## Browser player profile storage

The browser builds and removes player profiles under the writable game home. The profile code uses the engine's declared dvar argument types. On a confirmed deletion the browser walks the selected directory depth first and reports filesystem errors to the menu. Both retail browser editions created two profiles, saved different graphics and control settings, and restored them after switching. Cancel preserved the inactive profile. Confirming deletion removed its nested files, and deleting the active profile left the other profile available after restart. Both installed Mac editions produced the same directory contents after restarting.

The 14 December review at `d9501933` found one changed dependency, `mac_common.c`. Only the Windows build uses the new install path. With literals preserved, the browser code matched the previous review for both editions and both patch settings. The two profile sources and the other four dependencies were unchanged.

## Browser game links and startup arguments

The game worker asks the page to open links. Confirming the CoD2x update opens the same HTTPS releases page as the desktop client and closes the prompt. The game stays available in the original tab. Only that fixed destination can open during an active user gesture. Other accepted links wait for a click and remain accessible after Quit. Chrome and Firefox tests checked the requested destination and substituted a local page for the new tab. They used a simulated update offer. The browser also keeps the CoD2x command line available to the console after startup. Chrome retained all 195 bytes and nine commands from a fresh launch.

The 25 December review at `bf9e746e` covers one more startup argument. A CoD2x start can add `+set m_rinput`, described under the client controls. The engine reads 32 commands and drops the rest. The fullest start of a new player stays within that, which `tests/browser/game_launch.mjs` checks. The links and `linux_common.c` are unchanged.

The 25 December review at `18001a45` found one changed dependency, the game page's stylesheet. Its loading panel has a plain background in place of a picture. The links, the startup arguments and the page itself are unchanged.

The 25 December review at `4bfefaea` found two changed dependencies, the page and `common.c`. Their changes concern a page that is left and a hosted server that ends with an error. The links and the startup arguments are unchanged.

The 29 December review at `8546c28e0` compared the merged game and launcher with `1f04bbda9`. Only the stylesheet changed among these dependencies. It anchors the host panel to the top corner. All 58 game link and startup argument tests passed.

## Browser retail menu controls

Both editions use the native menu logic with the browser's 32-bit layouts. This covers list drawing and selection, scrollbar hit regions, text wrapping, field editing, key bindings and menu scripts. Reading a floating-point list identifier as an integer left the server and map lists with a count of zero. The same 25-row test exercises the Mac and wasm32 handlers. In Chrome, five wheel steps down and one up selected the fifth server, and Server Info queried that server. The saved map index followed wheel and arrow input in Start New Server.

## Browser spectator instructions

The browser uses the next snapshot and the current key bindings to show the spectator instructions. Turning descriptive text off hides the instructions and leaves the heading in place. Font 4 selects bold at or above the large font threshold after checking for small text. The previous comparison selected the regular face at the spectator heading size.

In 16 Farmhouse comparisons at 800×600, Chrome and native Mac showed both follow prompts and a bold heading in Original 1.3 and CoD2x on DX7 and DX9. Mean absolute error per color channel over the full frame fell from 1.02111–1.31254 to 0.05581–0.26961 out of 255. Up to four pixels per text line differed when counting pixels with all three channels above 170. Live particles, scenery and text edges still differ between captures.

## Browser language selection

The browser includes Czech at index 14 when registering and updating the language. This matches the desktop language table. Each browser configuration passed the Czech-only test and 108 font selection cases. The tests use the game code and stub file lookups. Localized game files still need visual checks.

## Browser memory and CoD2x recordings

The four browser configurations passed `tests/browser/hunk.c` with ordinary allocations before and after the reservation, heap growth, clearing and reuse. The native diagnostic for a failed allocation now refers to line 404 in place of line 400 in the previous revision.

The 14 December review at `4319d136` found only Windows-specific edits in the changed dependency, `dvar.c`. Its preprocessed browser code matched the previous review in both editions with both patch settings. The allocation, growth, clear and reuse test passed again under Emscripten 4.0.16 and Node for both editions.

The game reserves 160 MiB by default in Original 1.3 and a fixed 512 MiB in CoD2x. The wasm32 build reserves this process-lifetime arena from the zeroed linear heap with one call to `sbrk`. The Emscripten 4.0.16 allocator never trims the heap. This avoids writing the whole reservation during startup. The engine can clear and reuse the arena but must never pass its base to `free`. Recheck those assumptions when changing the allocator or SDK.

The hosted CoD2x playback test checks that no upload marker is created and Quit returns immediately. Both editions can record and replay a local match. CoD2x also accepts server-selected automatic recording and registers the upload URL and timeout. Browser recordings stay in the profile under the active game directory. After Disconnect, select the same mod again before playing its demos. Browser builds have no upload transport and create no upload markers. Native clients retain their existing transfer behavior.

## Switching editions with a large profile

Both editions use the same local player profile (issue 1276). Original
has 1,280 slots and CoD2x has 4,096. Original keeps unregistered settings
from the generated file apart until the game or a command needs them.
The console counts those left aside. Saving puts their original lines
back in the same profile. Both editions read large files a few lines at
a time so the 64 KiB command buffer cannot drop an entire profile.
The browser tests load 2,400 extra settings, register one late, read a
command alias and check two consecutive saves and a switch of profile.

The browser review at `a4bb7b3b4` covers the profile reader and writer,
late settings and captured mouse input. Across both patch settings and
both browser editions, the shared display code still gives the browser
the same list of modes. The only changes in the shared settings code
are in the browser builds. The file writer is included there alone.

## Browser touch controls

On phones and tablets without a mouse, **Try it anyway** opts the current
tab into touch play (issue 867). Menu taps position the cursor before the
press. During play the page sends fixed button actions and relative motion
through the game’s normal input paths. The SDL event handler delivers text
from the phone keyboard only while public chat has the input focus. The
layout is saved with the launcher’s settings. A touch device still needs
WebGL 2 and space for the game files.

## Browser CoD2x client controls

The preview registers Cursor Hints and the compass size before joining a
match, using the same defaults and limits as the client game. The browser
review at `2a31c8548` also checked the choice of personal team colours when
no X-ray colour is set. Both changes are inside the preview switch. The
reviewed browser sources and other dependencies are unchanged.

The CoD2x edition in the browser takes the same client controls as the desktop. A new connection turns the mouse on again after a server set `m_enable` to 0, and the console says when a server's CoD2x changes start, end or belong to an older version. `increase`, `decrease`, `sensitivity_MG`, `cg_thirdPersonMode`, `cg_debugBullets`, `m_debug` and the cheat-protected `player_` pose settings work. A command keeps `//` inside a web address, and a cached model surface that is in no list yet is left alone. The Original edition is unchanged.

`com_autoaffinity`, `com_affinity` and `r_autopriority` are accepted and do nothing, because a page chooses neither its processor cores nor its priority. The mouse rate counters are absent because a page cannot count the reports of a mouse. With `m_debug` on, the browser prints each movement but not the menu cursor's place.

These parts of the desktop's CoD2x edition stay out of the browser:

| Part | Reason |
| --- | --- |
| Automatic league uploads | Recordings stay in the player’s browser. The browser build has no league upload service. |
| Notice of a newer CoD2x | The page is always the current version, and the desktop's request sends details of the machine |
| vMix control for broadcasts | It is plain HTTP to a machine at home, which an `https` page normally may not reach |
| `sv_master1` to `sv_master3` and the `getIp` query | The relay announces matches and knows the address, so the page has nothing to ask |
| `sv_rateLimiter` for queries and `rcon` | The relay limits queries and passes no `rcon` |
| zPAM version choice and updates, server update check | The desktop does this only on dedicated servers, and a page never runs one |

Preparing and releasing a grenade now update the same spectator state in
both CoD2x clients (issue 511). An unmatched preparation expires after five
seconds. The stable revision 6 still draws no spectator weapon overlay.
The event and head icon tests exercise these transitions separately from
the revision check.

The tests in `tests/browser/cod2x_*.c` and the pose test run the browser's code as wasm32. They fail on the revision before the change. The controls have not been seen in a running browser yet, including whether the bullet and pose lines are drawn.

The radar draws its map image in the browser's own function. In DX7 the image moves by 1/256 of a pixel when its upper and lower edge both fall on the middle of a pixel, because WebGL fills the other row in that case.

The console reads every CoD2x text code and names CoD2x in its prompt (`cl_console_mp.c`).

CoD2x registers `m_rinput` as 0 and takes the raw mouse only above that, so the browser captured the mouse with the system's acceleration. The page now starts CoD2x with 1 unless the loadout sets `m_rinput` itself; a loadout with `in_rawmouse` 0 gets 0, as in the desktop launcher. The engine's own default is unchanged, and the Original edition gets nothing. The game had saved its 0 in every profile played in the browser. The first CoD2x start changes that to 1, once, in profiles with `in_rawmouse` 1. A 0 that History shows to come from an import or from the player stays. A 0 typed in the console before that cannot be told apart and is changed too; typed again, it stays. `tests/browser/raw_mouse.mjs` covers these cases with the page's own code. In Brave on macOS, at `bf9e746e`, a profile saved with 0 by the build before asked for the raw mouse at its first start and saved 1, and a new player's start asked for it. Setting 0 and 1 during play asked the browser again at once, and the capture stayed.

## Browser CoD2x player identity

A CoD2x server refuses a player whose `cl_hwid2` is not 32 characters long and makes its ban entry from it. A page cannot read the serial numbers a desktop build uses, so the browser's value belongs to the player key: `c0d2eb` and 26 hexadecimal digits of a SHA-256 over a fixed line and the key's 16 characters in capitals. The same key gives the same value in every browser and on every computer, and clearing the site changes nothing. `cl_hwid` comes from the same digest. The start marks a browser player, so a server can recognise or refuse one and never mistakes the value for a machine's.

The game works the value out at each connection, so a new key counts from the next one. Neither the key nor the value is stored or printed. Without a valid key the value is empty and a CoD2x server refuses the player. On loopback, the relay's identity helper keeps its place. A person banned by machine on a desktop has one more identity in the browser, bound to their key, as with a second computer.

`tests/browser/cod2x_player_identity.c` checks the value, the refused keys and each connection against `tests/browser/cod2x_player_identity.json`, which was computed separately and which the relay's check shares. No server has accepted a browser player with this value yet.

## CoD2x installation folders

With `COD2_CODX_147` enabled, the launcher installs the verified client
archives in the player's home. A dedicated server also needs its own
writable home for zPAM updates. All three values of `fs_cod2xInstallPath`
use that home. Value 1 prints a reminder once at startup so a shared
configuration can still be used without writing into the game data.

## CoD2x revision 7 host

With `COD2_CODX_147` enabled, a rifle shot stops at the sky or an unknown
entry material. An unknown face inside a wall keeps the last known
material. All hosts use the same material limits. The trace cases in
`tests/cod2x/test_host_protocol.c` cover the sky and material numbers 23–31.

When both sides use revision 7, interrupting a bolt-action reload before
the ammunition enters the clip still requires cycling the bolt. The
server and client prediction use the same test. Older hosts and their
recordings retain the earlier timing. The weapon matrix in
`tests/movement/weapons.c` checks both delays and interruptions.

Initialize the server skeleton cache before running the first game script
on each map and restart. A trace against an animated model can request
bone storage during startup, before the first normal server frame.

## CoD2x HUD settings before a match

With `COD2_CODX_147` enabled, the Interface menu can show and reset Cursor
Hints and compass size before the first map loads. Both settings start with
the same defaults and limits that the game uses during a match.

## Playing a recording from the CoD2x menu

With `COD2_CODX_147` enabled, Play opens the selected recording in the
game's own player. It uses the same playback code as a recording opened
from the launcher's Library. The game passes the exact file path to
`CL_PlayRecording147` so two mods can have recordings with the same name.
The file stays on the player's device. No separate web player opens.

In the revision 7 options menus a row can name its variable before a
style supplies the button type. Text rows wait until the closing brace
to claim an edit field. Reset buttons without a label draw a return
arrow within the button bounds, even at the smallest menu scale.

The initial script data in a revision 7 recording shares a message
number with the first server packet. The recording reader accepts that
number again after a packet of sequence-zero `S` commands before the
first snapshot. Otherwise it still rejects repeated and decreasing
message numbers. The in-game list and the launcher use the same reader.

## Browser CoD2x match host

A CoD2x match hosted in a page makes the desktop host's join checks in the same order: game version, CoD2x version, a 32-character `cl_hwid2`, the challenge, then bans. A player older than the host is refused and a newer one is let in. Bans follow a number made from `cl_hwid2`, not the key server's number. The host's own player may join without a key, which the desktop never needs because it always has an identity. When the key server is silent, a player gets in after five seconds. `sv_cracked`, `unbanAll` and `showPacketStrings` work, and `getstatus` reports protocol 120.

Scripts can use `getHWID`, `getIp`, `getCDKeyHash`, `getAuthorizationStatus`, `getStance`, `getViewOrigin`, `isUsingTurret` and `stripColorCodes`. Player names in script, say and leave messages lose their colour codes, and `obituary` sends the kill feed icons a script gives it. `sv_playerBroadcastLimit`, 40 updates a second, the leg timer after a grenade throw and `sv_wallbang` follow the desktop. The Original edition is unchanged.

Not shared: the rule that sends only zPAM's own files to the web when a host's downloads are off. It belongs to the desktop's built-in zPAM, which the page does not have.

`tests/browser/cod2x_host.c`, `cod2x_host_script.c`, `cod2x_host_names.c`, `cod2x_host_players.c`, `cod2x_leg_timer.c` and `cod2x_wallbang.c` run this code as wasm32. Two players in other browsers have played such a match: they joined in the same second, one shot the other, the round ended and the next began, a kick kept a player out for five minutes, and joins without an ID, with another player's ID or with another version were refused. The relay and the page offer matches of both editions.

In both editions a player who joins a match hosted in a browser is told only about the archives beside the game's own (`hosted_server.c`). The host plays too, so nearly all of the game's own archives were named as well, and three custom archives filled the room the game has for these lists. The lists that a player's files are checked against still name every archive.

Players in other browsers reach such a match from the relay's one address. The rule that an address has one unfinished connection (Server client input) leaves that address out, or the second of two players who join in the same moment would be sent back to the menu (`Web_FromMatchAddress`). The relay limits each of them instead, to eight connections. Players on a computer keep the rule.

The question to the key server about a player names the hash of their key, as on the desktop (`SV_GetChallenge`). A browser host passes on only what can be a hash. The relay then gives each player in another browser a number of their own to be banned by. The relay holds a player's question to a server until the key it names has been shown, but only for a short time, so a silent key server never keeps anybody out.

In a CoD2x match hosted in a browser a mod's `getHWID()` gives the ID a player joined with (`SV_Cod2xClientHwid`), which the relay checked. On the Mac and Windows it gives the player's current setting, as CoD2x does; a changed page could send another player's in the middle of the match.

The 25 December review at `4bfefaea` covers the hash above and the files of a match. A player who lacks a map or mod of the host is sent to the relay for it first (`src/web/match_files.c`, which wraps `SV_WriteDownloadToClient`). The relay asks the host's page for the file and passes it on without keeping it. If that fails, the server sends the file over the game connection as before. A host's own web address, and zPAM's site for zPAM's files, go first. Nothing in the Mac and Windows code changes for this: the name is only replaced in the browser build.

## Browser recording player

A page plays recordings with the desktop's player: the bar with marks for rounds and kills, jumps, speed, pause, single pictures, the three cameras, the scoreboard, the keys, starting at a time and the box at the end. The files are the desktop's own. `src/web/recording_player.c` gives them the browser's keys, mouse and first click. These parts differ on purpose:

| In the browser | On the desktop |
| --- | --- |
| The first jump, and a start at a time, wait while the list of what is in the recording is read 100 ms at a time. The picture stays, and Escape stops the wait. Rounds and skips pressed meanwhile are kept, up to 32, and done in order once the list is there. Until then the page says that it is reading the recording | The first jump reads the list in one piece of up to five seconds. The bar's round, skip and Watch Again controls do nothing before the list is there |
| Escape in the free camera shows the bar, as a right click does, because the browser frees the mouse with that key. The next Escape opens the menu | Escape opens the menu at once |
| Outside the free camera the mouse is not captured, and its place in the window is the bar's pointer | The game holds the mouse and moves a pointer of its own |
| A recording started from the page counts as controlled from the first picture. A stray key does not leave it, and its end always offers to watch again or to leave | This begins with the first use of a control |
| A recording waits at its first picture, or at the time it was started from, until the page has had a click. A browser allows sound and mouse capture only after one | It plays at once |

Leaving quits the game, and the page goes back to where the recording was started from. The reader's limits on lengths, counts and numbers in a recording are the desktop's.

Elsewhere the browser closes the game's main menu in every frame of a running map, because a match is entered and left through the page. Over a recording the menu stays, since Escape opens it there. `tests/browser/recording_menu.c` runs frames of all three cases.

`tests/browser/recording_state.c` runs the real message reader, decoder, list and jumps as wasm32 on a made-up recording of two maps. After more than 70 jumps in both directions, the client's state and everything the game module was given were the same as after playing straight through. `tests/browser/recording_player.c` sends keys, the mouse and the first click through the browser's key code, and `tests/browser/fullscreen.mjs` covers the page. The player has not been seen in a running browser yet, so the time a long recording's list takes and the look of the bar there are still to be checked.

The 25 December review at `4bfefaea` found one changed dependency, `common.c`, whose error path tells the page why a hosted server ended. A recording has no server, so nothing changes for it.

The second 26 December review, at `c54199c2`, covers the new lists of the reader (issue 1178). The browser's game links the reader for jumping in a recording and uses none of these lists; the page's own copy of the reader writes them. The other files of this review are unchanged.

The third 26 December review, at `3d2c2b6d`, covers three changes that a page's recordings share with the desktop. A followed player who is not on the next map gives the picture back to the recording player, with one line. An icon right at the camera is left out. The last thirty seconds of a jump run as frames that are not drawn, so a runner is in step after it.

The fourth 26 December review, at `c4f71e45`, covers one condition in the reader (issue 1253): the magazine is not compared when the player's event number went back. The page's own copy of the reader shares it with the desktop. The same source as WebAssembly gave the same answers as the Mac's for 14 recordings. The browser's game doesn't use this count, and the other files of this review are unchanged.

The fifth 26 December review, at `de369ad8`, covers the places the reader keeps when it is asked for them (issue 1179). The browser's game never asks, so its reader does what it did; the page's own copy does. The other files of this review are unchanged.

The 27 December review, at `09e9f3e8`, covers the states kept for a jump back (issue 1152). The browser uses the desktop's code with 24 MB in place of 64. `recording_state.c` now also jumps about in a made-up recording of nearly four minutes, with room for every state, for a few of them and for none, and each time finds what playing straight through gives.

## Browser render scale

`r_renderScale` works in the browser as it does with Metal on the Mac: from 50 to 100 percent of the display each way, rounded to an even number of pixels, worked out when the renderer starts and kept in no config. The 3D scene is drawn at that size and stretched smoothly over the picture where it ends. Glow, blur, CoD2x's film colors, the HUD, menus, text, the console and a recording's bar are drawn after that, in the display's own pixels. `COD2_RENDER_SCALE` names the rules both builds share: the scene's size, its viewports, the sun's test square, glow's radius, and which commands end the scene. The original game has no such setting.

| In the browser | On the Mac with Metal |
| --- | --- |
| Both looks of the game, DirectX 7 and Direct3D 9, are drawn with WebGL, so the choice is always there | OpenGL always draws at full size |
| The scene has a WebGL buffer of its own (`src/web/webgl2_compat.c`), and outside it the canvas is drawn on directly. With anti-aliasing the samples are resolved first and stretched after | The scene has a Direct3D target of its own (`rb_scenetarget.c`) |
| CoD2x's film pass finds the sky by the smaller scene's depth, which the canvas is given for it whenever the sky has a saturation of its own | It reads the depth that soft particles or dynamic shadows left, and asks for one when neither runs |
| When WebGL can't make the smaller buffer, the scene is drawn at full size, with a line in the console | The game stops with a message |

A display can also be larger than WebGL's largest texture. The browser's picture is then the largest that fits, in the display's proportions, with a line in the console. The page stretches it as it does a smaller resolution.

`tests/browser/browser_render_scale.c` draws on a real WebGL 2 context at 85, 75, 67 and 50 percent, for three canvas sizes, with and without anti-aliasing: the scene reaches every corner, lines one pixel wide stay one pixel wide, the copies have the right size and content, and only the sky takes the film's sky saturation. It passed in Chrome 159 on macOS. `render_scale_size.c` checks sizes from 640 x 480 to 8191 x 4607, views that meet, and the mouse's place on the menus at each step. `render_scale_commands.c` follows whole frames of both looks. The Mac's objects are unchanged in both editions. The setting has not been seen in a running game in a browser yet.

The review at `306a28da` covers how the browser's drawing layer changes the vertex layout and the texture unit. Both now wait until a draw, a bind, an upload or a changed texture setting needs them. The layer remembers what WebGL has, and every place that depends on it settles the unit first, including the engine's own question for the active unit and its texture. The film pass calls WebGL directly. It reads the real unit and puts it back, so the two stay in step. A restart of the video system keeps the WebGL context, and a lost context ends the game, so the remembered values never outlive the context they describe. Deleting the bound layout also clears what is remembered.

A build of `306a28da` and one of its base played the same recorded CoD2x match in Chrome on macOS, with WebGL asked for an error before and after every draw. Neither reported one, through jumps in the recording, the film settings, three restarts of the video system and both looks. Where both pictures showed the same moment they were equal in every pixel. The others differ only in moving players, their icons and muzzle flashes. Firefox, Safari and the original edition were not part of this run.

## Browser menu field declarations

The browser follows the Mac parser's edit-field initialization order. A menu can name the variable before specifying a numeric field or declare the slider range before its type. In Chrome 156 on macOS, both editions kept the first four digits of five entered in all eight score and time fields across Deathmatch, Team Deathmatch, Capture the Flag and Headquarters. The live game variables returned 4321 and 1342 after typing 43219 and 13426. A separate test menu declared a 20–220 range before the slider type. Mouse clicks yielded 20, 220 and 119.606 near the midpoint in both editions. The retail Record Level slider declares its type first.

The browser also uses the desktop rules for full-screen alignment, visibility and localized fonts. Chrome and the Mac client agreed on the loaded item attributes in both editions. Chrome showed Shadows with DX9 and offered only the software mixer for Sound Provider. The font tests cover the selection rules. Visual checks with localized game files remain open.

## Browser voice settings

Stock registers its four archived mixer settings when sound starts. With a fresh Chrome profile, clicking the retail Record Level slider selected 0, 65535 and an intermediate value of 32638.3. The same profile restored the intermediate value after restarting the browser client. CoD2x follows its native early return before registration. Browser microphone capture and playback remain open in issue 272.

## Browser speech codec

The browser uses the Mac code for pitch, gain, clipping, noise and the Speex callbacks. Its decoder asks the decoder control function for the frame size. The native source calls the encoder control function on the decoder for that query. The browser decodes 160 samples and returns their size in bytes.

For both editions and both patch settings, the five Speex files and the encoder matched the Mac source after preprocessing. The decoder differed only in that frame size query. In both Original builds the device-free test rendered 55,125 output frames at a measured tone frequency of 512 Hz. CoD2x skipped voice setup.

## Browser voice capture and relay

The browser selects the shared recording callback, microphone level and scaling code. The server checks its voice setting and sends the same voice command as the native Mac host. The recording and server source matched the preprocessed Mac code in both editions and both patch settings.

In a local two-player match on macOS, the Chrome 156 guest used a synthetic input after a simulated permission denial. The Firefox 161 host received the tone in Original 1.3. One speaker icon and the guest name appeared during transmission and cleared after release. At 1280×634 that name overlapped the team score. A native frame comparison is still due. CoD2x made no capture request and showed no remote talker. Physical microphone and native peer checks remain open.

The 16 December reviews cover game state recovery at `b9697c44` and `68b37f0b` (#974), zPAM source selection at `629d9b31` (#975), and unanswered download requests between files at `ea024b71` (#977) and after a map change at `c3f3dfb8` (#979). Only `cl_main_mp.c` changed among the ten dependencies. The first-request retry at `e9575d7a` (#982) now covers every unanswered file request, including a rebuilt list after a map change. The retry resets on progress or a new join. It leaves the voice command branch unchanged. Both voice sources match the earlier review byte for byte. The release checks for client voice routing and server relay passed in both editions.

The follow-up review at `ddeaed6d` covers the round restart timer (#986) and the map change at the end of a download (#987). The only changes to `cl_main_mp.c` pass connection state to the download checks and send pending commands before loading a replacement map. The extra call to `CL_WritePacket` runs while connected, before play. Voice uses the separate `CL_WriteVoicePacket` path. Both reviewed sources and the other nine dependencies match `e9575d7a` byte for byte. The release checks for voice routing and relay passed in both editions.

At `7cf61fae` (#995) the next-file timeout check in `cl_main_mp.c` also receives the current client state. After a round restart during a download, it checks that the latest snapshot is current before retrying early. This was the only change among the ten voice dependencies. Both voice sources are unchanged. The Mac and Windows client object comparisons matched in both editions.

At `ab4efe05` (#986) the only change among the ten voice dependencies is a browser-only call in `cl_main_mp.c` after the client accepts a server message. While a download is pending, the new helper reads recently accepted server commands and remembers whether a round restarted. It does not modify the commands or the voice path. Both voice sources are unchanged.

At `29c79e53` (#491), the only change among the ten voice dependencies since `ab4efe05` is the input field selection in `MSG_WriteDeltaUsercmdKey`. Its caller is `CL_WritePacket`. Voice uses `CL_WriteVoicePacket` and sends its own message. Both reviewed voice sources and the voice packet path are unchanged. The voice routing and host checks passed in both release builds.

## Browser match summaries

The browser's game writes a line about each match into `main/stats/matches.jsonl` in the player's folder, in the desktop's format and under the same setting, `cl_matchSummaries`. Three things differ. The host layer writes the file (`src/web/match_history.c`), because a browser cannot replace a file that is still open and the page's lock already keeps a second game away. The renderer's counters are left out. A frame longer than a tenth of a second is counted in the line but not printed, because a browser slows a hidden page down on purpose. A tab closed during a match leaves no line.

`tests/matches/run.py --browser` drives this writer with the desktop's cases, natively. The changed files compile for wasm32 in both editions. On 26 December a running game wrote its lines in a headless browser, once in view and once in a hidden tab.

The 25 December review at `76b4e177` covers the frame clock that `common.c` includes. The limit of waiting frames described under browser frame pacing is new there. `common.c` itself, its call that asks whether a frame is due and the match summaries are unchanged: a frame that waits leaves the function at the same place as one that a cap holds back, and is not counted.

The 25 December review at `4bfefaea` covers one more browser part of `common.c` (`src/web/seams/common/13.inc`). When an error ends the server that runs in the page, the page gets the engine's reason and the map that was being loaded, so that the launcher can name it. A plain disconnect tells nothing. The match summaries are unchanged.

The 26 December review at `80824e4e` covers one more browser part, of `match_summary.c` (`src/web/seams/match_summary/01.inc`). The question whether the window is on screen, which the Mac already answers, gets the page's own answer: the line now says how many of its samples were taken while the tab was out of view. The keyboard is not asked, so the third number stays 0. Mac, Windows and Linux compile the same as before. The page reads the numbers from the player's own file and sends them nowhere.

The 27 December review at `5c39812f` covers the shaders the Mac makes while a map loads and the graphics card's time in the match summaries: `rb_backend.c`, `rb_fxlayer.c`, `rb_prepare.c`, `match_summary.c` and `mac_d3d9.c`. Every new line is inside `COD2_MAC_D3D9`, so the browser, Windows, Linux and the Mac's OpenGL builds compile the same as before.

## The last minute of a game

The original game keeps nothing of what led up to an error. `src/PC/qcommon/last_minute.c` keeps 256 lines of at most 159 letters in memory of a fixed size (44 KB): the client's state, map loads, players joined and left as counts, downloads as sizes, slow frames, and one line about the connection every ten seconds of a match. The lines are fixed words and numbers. A text of a server, a script or an error is compared with a list of known reasons and goes in as that word, or as `other`. No name, chat, address, path, key or setting reaches the record.

The lines of the last 60 seconds go to one of five files, `last-minute-1.log` to `-5.log`, beside the player's logs: when a script, the server or the connection ends the game with an error, when the program crashes, and when CoD2x's watch finds that it hangs. A player's own leaving writes nothing. The folder is opened at the start and a line is formed when it happens, so a crash handler only copies bytes: no formatting, no memory asked for, no lock. Each line carries a number that is set before and after it is written; a reader that finds it changed leaves the line out. Dedicated servers and the original's own build have none of it.

`tests/matches/last_minute.py` plays matches with telling words in every place that holds a private one, checks each line against the few forms there are, lists what the code may call, and reads the record from a second thread while the game writes it. A frame pays about 3 ns on an Apple M-series processor.

In the browser the page keeps the text (`src/web/last_minute.c`, `src/web/launcher/src/game-record.ts`): at an error the game hands it over, and after a crash the page asks the stopped program for it. The 27 December review at `e08e07e5` covers this. The shared files got one call each beside the match summary's, `match_summary.c` lets the record ask whether the window is on screen, and `cod2_host.h` names the new host call. None of them changes a value that the engine reads, so the other reviews that depend on these files stand.

## Mac multiplayer menu parity

Original multiplayer identifies itself as 1.3 and CoD2x as 1.4.6.8. The
download screen uses each edition's original text scale, 0.50 in Original
and 0.35 in CoD2x. Both show the file name, progress, transfer rate, estimated
time left and copied and total sizes.

The Mac game browser keeps the PunkBuster labels and reads the flag each
server advertises: the lowest byte of the number, as the original does (a server
sends 12962305 for on and 12962304 for off). This game does not run PunkBuster.

## Native startup dialogs and server links

Native Mac and Linux builds use the original English startup messages when
their localization file cannot supply a message. The Linux dedicated server
prints those messages to stderr. Windows already uses the same fallback table.

On the Mac, the game accepts server links during startup, including while it
waits for the player to answer an early dialog. The game keeps the links in
arrival order and submits each one once after startup. It answers the launcher
when it has used the link, and refuses a link it still holds when it closes, so
the launcher records a join only once the game has acted on it. Original 1.3 still
checks the saved machine settings. CoD2x keeps its existing behavior of
recording the current hardware without prompting.

| Entry | Source | Mac behavior |
| --- | --- | --- |
| Quit from the launcher or Dock | [`macos_window.m`](../../src/platform/macos_window.m), `MacGameApplication` | macOS quit requests run the game's normal shutdown at the next available frame. That lets the game tell the server it has left and prevents Original 1.3 from asking about Safe Mode after a normal quit. [Issue 1149](https://github.com/cod2unbound/cod2-unbound/issues/1149) |
| Safe mode question, Original 1.3 | [`mac_main.c`](../../src/Mac/Main/mac_main.c), `WinMain` | After an unclean end the original asks at the next start whether to run in safe mode. A start from the launcher, whose Home says when a game ended badly, leaves the question out and goes on as its No does, as on Windows. The game asks as before when it is started directly. |

## Checking the record

Each entry names a source file and any Linux i386 objects with a code or data
difference. The `reviewed` commit pins the exact source projections and provides
a same-toolchain control build. A changed or missing recorded difference fails.
An additional edit in a listed file or object must also match the reviewed
result. Update the record and recheck the projections and object controls when
advancing the reviewed commit for a newly approved difference. See
[parity verification](parity.md#ci-and-the-x86-reference) for the commands and
the known upstream build failures.

The native entries record backend-specific changes and describe behavior
outside the legacy i386 comparisons. The legacy checker uses the i386 entries
and their reviewed commit.

```json
{
  "upstream": "410342a82da1b2e8286c290274aeb0f1731a6859",
  "reviewed": "fe129bf268090425f6a6902bae9405d86ed30538",
  "wasm_reviewed": "fe129bf268090425f6a6902bae9405d86ed30538",
  "wasm_source_reviews": [
    {
      "label": "Browser CoD2x wall materials",
      "base": "1e7947bd97f80a0eb2b2e76250a9241d8e17f212",
      "reviewed": "980c2ebcc91c1ce6232d9c22c98d573b79dc0d5b",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/PC/game_mp/g_weapon_mp.c",
        "src/PC/game_mp/g_cod2x_wallbang.h"
      ],
      "sources": [
        "src/PC/game_mp/g_cod2x_wallbang.c"
      ]
    },
    {
      "label": "Browser download text and HUD messages",
      "base": "1e7947bd97f80a0eb2b2e76250a9241d8e17f212",
      "reviewed": "9c45e0470c14e64f41235f1af2e383bb8b41e77f",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/PC/client_mp/cl_box.c",
        "src/PC/cgame_mp/cg_servercmds_mp.c",
        "src/PC/stringed/stringed_hooks.c"
      ],
      "sources": [
        "src/PC/ui_mp/ui_main_mp.c",
        "src/PC/cgame_mp/cg_main_mp.c"
      ]
    },
    {
      "label": "Browser whole view at odd display sizes",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/PC/gfx_d3d/r_scene.c",
        "src/PC/cgame_mp/cg_drawtools_mp.c"
      ],
      "sources": [
        "src/PC/cgame_mp/cg_view_mp.c"
      ]
    },
    {
      "label": "Browser icons at odd display sizes and the menu over a recording",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/PC/gfx_d3d/rb_state.c",
        "src/PC/client_mp/cl_keys_mp.c",
        "src/PC/cgame_mp/cg_drawtools_mp.c",
        "src/web/recording_player.c"
      ],
      "sources": [
        "src/PC/client_mp/cl_scrn_mp.c",
        "src/PC/gfx_d3d/rb_backend.c"
      ]
    },
    {
      "label": "Browser stream playback and Web Audio",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/PC/win32/snd_driver.c",
        "src/web/seams/macos_audio/01.inc",
        "src/web/seams/macos_audio/02.inc",
        "src/web/seams/macos_audio/03.inc",
        "src/web/seams/macos_audio/04.inc",
        "src/web/seams/macos_audio/05.inc",
        "src/web/seams/macos_audio/06.inc",
        "src/web/seams/macos_audio/07.inc"
      ],
      "sources": [
        "src/platform/macos_audio.c",
        "src/platform/macos_audio.h"
      ]
    },
    {
      "label": "Browser archive installation",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [
        "src/headers/cod2_feature_config.h",
        "src/web/web_download.c",
        "src/web/download_cache.h",
        "src/PC/client_mp/cl_parse_mp.c",
        "src/web/seams/cl_parse_mp/01.inc",
        "src/PC/universal/com_files.c"
      ],
      "sources": [
        "src/headers/www_download.h",
        "src/PC/zlib/unzip.c"
      ]
    },
    {
      "label": "Browser legacy effect channel scale",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/PC/EffectsCore/FxTemplate.c",
        "src/PC/EffectsCore/FxCurve_load_obj.c",
        "src/PC/EffectsCore/FxPrimitives.c"
      ],
      "sources": [
        "src/PC/EffectsCore/FxChannel.c"
      ]
    },
    {
      "label": "Browser player profile storage",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/web/dvar_register.h",
        "src/Mac/Main/mac_common.c",
        "src/headers/cod2_platform.h",
        "src/headers/dvar_register.h",
        "src/web/seams/com_playerprofile/01.inc"
      ],
      "sources": [
        "src/Mac/Tools/MacFiles.c",
        "src/PC/qcommon/com_playerprofile.c"
      ]
    },
    {
      "label": "Browser executable and library random seed initialization",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/PC/universal/com_math.c",
        "src/PC/client_mp/cl_main_mp.c",
        "src/PC/server_mp/sv_init_mp.c",
        "src/PC/game_mp/g_main_mp.c"
      ],
      "sources": [
        "src/headers/com_random.h",
        "src/PC/universal/com_random.c"
      ]
    },
    {
      "label": "Browser confirmation of recommended settings changes",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "3ee503e041099adea0d1aeefab09edefa2c117b7",
      "dependencies": [
        "src/Mac/Main/mac_main.c",
        "src/PC/qcommon/common.c"
      ],
      "sources": [
        "src/Mac/Tools/MacWin32.c"
      ]
    },
    {
      "label": "Browser GPU and memory detection for recommended settings",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "3ee503e041099adea0d1aeefab09edefa2c117b7",
      "dependencies": [
        "src/Mac/Main/mac_main.c",
        "src/PC/qcommon/common.c"
      ],
      "sources": [
        "src/Mac/Main/mac_configure.c",
        "src/Mac/Tools/MacFeatures.c"
      ]
    },
    {
      "label": "Browser server brush and entity collision",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [
        "src/headers/common_types.h",
        "src/PC/qcommon/cm_trace.c",
        "src/PC/qcommon/cm_mesh.c",
        "src/PC/qcommon/cm_test.c",
        "src/PC/server_mp/sv_world_mp.c",
        "src/PC/server_mp/sv_game_mp.c"
      ],
      "sources": [
        "src/PC/game_mp/g_spawn_mp.c",
        "src/PC/qcommon/cm_load_obj.c",
        "src/PC/qcommon/cm_mesh.c",
        "src/PC/qcommon/cm_test.c",
        "src/PC/qcommon/cm_trace.c",
        "src/PC/qcommon/cm_tracebox.c",
        "src/PC/qcommon/cm_world.c"
      ]
    },
    {
      "label": "Browser multiplayer use selection",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [
        "src/headers/common_types.h",
        "src/PC/game_mp/g_utils_mp.c",
        "src/PC/game_mp/g_misc_mp.c",
        "src/PC/qcommon/cm_world.c"
      ],
      "sources": [
        "src/PC/game_mp/player_use_mp.c"
      ]
    },
    {
      "label": "Browser CoD2x shotgun spread",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "a6543ebc513a647d0b38414defcd02b4bc97f627",
      "dependencies": [
        "src/PC/game_mp/g_main_mp.c",
        "src/PC/game_mp/g_active_mp.c",
        "src/PC/universal/com_random.c",
        "src/headers/com_random.h"
      ],
      "sources": [
        "src/PC/game_mp/g_weapon_mp.c"
      ]
    },
    {
      "label": "Browser player end-frame state",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [
        "src/headers/common_types.h",
        "src/PC/game_mp/player_use_mp.c",
        "src/PC/bgame/bg_misc.c",
        "src/PC/bgame/bg_weapons.c"
      ],
      "sources": [
        "src/PC/game_mp/g_active_mp.c"
      ]
    },
    {
      "label": "Browser game links and startup arguments",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "67ef65331d319f35053661c7f1668de7d77db5b3",
      "dependencies": [
        "src/headers/common_types.h",
        "src/headers/cod2_platform.h",
        "src/headers/cod2_feature_config.h",
        "src/Mac/Main/mac_main.c",
        "src/PC/qcommon/common.c",
        "src/PC/client_mp/cl_parse_mp.c",
        "src/PC/qcommon/cod2x_features.c",
        "src/web/seams/cod2x_features/01.inc",
        "src/web/seams/linux_common/01.inc",
        "src/PC/ui_mp/ui_shared_mp.c",
        "src/web/shell.html",
        "src/web/game_start.js",
        "src/web/game_page.js",
        "src/web/launcher.css"
      ],
      "sources": [
        "src/unix/linux_common.c"
      ]
    },
    {
      "label": "Browser retail menu controls",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "9c45e0470c14e64f41235f1af2e383bb8b41e77f",
      "dependencies": [
        "src/headers/common_types.h",
        "src/headers/cod2_platform.h",
        "src/headers/cod2_feature_config.h",
        "src/PC/ui/ui_shared_obj.c",
        "src/PC/ui_mp/ui_main_mp.c",
        "src/web/seams/ui_main_mp/03.inc",
        "src/PC/client_mp/cl_keys_mp.c",
        "src/web/seams/cod2x_features/01.inc"
      ],
      "sources": [
        "src/PC/ui_mp/ui_shared_mp.c"
      ]
    },
    {
      "label": "Browser menu field declarations",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "3ee503e041099adea0d1aeefab09edefa2c117b7",
      "dependencies": [
        "src/headers/common_types.h",
        "src/PC/ui_mp/ui_shared_mp.c",
        "src/headers/cod2_platform.h"
      ],
      "sources": [
        "src/PC/ui/ui_shared_obj.c"
      ]
    },
    {
      "label": "Browser voice settings",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/PC/snd.c",
        "src/web/dvar_register.h",
        "src/headers/cod2_platform.h",
        "src/headers/dvar_register.h",
        "src/web/seams/snd/01.inc",
        "src/web/seams/win_voice/01.inc"
      ],
      "sources": [
        "src/PC/win32/win_voice.c"
      ]
    },
    {
      "label": "Browser speech codec",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/headers/com_random.h",
        "src/PC/universal/com_random.c",
        "src/PC/speex/speex/speex.h",
        "src/PC/speex/bits.c",
        "src/PC/speex/modes.c",
        "src/PC/speex/modes.h",
        "src/PC/speex/nb_celp.h",
        "src/PC/speex/filters.h",
        "src/PC/speex/ltp.h",
        "src/PC/speex/misc.h",
        "src/PC/win32/win_voice.c",
        "src/PC/groupvoice/play.c"
      ],
      "sources": [
        "src/PC/speex/filters.c",
        "src/PC/speex/ltp.c",
        "src/PC/speex/misc.c",
        "src/PC/speex/nb_celp.c",
        "src/PC/speex/speex.c",
        "src/PC/groupvoice/decode.c",
        "src/PC/groupvoice/encode.c"
      ]
    },
    {
      "label": "Browser voice capture and relay",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "3ee503e041099adea0d1aeefab09edefa2c117b7",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/PC/win32/win_voice.c",
        "src/PC/groupvoice/encode.c",
        "src/PC/client_mp/cl_input.c",
        "src/PC/client_mp/cl_main_mp.c",
        "src/PC/server_mp/sv_main_mp.c",
        "src/PC/game_mp/g_client_mp.c",
        "src/PC/qcommon/msg_mp.c",
        "src/web/voice_input.c",
        "src/web/voice_input.js"
      ],
      "sources": [
        "src/PC/groupvoice/record.c",
        "src/PC/server_mp/sv_voice_mp.c",
        "src/platform/macos_voice.c"
      ]
    },
    {
      "label": "Browser scripted HUD drawing",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/PC/universal/win_sort.h",
        "src/PC/cgame_mp/cg_draw_mp.c",
        "src/PC/cgame_mp/cg_view_mp.c",
        "src/PC/cgame_mp/cg_snapshot_mp.c",
        "src/PC/client_mp/screen_placement_mp.c"
      ],
      "sources": [
        "src/PC/cgame_mp/cg_hudelem_mp.c"
      ]
    },
    {
      "label": "Browser host scripted HUD fields",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "3ee503e041099adea0d1aeefab09edefa2c117b7",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/PC/script/scr_vm.c",
        "src/PC/qcommon/msg_mp.c"
      ],
      "sources": [
        "src/PC/game_mp/g_hudelem_mp.c"
      ]
    },
    {
      "label": "Browser multiplayer loading stages",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "bfb0ca0c7fab4b83f4dee39201aa38e760c37531",
      "dependencies": [
        "src/PC/cgame_mp/cg_main_mp.c",
        "src/PC/cgame_mp/cg_registergraphics_new.c",
        "src/web/shell.html",
        "src/web/game_start.js",
        "src/web/game_page.js",
        "src/web/launcher.css",
        "src/headers/cod2_platform.h",
        "src/PC/qcommon/cod2x_features.h"
      ],
      "sources": [
        "src/PC/cgame_mp/cg_info_mp.c"
      ]
    },
    {
      "label": "Browser host chat recipients and status replies",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/PC/game_mp/g_main_mp.c",
        "src/PC/qcommon/files.c",
        "src/PC/server_mp/sv_game_mp.c",
        "src/headers/cod2_platform.h",
        "src/headers/dvar_register.h",
        "src/web/dvar_register.h",
        "src/web/seams/g_main_mp/01.inc",
        "src/web/seams/g_main_mp/02.inc",
        "src/web/seams/sv_game_mp/01.inc"
      ],
      "sources": [
        "src/PC/game_mp/g_cmds_mp.c",
        "src/PC/server_mp/sv_main_mp.c"
      ]
    },
    {
      "label": "Browser display modes and archived graphics settings",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "8490528e686c514ef171358685c5326e401642a5",
      "dependencies": [
        "src/PC/gfx_d3d/r_init.c",
        "src/web/shell.html",
        "src/web/game_start.js",
        "src/web/game_page.js",
        "src/web/launcher.css",
        "src/PC/qcommon/dvar_cmds.c",
        "src/headers/cod2_platform.h",
        "src/headers/dvar_register.h",
        "src/web/dvar_register.h",
        "src/web/seams/r_init/01.inc",
        "src/web/seams/r_init/02.inc",
        "src/web/seams/r_init/03.inc",
        "src/web/seams/r_init/04.inc",
        "src/web/seams/r_init/05.inc",
        "src/web/seams/r_init/06.inc",
        "src/web/seams/r_init/07.inc"
      ],
      "sources": [
        "src/PC/gfx_d3d/r_dvars.c"
      ]
    },
    {
      "label": "Browser arena game modes",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "9c45e0470c14e64f41235f1af2e383bb8b41e77f",
      "dependencies": [
        "src/PC/ui_mp/ui_main_mp.c",
        "src/headers/cod2_platform.h",
        "src/web/seams/ui_main_mp/01.inc",
        "src/web/seams/ui_main_mp/02.inc",
        "src/web/seams/ui_main_mp/03.inc"
      ],
      "sources": [
        "src/PC/ui_mp/ui_gameinfo_mp.c"
      ]
    },
    {
      "label": "Browser CoD2x map-change callbacks",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/web/seams/sv_ccmds_mp/01.inc",
        "src/web/seams/sv_init_mp/01.inc",
        "src/web/dvar_register.h",
        "src/headers/dvar_register.h",
        "src/PC/game_mp/g_scr_main_mp.c",
        "src/PC/server_mp/cod2x_match.c",
        "src/PC/server_mp/sv_ccmds_mp.c",
        "src/PC/server_mp/sv_init_mp.c",
        "src/PC/server_mp/sv_main_mp.c"
      ],
      "sources": [
        "src/PC/server_mp/cod2x_stop_gametype.h"
      ]
    },
    {
      "label": "Browser world vertex colors",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [
        "src/Mac/DirectX_9/CDirect3DDevice.c",
        "src/Mac/DirectX_9/CDirect3DVertexBuffer.c",
        "src/headers/common_types.h",
        "src/headers/cod2_defs.h",
        "src/headers/cod2_host.h",
        "src/web/seams/CDirect3DDevice/10.inc",
        "src/web/seams/CDirect3DDevice/11.inc",
        "src/web/seams/CDirect3DDevice/13.inc",
        "src/web/texture_state.h",
        "src/web/webgl2_compat.h",
        "src/web/webgl2_compat.c"
      ],
      "sources": [
        "src/PC/gfx_d3d/r_bsp.c"
      ]
    },
    {
      "label": "Browser pixel centers and R32F texture mapping",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "a6543ebc513a647d0b38414defcd02b4bc97f627",
      "dependencies": [
        "src/Mac/DirectX_9/CDirect3DDevice.c",
        "src/PC/gfx_d3d/rb_backend.c",
        "src/PC/gfx_d3d/rb_shade.c",
        "src/PC/gfx_d3d/rb_state.c"
      ],
      "sources": [
        "src/Mac/DirectX_9/MacOpenGLUtils.c"
      ]
    },
    {
      "label": "Browser CoD2x film controls",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "a4bb7b3b49510476d6277d337eb4c51d1e98bac3",
      "dependencies": [
        "src/PC/gfx_d3d/r_cod2x_film.c",
        "src/PC/gfx_d3d/r_init.c",
        "src/PC/gfx_d3d/r_rendercmds.c",
        "src/PC/gfx_d3d/rb_backend.c",
        "src/platform/cod2x_film_gl.h",
        "src/web/cod2x_film.c",
        "src/web/webgl2_compat.c"
      ],
      "sources": [
        "src/PC/gfx_d3d/r_cod2x_film.h"
      ]
    },
    {
      "label": "Browser CoD2x profile and archive selection",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "a4bb7b3b49510476d6277d337eb4c51d1e98bac3",
      "dependencies": [
        "src/PC/qcommon/cod2x_policy.h",
        "src/PC/universal/com_files.c",
        "src/PC/client_mp/cl_parse_mp.c",
        "src/PC/client_mp/cl_main_mp.c",
        "src/PC/qcommon/cod2x_runtime.c",
        "src/headers/cod2_platform.h",
        "src/web/seams/com_files/01.inc",
        "src/web/seams/com_files/02.inc",
        "src/web/seams/com_files/03.inc",
        "src/web/seams/cl_main_mp/01.inc",
        "src/web/seams/cl_main_mp/02.inc",
        "src/web/seams/cl_main_mp/03.inc",
        "src/web/seams/cod2x_runtime/01.inc"
      ],
      "sources": [
        "src/PC/qcommon/cod2x_policy.c"
      ]
    },
    {
      "label": "Browser DX7 light-grid lookup and directional lighting",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "a6543ebc513a647d0b38414defcd02b4bc97f627",
      "dependencies": [
        "src/headers/common_types.h",
        "src/PC/gfx_d3d/r_bsp.c",
        "src/PC/gfx_d3d/r_staticmodelcache.c",
        "src/PC/gfx_d3d/rb_shade.c"
      ],
      "sources": [
        "src/PC/gfx_d3d/rb_light.c",
        "src/PC/gfx_d3d/r_shadowcookie.c"
      ]
    },
    {
      "label": "Browser Gaussian and glow pass construction",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/web/seams/r_rendertarget/01.inc",
        "src/web/seams/r_rendertarget/02.inc",
        "src/headers/cod2_defs.h",
        "src/PC/gfx_d3d/r_rendertarget.c"
      ],
      "sources": [
        "src/PC/gfx_d3d/rb_imagefilter.c"
      ]
    },
    {
      "label": "Browser rotation around an axis",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [
        "src/PC/EffectsCore/FxUtil.c",
        "src/PC/EffectsCore/FxScheduler.c",
        "src/headers/common_types.h"
      ],
      "sources": [
        "src/PC/universal/com_math.c"
      ]
    },
    {
      "label": "Browser visibility-plane caches",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/headers/common_types.h",
        "src/PC/gfx_d3d/r_scene.c"
      ],
      "sources": [
        "src/PC/gfx_d3d/r_dpvs.c"
      ]
    },
    {
      "label": "Browser DX9 outdoor height map",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/web/seams/rb_shade/01.inc",
        "src/web/seams/rb_shade/02.inc",
        "src/web/seams/rb_shade/03.inc",
        "src/web/seams/rb_shade/04.inc",
        "src/web/seams/rb_shade/05.inc",
        "src/web/seams/rb_shade/06.inc",
        "src/PC/gfx_d3d/rb_shade.c",
        "src/PC/universal/com_math.c",
        "src/headers/common_types.h"
      ],
      "sources": [
        "src/PC/gfx_d3d/r_outdoor.c"
      ]
    },
    {
      "label": "Browser program images and automatic texture detail",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/PC/gfx_d3d/r_rendertarget.c",
        "src/PC/gfx_d3d/r_texturemem.c",
        "src/headers/common_types.h",
        "src/headers/cod2_platform.h",
        "src/web/seams/r_rendertarget/01.inc",
        "src/web/seams/r_rendertarget/02.inc"
      ],
      "sources": [
        "src/PC/gfx_d3d/r_image.c"
      ]
    },
    {
      "label": "Browser post-sun and saved-screen image ownership",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/web/seams/r_rendertarget/01.inc",
        "src/web/seams/r_rendertarget/02.inc",
        "src/PC/gfx_d3d/r_image.c",
        "src/headers/common_types.h"
      ],
      "sources": [
        "src/PC/gfx_d3d/r_rendertarget.c"
      ]
    },
    {
      "label": "Browser screen text callbacks, renderer export slots and recording label",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "a4bb7b3b49510476d6277d337eb4c51d1e98bac3",
      "dependencies": [
        "src/PC/gfx_d3d/r_font.c",
        "src/PC/gfx_d3d/r_init.c",
        "src/PC/win32/win_threads.c",
        "src/headers/PC/universal/com_math.h",
        "src/PC/client_mp/cl_scrn_mp.c"
      ],
      "sources": [
        "src/headers/PC/universal/com_math.h"
      ]
    },
    {
      "label": "Browser font drawing uses the typed command submission call",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [
        "src/PC/qcommon/cod2x.h"
      ],
      "sources": [
        "src/PC/gfx_d3d/r_font.c"
      ]
    },
    {
      "label": "Browser static 2D textures",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/headers/cod2_host.h",
        "src/headers/PC/gfx_d3d/gfx_types.h",
        "src/PC/gfx_d3d/r_image_load_common.c",
        "src/PC/gfx_d3d/r_image.c",
        "src/Mac/DirectX_9/CDirect3DDevice.c",
        "src/Mac/DirectX_9/CDirect3DSurface.c",
        "src/Mac/DirectX_9/MacOpenGLUtils.c",
        "src/web/seams/CDirect3DTexture/01.inc",
        "src/web/seams/r_image_load_obj/01.inc",
        "src/web/seams/r_image_load_obj/02.inc",
        "src/web/seams/r_image_load_obj/03.inc",
        "src/web/seams/r_image_load_obj/04.inc",
        "src/web/seams/r_image_load_obj/05.inc",
        "src/web/webgl2_compat.c",
        "src/web/webgl2_compat.h",
        "src/web/texture_state.h"
      ],
      "sources": [
        "src/Mac/DirectX_9/CDirect3DTexture.c",
        "src/PC/gfx_d3d/r_image_load_obj.c"
      ]
    },
    {
      "label": "Browser volume image mip and slice upload dispatch",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [],
      "sources": [
        "src/PC/gfx_d3d/r_image_load_common.c"
      ]
    },
    {
      "label": "Browser CoD2x HUD settings and chat placeholder handling",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [
        "src/PC/qcommon/cod2x.h"
      ],
      "sources": [
        "src/PC/qcommon/cod2x_features.c",
        "src/PC/qcommon/cod2x_features.h"
      ]
    },
    {
      "label": "Browser multiplayer event dispatch",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/common_types.h",
        "src/headers/cod2_platform.h",
        "src/headers/PC/cgame_mp/cg_local.h",
        "src/PC/universal/com_math.c",
        "src/PC/game_mp/g_scr_main_mp.c",
        "src/PC/EffectsCore/Fxexport.c",
        "src/PC/EffectsCore/FxScheduler.c",
        "src/PC/EffectsCore/FxUtil.c"
      ],
      "sources": [
        "src/PC/cgame_mp/cg_event_mp.c"
      ]
    },
    {
      "label": "Browser moving platforms and looped effect dispatch",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "3ee503e041099adea0d1aeefab09edefa2c117b7",
      "dependencies": [
        "src/headers/common_types.h",
        "src/headers/cod2_platform.h",
        "src/headers/PC/cgame_mp/cg_local.h",
        "src/PC/universal/com_math.c",
        "src/PC/game_mp/g_scr_main_mp.c",
        "src/PC/qcommon/msg_mp.c",
        "src/PC/xanim/xanim.c",
        "src/PC/cgame_mp/cg_view_mp.c",
        "src/PC/EffectsCore/Fxexport.c",
        "src/PC/EffectsCore/FxScheduler.c"
      ],
      "sources": [
        "src/PC/cgame_mp/cg_ents_mp.c"
      ]
    },
    {
      "label": "Browser server item movement and attachment points",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [
        "src/PC/universal/com_math.c"
      ],
      "sources": [
        "src/PC/game_mp/g_items_mp.c",
        "src/PC/game_mp/g_utils_mp.c"
      ]
    },
    {
      "label": "Browser graphics device and texture memory",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/Mac/Tools/MacDisplay.c",
        "src/Mac/DirectX_9/CDirect3DDevice.c",
        "src/headers/common_types.h"
      ],
      "sources": [
        "src/Mac/DirectX_9/CDirect3D.c",
        "src/Mac/DirectX_9/CDirect3DVertexShader.c",
        "src/PC/gfx_d3d/r_texturemem.c",
        "src/Mac/DirectX_9/CDirect3DCubeTexture.c",
        "src/Mac/DirectX_9/CDirect3DSurface.c",
        "src/Mac/DirectX_9/CDirect3DVolumeTexture.c",
        "src/web/webgl2_compat.h"
      ]
    },
    {
      "label": "Browser skinned vertices and sprite projection",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [],
      "sources": [
        "src/Mac/DirectX_9/CDirect3DVertexBuffer.c",
        "src/PC/gfx_d3d/rb_tess.c"
      ]
    },
    {
      "label": "Browser player and corpse animation",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [
        "src/PC/cgame_mp/cg_view_mp.c",
        "src/PC/cgame_mp/cg_ents_mp.c"
      ],
      "sources": [
        "src/PC/cgame_mp/cg_players_mp.c",
        "src/PC/cgame_mp/cg_snapshot_mp.c",
        "src/PC/xanim/xanim.c"
      ]
    },
    {
      "label": "Browser mover collision masks",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [],
      "sources": [
        "src/PC/game_mp/g_mover_mp.c"
      ]
    },
    {
      "label": "Browser JPEG capture and texture decoding",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [
        "src/win32/win_jpeg.h",
        "src/PC/jpeg-6/jpeglib.h",
        "src/PC/gfx_d3d/r_screenshot.c"
      ],
      "sources": [
        "src/PC/gfx_d3d/r_jpeg.c",
        "src/win32/win_jpeg.c"
      ]
    },
    {
      "label": "Browser player prediction",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [
        "src/PC/cgame_mp/cg_ents_mp.c"
      ],
      "sources": [
        "src/PC/cgame_mp/cg_predict_mp.c",
        "src/PC/cgame_mp/cg_playerstate_mp.c"
      ]
    },
    {
      "label": "Browser movement and weapon state",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [],
      "sources": [
        "src/PC/bgame/bg_pmove.c",
        "src/PC/bgame/bg_weapons.c",
        "src/PC/bgame/bg_slidemove.c"
      ]
    },
    {
      "label": "Browser revision 7 input from the stable game page",
      "base": "4e9a3b95db6067acfa3ae210f628def2aacda319",
      "reviewed": "8490528e686c514ef171358685c5326e401642a5",
      "dependencies": [
        "src/platform/macos_input_policy.h",
        "src/platform/macos_system.c",
        "src/PC/client_mp/cl_console_mp.c",
        "src/web/shell.html",
        "src/web/game_start.js",
        "src/web/game_page.js",
        "src/web/launcher.css",
        "src/web/touch_controls.js",
        "src/headers/cod2_platform.h",
        "src/headers/dvar_register.h",
        "src/web/dvar_register.h",
        "src/web/seams/linux_input/01.inc",
        "src/web/seams/linux_input/02.inc",
        "src/web/seams/linux_input/03.inc",
        "src/web/seams/linux_input/04.inc",
        "src/web/seams/linux_input/05.inc",
        "src/web/seams/linux_input/06.inc",
        "src/web/seams/linux_input/07.inc",
        "src/web/seams/cl_console_mp/01.inc",
        "src/PC/qcommon/cod2x_text147.h",
        "src/PC/ui_mp/ui_cod2x_menu.h"
      ],
      "sources": [
        "src/unix/linux_input.c"
      ]
    },
    {
      "label": "Browser console toggle and menu keyboard input",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "8490528e686c514ef171358685c5326e401642a5",
      "dependencies": [
        "src/platform/macos_input_policy.h",
        "src/platform/macos_system.c",
        "src/PC/client_mp/cl_console_mp.c",
        "src/web/shell.html",
        "src/web/game_start.js",
        "src/web/game_page.js",
        "src/web/launcher.css",
        "src/web/touch_controls.js",
        "src/headers/cod2_platform.h",
        "src/headers/dvar_register.h",
        "src/web/dvar_register.h",
        "src/web/seams/linux_input/01.inc",
        "src/web/seams/linux_input/02.inc",
        "src/web/seams/linux_input/03.inc",
        "src/web/seams/linux_input/04.inc",
        "src/web/seams/linux_input/05.inc",
        "src/web/seams/linux_input/06.inc",
        "src/web/seams/linux_input/07.inc",
        "src/web/seams/cl_console_mp/01.inc"
      ],
      "sources": [
        "src/PC/client_mp/cl_keys_mp.c",
        "src/unix/linux_input.c"
      ]
    },
    {
      "label": "Browser console viewport height",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [],
      "sources": [
        "src/PC/client_mp/screen_placement_mp.c"
      ]
    },
    {
      "label": "Browser multiplayer compass markers",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h"
      ],
      "sources": [
        "src/PC/cgame_mp/cg_compassfriendlies_mp.c"
      ]
    },
    {
      "label": "Browser multiplayer scoreboard",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h"
      ],
      "sources": [
        "src/PC/cgame_mp/cg_scoreboard_mp.c"
      ]
    },
    {
      "label": "Browser renderer commands and sun settings",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "a4bb7b3b49510476d6277d337eb4c51d1e98bac3",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/headers/dvar_register.h",
        "src/web/dvar_register.h",
        "src/web/seams/r_sky/01.inc",
        "src/PC/universal/dvar.c",
        "src/stubs/link_stubs.c",
        "src/PC/gfx_d3d/r_material.c",
        "src/PC/gfx_d3d/r_staticmodelcache.c"
      ],
      "sources": [
        "src/PC/gfx_d3d/r_cmds.c",
        "src/PC/gfx_d3d/r_sky.c"
      ]
    },
    {
      "label": "Browser sun sprites and flares",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/headers/common_types.h",
        "src/PC/gfx_d3d/r_sky.c",
        "src/PC/gfx_d3d/rb_backend.c",
        "src/PC/gfx_d3d/rb_state.c",
        "src/Mac/DirectX_9/CDirect3DDevice.c",
        "src/Mac/DirectX_9/MacOpenGLUtils.c",
        "src/web/seams/CDirect3DDevice/10.inc",
        "src/web/webgl2_compat.c"
      ],
      "sources": [
        "src/PC/gfx_d3d/rb_sky.c"
      ]
    },
    {
      "label": "Browser shared registration declarations",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "a4bb7b3b49510476d6277d337eb4c51d1e98bac3",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/headers/dvar_register.h",
        "src/web/dvar_register.h",
        "src/PC/universal/dvar.c",
        "src/stubs/link_stubs.c",
        "src/web/seams/bg_jump/01.inc",
        "src/web/seams/bg_mantle/01.inc",
        "src/web/seams/cl_input/01.inc",
        "src/web/seams/sv_game_mp/01.inc"
      ],
      "sources": [
        "src/Mac/Main/mac_input.c",
        "src/PC/bgame/bg_jump.c",
        "src/PC/bgame/bg_mantle.c",
        "src/PC/client_mp/cl_input.c",
        "src/PC/server_mp/sv_game_mp.c"
      ]
    },
    {
      "label": "Browser language selection",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "a4bb7b3b49510476d6277d337eb4c51d1e98bac3",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/headers/dvar_register.h",
        "src/web/dvar_register.h",
        "src/PC/universal/dvar.c",
        "src/stubs/link_stubs.c",
        "src/web/seams/stringed_hooks/01.inc",
        "src/PC/ui/ui_shared_obj.c"
      ],
      "sources": [
        "src/PC/stringed/stringed_hooks.c"
      ]
    },
    {
      "label": "Browser game memory reservation",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "a4bb7b3b49510476d6277d337eb4c51d1e98bac3",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/headers/dvar_register.h",
        "src/web/dvar_register.h",
        "src/PC/universal/dvar.c",
        "src/stubs/link_stubs.c",
        "src/web/seams/com_memory/01.inc"
      ],
      "sources": [
        "src/PC/universal/com_memory.c"
      ]
    },
    {
      "label": "Browser local automatic recordings",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/PC/client_mp/cl_main_mp.c",
        "src/PC/qcommon/cod2x_demo.h",
        "src/headers/cod2_feature_config.h"
      ],
      "sources": [
        "src/PC/qcommon/cod2x_demo.c"
      ]
    },
    {
      "label": "Browser dvar declarations",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "a4bb7b3b49510476d6277d337eb4c51d1e98bac3",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/headers/dvar_register.h",
        "src/web/seams/sv_ccmds_mp/01.inc",
        "src/PC/server_mp/cod2x_stop_gametype.h",
        "src/PC/universal/dvar.c",
        "src/web/dvar_register.h"
      ],
      "sources": [
        "src/PC/server_mp/sv_ccmds_mp.c"
      ]
    },
    {
      "label": "Browser offhand HUD opacity",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "a4bb7b3b49510476d6277d337eb4c51d1e98bac3",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/PC/cgame_mp/cg_newDraw_mp.c",
        "src/PC/universal/dvar.c"
      ],
      "sources": [
        "src/PC/cgame_mp/offhandweapons_mp.c"
      ]
    },
    {
      "label": "Browser server list and cached flags",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "a4bb7b3b49510476d6277d337eb4c51d1e98bac3",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/headers/cod2_feature_config.h",
        "src/PC/client_mp/cl_ui_pc_mp.c",
        "src/PC/ui_mp/ui_main_mp.c",
        "src/PC/universal/dvar.c",
        "src/web/seams/cl_main_pc_mp/01.inc",
        "src/web/seams/cl_main_pc_mp/02.inc",
        "src/web/seams/ui_main_mp/03.inc",
        "src/PC/client_mp/cl_main_mp.c",
        "src/web/seams/cl_main_mp/01.inc",
        "src/web/seams/cl_main_mp/02.inc",
        "src/web/seams/cl_main_mp/03.inc"
      ],
      "sources": [
        "src/PC/client_mp/cl_main_pc_mp.c",
        "src/PC/client_mp/cl_ui_mp.c",
        "src/headers/cod2_defs.h"
      ]
    },
    {
      "label": "Browser menu macro expansion",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "edbdd1cf303d6e6e5554c84c2a91526b8d8f0f0a",
      "dependencies": [
        "src/headers/cod2_platform.h",
        "src/PC/botlib/l_script.c",
        "src/PC/botlib/l_memory.c"
      ],
      "sources": [
        "src/PC/botlib/l_precomp.c"
      ]
    },
    {
      "label": "Browser function declarations",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "3ee503e041099adea0d1aeefab09edefa2c117b7",
      "dependencies": [],
      "sources": [
        "src/PC/qcommon/msg_mp.c",
        "src/PC/script/scr_animtree.c",
        "src/headers/PC/script/scr_funcs.h",
        "src/Mac/DirectX_9/CColorConverter.c",
        "src/Mac/Main/mac_syscon.c",
        "src/Mac/Tools/MacDisplay.c",
        "src/Mac/Tools/MacMSS_Object.c",
        "src/Mac/Tools/MacTools.c",
        "src/PC/win32/win_shared.c",
        "src/headers/PC/bgame/bg_funcs.h",
        "src/imports/agl.h",
        "src/imports/corefoundation.h",
        "src/imports/libc.h",
        "src/imports/opengl.h",
        "src/stubs/audio_stubs.c",
        "src/stubs/corefoundation_stubs.c",
        "src/stubs/macos_compat.c",
        "src/web/wasm_aliases.c"
      ]
    },
    {
      "label": "Browser CoD2x client controls, identity and match host",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "2a31c8548d18907642151566a4d35314867fed41",
      "dependencies": [
        "src/web/seams/cod2x_runtime/01.inc",
        "src/PC/cgame_mp/cg_cod2x_spectator.c",
        "src/web/seams/linux_input/01.inc",
        "src/web/seams/linux_input/02.inc",
        "src/PC/cgame_mp/cg_view_mp.c",
        "src/PC/client_mp/cl_input.c",
        "src/PC/game_mp/g_cmds_mp.c",
        "src/PC/game_mp/g_weapon_mp.c",
        "src/PC/qcommon/cod2x_features.c",
        "src/PC/qcommon/cod2x_features.h",
        "src/PC/server_mp/sv_main_mp.c"
      ],
      "sources": [
        "src/PC/bgame/bg_animation_mp.c",
        "src/PC/bgame/cod2x_animation.h",
        "src/PC/cgame_mp/cg_weapons.c",
        "src/PC/client_mp/cl_main_mp.c",
        "src/PC/game_mp/g_client_script_cmd_mp.c",
        "src/PC/game_mp/g_cod2x_wallbang.h",
        "src/PC/game_mp/g_main_mp.c",
        "src/PC/game_mp/g_scr_main_mp.c",
        "src/PC/gfx_d3d/r_staticmodelcache.c",
        "src/PC/qcommon/cmd.c",
        "src/PC/qcommon/cod2x.h",
        "src/PC/qcommon/cod2x_pose.c",
        "src/PC/qcommon/cod2x_runtime.c",
        "src/PC/qcommon/net_chan_mp.c",
        "src/PC/server_mp/cod2x_client_identity.h",
        "src/PC/server_mp/cod2x_host_protocol.h",
        "src/PC/server_mp/cod2x_server.c",
        "src/PC/server_mp/cod2x_server.h",
        "src/PC/server_mp/sv_client_mp.c",
        "src/PC/server_mp/sv_init_mp.c",
        "src/PC/cgame_mp/cg_cod2x_radar.c",
        "src/PC/cgame_mp/cg_cod2x_spectator.h",
        "src/PC/qcommon/cdkey_hash.h",
        "src/PC/qcommon/cod2x_identity.c"
      ]
    },
    {
      "label": "Browser match summaries",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "3ee503e041099adea0d1aeefab09edefa2c117b7",
      "dependencies": [
        "src/web/match_history.c",
        "src/web/seams/common/10.inc",
        "src/headers/cod2_host.h",
        "src/PC/client_mp/cl_main_mp.c"
      ],
      "sources": [
        "src/PC/client_mp/cl_parse_mp.c",
        "src/PC/qcommon/frame_activity.h",
        "src/PC/qcommon/match_summary.c",
        "src/PC/qcommon/match_summary.h",
        "src/PC/qcommon/common.c"
      ]
    },
    {
      "label": "Browser last minute of a game",
      "base": "80d4c83f5cbe397e5587920f5703c61376dc0736",
      "reviewed": "3ee503e041099adea0d1aeefab09edefa2c117b7",
      "dependencies": [
        "src/web/last_minute.c",
        "src/PC/qcommon/last_minute.c",
        "src/PC/qcommon/last_minute.h",
        "src/PC/qcommon/common.c"
      ],
      "sources": [
        "src/PC/qcommon/match_summary.c",
        "src/headers/cod2_host.h"
      ]
    },
    {
      "label": "Browser recording player",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "3ee503e041099adea0d1aeefab09edefa2c117b7",
      "dependencies": [
        "src/headers/cod2_host.h",
        "src/web/seams/cl_demo_seek/01.inc",
        "src/web/seams/cl_main_mp/01.inc",
        "src/web/seams/linux_input/01.inc",
        "src/web/seams/linux_input/02.inc",
        "src/PC/cgame_mp/cg_players_mp.c",
        "src/PC/client_mp/cl_demo_seek.c",
        "src/PC/client_mp/cl_demo_seek.h",
        "src/PC/client_mp/cl_keys_mp.c",
        "src/PC/client_mp/cl_main_mp.c",
        "src/PC/qcommon/common.c"
      ],
      "sources": [
        "src/PC/cgame_mp/cg_demo_bar.c",
        "src/PC/cgame_mp/cg_demo_bar.h",
        "src/PC/cgame_mp/cg_draw_mp.c",
        "src/PC/client_mp/cl_cgame_mp.c",
        "src/PC/gfx_d3d/r_scene.c",
        "src/PC/qcommon/demo_facts.c"
      ]
    },
    {
      "label": "Browser render scale",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "fe129bf268090425f6a6902bae9405d86ed30538",
      "dependencies": [
        "src/web/seams/r_rendertarget/03.inc",
        "src/web/seams/rb_backend/01.inc",
        "src/web/seams/r_init/01.inc",
        "src/web/seams/r_init/05.inc",
        "src/web/seams/r_init/06.inc",
        "src/PC/gfx_d3d/r_dvars.c",
        "src/PC/gfx_d3d/r_rendertarget.c",
        "src/PC/gfx_d3d/rb_backend.c",
        "src/PC/gfx_d3d/rb_imagefilter.c"
      ],
      "sources": [
        "src/PC/gfx_d3d/rb_state.c",
        "src/headers/cod2_platform.h",
        "src/web/webgl2_compat.c"
      ]
    },
    {
      "label": "Browser fixed drawing programs",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [
        "src/web/webgl2_compat.c"
      ],
      "sources": [
        "src/Mac/DirectX_9/D3DXShader.c"
      ]
    },
    {
      "label": "Browser script compiler and script memory",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [],
      "sources": [
        "src/PC/script/scr_compiler.c",
        "src/PC/script/scr_memorytree.c",
        "src/PC/script/scr_parser.c",
        "src/PC/script/scr_stringlist.c",
        "src/PC/script/scr_yacc.c",
        "src/PC/script/yyparse_impl.h"
      ]
    },
    {
      "label": "Browser corrections the Mac and Windows builds already had",
      "base": "9acb33f78b713491d7a1572e1ae179ba659086a5",
      "reviewed": "1f04bbda97463fe97efe56e1e9c05a166682a0ef",
      "dependencies": [],
      "sources": [
        "src/PC/EffectsCore/FxArchive.c",
        "src/PC/EffectsCore/FxMemMgr.c",
        "src/PC/EffectsCore/FxSystem.c",
        "src/PC/EffectsCore/FxUtil.c",
        "src/PC/EffectsCore/fx_memory.h",
        "src/PC/cgame_mp/cg_consolecmds_mp.c",
        "src/PC/cgame_mp/cg_drawtools_mp.c",
        "src/PC/cgame_mp/cg_localents_mp.c",
        "src/PC/cgame_mp/cg_registergraphics_new.c",
        "src/PC/client_mp/cl_cin_mp.c",
        "src/PC/client_mp/cl_net_chan_mp.c",
        "src/PC/game/g_load_utils.c",
        "src/PC/game_mp/g_client_mp.c",
        "src/PC/game_mp/g_missile_mp.c",
        "src/PC/game_mp/g_svcmds_mp.c",
        "src/PC/game_mp/g_trigger_mp.c",
        "src/PC/gfx_d3d/r_font_load_obj.c",
        "src/PC/gfx_d3d/r_light.c",
        "src/PC/gfx_d3d/r_light_load_obj.c",
        "src/PC/gfx_d3d/r_marks.c",
        "src/PC/gfx_d3d/r_material_disk.h",
        "src/PC/gfx_d3d/r_specularityimage.c",
        "src/PC/gfx_d3d/r_staticmodel_load_obj.c",
        "src/PC/gfx_d3d/r_utils.c",
        "src/PC/gfx_d3d/r_water.c",
        "src/PC/gfx_d3d/r_water_load_obj.c",
        "src/PC/gfx_d3d/rb_debug.c",
        "src/PC/gfx_d3d/rb_fog.c",
        "src/PC/qcommon/buildNumber_mp.c",
        "src/PC/qcommon/cm_load.c",
        "src/PC/qcommon/cod2x_text.c",
        "src/PC/qcommon/dobj_management.c",
        "src/PC/qcommon/statmonitor.c",
        "src/PC/server_mp/sv_net_chan_mp.c",
        "src/PC/xanim/xmodel.c",
        "src/PC/server_mp/sv_world_mp.c",
        "src/PC/ui_mp/ui_atoms.c",
        "src/PC/universal/com_shared.c",
        "src/PC/universal/com_sndalias.c",
        "src/PC/universal/surfaceflags.c",
        "src/PC/win32/cinematics.c",
        "src/headers/PC/EffectsCore/fx_public.h",
        "src/headers/PC/gfx_d3d/gfx_types.h",
        "src/stubs/link_stubs.c"
      ]
    }
  ],
  "native_entries": [
    {
      "id": "Mac OpenGL decal depth bias",
      "source": "src/Mac/DirectX_9/lp64_device_render_state.inc",
      "platforms": ["macOS"]
    },
    {
      "id": "Startup message fallback",
      "platforms": ["macOS", "Linux"],
      "source": "src/PC/win32/win_localize.c"
    },
    {
      "id": "Server links during startup",
      "platforms": ["macOS"],
      "source": "src/platform/cod2x_native_macos.m"
    },
    {
      "id": "Mixer lock contention",
      "source": "src/platform/macos_audio.c",
      "platforms": ["macOS", "Windows"]
    }
  ],
  "entries": [
    {"id": "Voice monitoring (issue 5)", "source": "src/PC/win32/win_voice.c"},
    {"id": "Touch look and chat entry", "source": "src/web/seams/linux_input/01.inc"},
    {"id": "Touch viewport while full screen is pending", "source": "src/web/seams/r_init/01.inc"},
    {"id": "Browser brightness table", "source": "src/web/seams/r_init/04.inc"},
    {"id": "Chat input while the phone keyboard is open", "source": "src/web/seams/linux_input/07.inc"},
    {"id": "Complete paths when visiting directory entries", "source": "src/Mac/Tools/MacFiles.c"},
    {"id": "Room for a folder separator and item", "source": "src/Mac/Tools/MacFolders.c"},
    {"id": "First player on a direct start", "source": "src/PC/qcommon/com_playerprofile.c"},
    {"id": "Full path to the server ban file", "source": "src/PC/server_mp/cod2x_server.c"},
    {"id": "Search directory path storage", "source": "src/headers/PC/universal/com_types.h"},
    {"id": "Archive and native temporary download path storage", "source": "src/headers/cod2_defs.h"},
    {"id": "Settings and temporary save paths", "source": "src/web/seams/com_files/03.inc"},
    {"id": "Effect attachment orientation", "source": "src/PC/EffectsCore/FxPrimitives.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/EffectsCore/FxPrimitives.c.o"]},
    {"id": "Effect flag terminator", "source": "src/PC/EffectsCore/FxTemplate.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/EffectsCore/FxTemplate.c.o"]},
    {"id": "Weapon parser result and file header check", "source": "src/PC/bgame/bg_weapons_load_obj.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/bgame/bg_weapons_load_obj.c.o"]},
    {"id": "Client setting registration", "source": "src/PC/cgame_mp/cg_main_mp.c"},
    {"id": "HUD setting registration", "source": "src/PC/cgame_mp/cg_newDraw_mp.c"},
    {"id": "Offhand setting registration", "source": "src/PC/cgame_mp/offhandweapons_mp.c"},
    {"id": "Console completion and thread query", "source": "src/PC/client_mp/cl_console_mp.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/client_mp/cl_console_mp.c.o"]},
    {"id": "Server cache lengths", "source": "src/PC/client_mp/cl_ui_pc_mp.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/client_mp/cl_ui_pc_mp.c.o"]},
    {"id": "Retail key editor registration", "source": "src/PC/client_mp/cl_ui_mp.c"},
    {"id": "Screen text and thread query", "source": "src/PC/client_mp/cl_scrn_mp.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/client_mp/cl_scrn_mp.c.o"]},
    {"id": "Client script field callbacks", "source": "src/PC/game_mp/g_client_fields_mp.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/game_mp/g_client_fields_mp.c.o"]},
    {"id": "Player script method results and weapon comparison declaration", "source": "src/PC/game_mp/g_client_script_cmd_mp.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/game_mp/g_client_script_cmd_mp.c.o"]},
    {"id": "Model control tags and mounted gun floor placement (server)", "source": "src/PC/game_mp/g_misc_mp.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/game_mp/g_misc_mp.c.o"]},
    {"id": "Script builtin results", "source": "src/PC/game_mp/g_scr_main_mp.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/game_mp/g_scr_main_mp.c.o"]},
    {"id": "Map tree and model flags declarations", "source": "src/PC/gfx_d3d/r_bsp_load_obj.c"},
    {"id": "Graphics device release", "source": "src/PC/gfx_d3d/r_init.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/gfx_d3d/r_init.c.o"]},
    {"id": "Material resource release", "source": "src/PC/gfx_d3d/r_material.c"},
    {"id": "Shader constant table release", "source": "src/PC/gfx_d3d/r_material_load_obj.c"},
    {"id": "Model enumeration callback", "source": "src/PC/gfx_d3d/r_model.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/gfx_d3d/r_model.c.o"]},
    {"id": "Static buffer unlock", "source": "src/PC/gfx_d3d/r_staticmodelcache.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/gfx_d3d/r_staticmodelcache.c.o"]},
    {"id": "Surface buffer release", "source": "src/PC/gfx_d3d/r_xsurface_optimize.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/gfx_d3d/r_xsurface_optimize.c.o"]},
    {"id": "Engine error predicate", "source": "src/PC/qcommon/common.c", "objects": ["CMakeFiles/cod2_linux.dir/src/PC/qcommon/common.c.o", "CMakeFiles/cod2_lnxded.dir/src/PC/qcommon/common.c.o"]},
    {"id": "Console setting types", "source": "src/PC/qcommon/dvar_cmds.c"},
    {"id": "Server record layout and trace lines", "source": "src/headers/PC/server_mp/sv_types.h"},
    {"id": "The player's settings while a recording plays", "source": "src/PC/client_mp/cl_demo_seek.c"},
    {"id": "The player's settings while a recording plays, declarations", "source": "src/PC/client_mp/cl_demo_seek.h"},
    {"id": "Recording cameras", "source": "src/PC/cgame_mp/cg_demo_camera.c"},
    {"id": "Recording cameras, declarations", "source": "src/PC/cgame_mp/cg_demo_camera.h"},
    {"id": "Message character cleanup", "source": "src/PC/qcommon/msg_mp.c"},
    {"id": "Script source loading", "source": "src/PC/script/scr_main.c"},
    {"id": "Server initialization types", "source": "src/PC/server_mp/sv_init_mp.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/server_mp/sv_init_mp.c.o"]},
    {"id": "Snapshot client record stride", "source": "src/PC/server_mp/sv_snapshot_mp.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/server_mp/sv_snapshot_mp.c.o"]},
    {"id": "Game script callback declarations", "source": "src/headers/PC/game_mp/g_funcs.h"},
    {"id": "Script initializer declaration", "source": "src/headers/PC/script/scr_funcs.h"},
    {"id": "Renderer text export types", "source": "src/headers/PC/universal/com_math.h"},

    {
      "id": "Original 1.3 chat background",
      "source": "src/PC/cgame_mp/cg_draw_mp.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/cgame_mp/cg_draw_mp.c.o"]
    },
    {
      "id": "Query allocation",
      "source": "src/Mac/DirectX_9/CDirect3DDevice.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/Mac/DirectX_9/CDirect3DDevice.c.o"]
    },
    {
      "id": "Clipboard byte",
      "source": "src/PC/client_mp/cl_keys_mp.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/client_mp/cl_keys_mp.c.o"]
    },
    {
      "id": "Screenshot queue",
      "source": "src/PC/gfx_d3d/r_screenshot.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/gfx_d3d/r_screenshot.c.o"]
    },
    {
      "id": "Favorite selection",
      "source": "src/PC/ui_mp/ui_main_mp.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/ui_mp/ui_main_mp.c.o"]
    },
    {
      "id": "Fatal exit status",
      "source": "src/Mac/Main/mac_main.c",
      "objects": [
        "CMakeFiles/cod2_linux.dir/src/Mac/Main/mac_main.c.o",
        "CMakeFiles/cod2_lnxded.dir/src/Mac/Main/mac_main.c.o"
      ]
    },
    {"id": "Specularity prototype", "source": "src/PC/gfx_d3d/r_image_load_obj.c"},
    {"id": "Map loader prototypes", "source": "src/PC/gfx_d3d/r_loadworld_new.c"},
    {
      "id": "Directory size split",
      "source": "src/Mac/Tools/MacWin32.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/Mac/Tools/MacWin32.c.o"]
    },
    {
      "id": "Thread locals after a wait and archive lifetime",
      "source": "src/PC/script/scr_vm.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/script/scr_vm.c.o"]
    },
    {
      "id": "Network input checks",
      "source": "src/PC/qcommon/net_hardening.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/qcommon/net_hardening.c.o"]
    },
    {"id": "Network check declarations", "source": "src/PC/qcommon/net_hardening.h"},
    {"id": "Download file creation", "source": "src/PC/qcommon/com_fileaccess.c"},
    {"id": "Download file creation declarations", "source": "src/PC/qcommon/com_fileaccess.h"},
    {
      "id": "Client download names",
      "source": "src/PC/client_mp/cl_parse_mp.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/client_mp/cl_parse_mp.c.o"]
    },
    {
      "id": "Systeminfo pair bounds",
      "source": "src/PC/universal/q_shared.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/universal/q_shared.c.o"]
    },
    {
      "id": "Queries and acknowledgements",
      "source": "src/PC/server_mp/sv_main_mp.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/server_mp/sv_main_mp.c.o"]
    },
    {
      "id": "Automatic download setting",
      "source": "src/PC/cgame_mp/cg_servercmds_mp.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/cgame_mp/cg_servercmds_mp.c.o"]
    },
    {
      "id": "Server client input",
      "source": "src/PC/server_mp/sv_client_mp.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/server_mp/sv_client_mp.c.o"]
    },
    {
      "id": "Constant-time rcon",
      "source": "src/PC/server_mp/sv_main_pc_mp.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/server_mp/sv_main_pc_mp.c.o"]
    },
    {
      "id": "Map lump bounds",
      "source": "src/PC/qcommon/com_bsp_load_obj.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/qcommon/com_bsp_load_obj.c.o"]
    },
    {
      "id": "Static model text",
      "source": "src/PC/qcommon/cm_staticmodel_load_obj.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/qcommon/cm_staticmodel_load_obj.c.o"]
    },
    {
      "id": "Mover times",
      "source": "src/PC/game_mp/g_scr_mover_mp.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/game_mp/g_scr_mover_mp.c.o"]
    },
    {
      "id": "Zero-length trajectories",
      "source": "src/PC/bgame/bg_misc.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/bgame/bg_misc.c.o"]
    },
    {
      "id": "printentities needs cheats",
      "source": "src/PC/game_mp/g_cmds_mp.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/game_mp/g_cmds_mp.c.o"]
    },
    {
      "id": "Hud enum error bound",
      "source": "src/PC/game_mp/g_hudelem_mp.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/game_mp/g_hudelem_mp.c.o"]
    },
    {
      "id": "Animtree name bound",
      "source": "src/PC/script/scr_animtree.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/script/scr_animtree.c.o"]
    },
    {
      "id": "Field file name bound",
      "source": "src/PC/script/scr_variable.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/script/scr_variable.c.o"]
    },
    {
      "id": "Effect file name bound",
      "source": "src/PC/EffectsCore/FxScheduler_load_obj.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/EffectsCore/FxScheduler_load_obj.c.o"]
    },
    {
      "id": "String file name bound",
      "source": "src/PC/stringed/stringed_interface.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/stringed/stringed_interface.c.o"]
    },
    {
      "id": "Accuracy graph name bound",
      "source": "src/PC/game/g_weapon_load_obj.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/game/g_weapon_load_obj.c.o"]
    },
    {"id": "Queued vote text", "source": "src/PC/game_mp/g_main_mp.c"},
    {"id": "Client config and subtitle text", "source": "src/PC/client_mp/cl_cgame_mp.c"},
    {"id": "Item mask and model paths", "source": "src/PC/cgame_mp/cg_weapons.c"},
    {"id": "Shellshock paths", "source": "src/PC/cgame_mp/cg_shellshock.c"},
    {"id": "Map base name bound", "source": "src/PC/qcommon/files.c"},
    {"id": "Finished download that cannot be saved", "source": "src/headers/PC/qcommon/qcommon_funcs.h"},
    {"id": "Arena name bound", "source": "src/PC/ui_mp/ui_gameinfo_mp.c"},
    {"id": "Impact effect diagnostics", "source": "src/PC/cgame/cg_effects_load_obj.c"},
    {"id": "Model detail names", "source": "src/PC/xanim/xmodel_load_obj.c"},
    {"id": "Surface material names", "source": "src/PC/gfx_d3d/r_model_load_obj.c"},
    {"id": "Localized message bounds", "source": "src/PC/stringed/stringed_hooks.c"},
    {"id": "String table line bounds", "source": "src/PC/stringed/stringed_ingame.c"},
    {"id": "Menu precompiler bounds", "source": "src/PC/botlib/l_precomp.c"},
    {"id": "Menu file names", "source": "src/PC/botlib/l_script.c"},
    {"id": "Sound alias file names", "source": "src/PC/universal/com_sndalias_load_obj.c"},
    {"id": "Names shown in error and loading text", "source": "src/PC/cgame_mp/cg_info_mp.c"},
    {"id": "Demo name in its error", "source": "src/PC/client_mp/cl_main_mp.c"},
    {"id": "Game-type menu names", "source": "src/PC/ui_mp/ui_shared_mp.c"},
    {"id": "Server list request", "source": "src/PC/client_mp/cl_main_pc_mp.c"},
    {"id": "Directory name alias", "source": "src/Mac/Main/mac_common.c"},
    {"id": "DPVS cell declaration", "source": "src/PC/gfx_d3d/r_dpvs.c"},
    {"id": "Vertex color block", "source": "src/PC/gfx_d3d/rb_shade.c"},
    {"id": "Depth target predicate", "source": "src/PC/gfx_d3d/rb_state.c"},
    {"id": "File handles and removal", "source": "src/PC/universal/com_files.c"},
    {"id": "Hit location table shorter than its header", "source": "src/PC/game_mp/g_combat_mp.c"},
    {
      "id": "Mounted gun floor placement (client)",
      "source": "src/PC/cgame_mp/cg_players_mp.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/cgame_mp/cg_players_mp.c.o"]
    },
    {"id": "Damaged archives", "source": "src/PC/zlib/unzip.c"},
    {"id": "Table sizes in mods, animation notes", "source": "src/PC/xanim/xanim.c"},
    {"id": "Table sizes in mods, animation script", "source": "src/PC/bgame/bg_animation_mp.c"},
    {"id": "Sound global expression", "source": "src/PC/win32/snd_driver.c"},
    {"id": "Ban-list symbol spelling and script parser counter size", "source": "src/blobs/bss.c"},
    {"id": "Image filter pass limit", "source": "src/PC/gfx_d3d/rb_imagefilter.c"},
    {"id": "Voice encoder switches", "source": "src/PC/groupvoice/encode.c"},
    {"id": "Movie folder listing", "source": "src/PC/qcommon/cod2x_policy.c"},
    {"id": "Maps referenced by a non-pure CoD2x server", "source": "src/PC/qcommon/cod2x_policy.h"},
    {"id": "Void shader helpers", "source": "src/Mac/DirectX_9/CDirect3DPixelShader.c"},
    {"id": "Void video card helper", "source": "src/Mac/Main/mac_configure.c"},
    {"id": "Void preferences writer", "source": "src/Mac/Tools/MacPreferences.c"},
    {"id": "Unused entity attachment mask", "source": "src/PC/game_mp/g_utils_mp.c"},
    {"id": "Socket option buffer type", "source": "src/PC/win32/win_net.c"},
    {"id": "More player slots during a match", "source": "src/PC/universal/dvar.c"},
    {"id": "More player slots during a match, restart", "source": "src/PC/server_mp/sv_ccmds_mp.c"},
    {"id": "Effects nested without end", "source": "src/PC/EffectsCore/GenericParser2.c"},
    {"id": "Effects nested without end, effects that name each other", "source": "src/PC/EffectsCore/FxScheduler.c"},
    {"id": "Zero compression links", "source": "src/PC/qcommon/huffman.c"},
    {"id": "Outside web page request, the opening call", "source": "src/unix/linux_common.c"},
    {"id": "Outside web page request, the older Windows build", "source": "src/win32/win32_stubs.c"},
    {"id": "Damaged model and animation files", "source": "src/PC/xanim/xanim_load_obj.c"},
    {"id": "Damaged maps, text that ends within quotes", "source": "src/PC/universal/q_parse.c"},
    {"id": "Damaged image files", "source": "src/PC/gfx_d3d/r_image_wavelet.c"},
    {"id": "Image levels a texture lacks", "source": "src/PC/gfx_d3d/r_image_load_common.c"},
    {"id": "Numbers from a server, entities and players", "source": "src/PC/cgame_mp/cg_ents_mp.c"},
    {"id": "Numbers from a server, snapshots", "source": "src/PC/cgame_mp/cg_snapshot_mp.c"},
    {"id": "Numbers from a server, events", "source": "src/PC/cgame_mp/cg_event_mp.c"},
    {"id": "Two bones of one name", "source": "src/PC/xanim/dobj.c"},
    {"id": "Jumping in a recording, effects", "source": "src/PC/EffectsCore/Fxexport.c"},
    {"id": "Jumping in a recording, marks", "source": "src/PC/cgame_mp/cg_marks_mp.c"},
    {"id": "Jumping in a recording, frames that are not drawn", "source": "src/PC/cgame_mp/cg_view_mp.c"},
    {"id": "Jumping in a recording, scene", "source": "src/PC/gfx_d3d/r_scene.c"},
    {"id": "What a recording says about its players, reader", "source": "src/PC/qcommon/demo_facts.c"},
    {"id": "What a recording says about its players, lists", "source": "src/PC/qcommon/demo_facts.h"},
    {"id": "Recording control bar, HUD elements", "source": "src/PC/cgame_mp/cg_hudelem_mp.c"},
    {"id": "Recording control bar and cameras, mouse", "source": "src/PC/client_mp/cl_input.c"},
    {"id": "Recording playback, sound", "source": "src/PC/snd.c"},
    {"id": "Menu files with mistakes, loader", "source": "src/PC/ui/ui_shared_obj.c"},
    {"id": "Menu files with mistakes, items", "source": "src/PC/ui/ui_utils.c"},
    {"id": "Outside web page request, the question", "source": "src/PC/client_mp/cl_web_question.c"},
    {"id": "Drawing command length", "source": "src/PC/gfx_d3d/r_rendercmds.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/gfx_d3d/r_rendercmds.c.o"]},
    {"id": "One declaration for caller and definition, texture formats", "source": "src/Mac/DirectX_9/MacOpenGLUtils.c", "objects": ["CMakeFiles/cod2_objs.dir/src/Mac/DirectX_9/MacOpenGLUtils.c.o"]},
    {"id": "One declaration for caller and definition, display", "source": "src/Mac/Tools/MacDisplay.c"},
    {"id": "One declaration for caller and definition, spawning", "source": "src/PC/game_mp/g_spawn_mp.c"},
    {"id": "One declaration for caller and definition, renderer", "source": "src/PC/gfx_d3d/rb_backend.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/gfx_d3d/rb_backend.c.o"]},
    {"id": "One declaration for caller and definition, server game", "source": "src/PC/server_mp/sv_game_mp.c", "objects": ["CMakeFiles/cod2_objs.dir/src/PC/server_mp/sv_game_mp.c.o"]},
    {"id": "One declaration for caller and definition, sound aliases", "source": "src/PC/universal/com_sndalias.c"},
    {"id": "One declaration for caller and definition, Apple's functions", "source": "src/stubs/carbon_stubs.c"},
    {"id": "One declaration for caller and definition, Apple's types", "source": "src/stubs/carbon_stubs.h"}
  ]
}
```

## Native frame waits

Capped Mac and Linux clients measure how late sleeps return and reserve a
short spin at the end of the frame. They return to input and packet processing
between waits of at most half a millisecond. An isolated late wake does not
raise the estimate, and the reserve is limited to half the available wait.
Mac and Linux aim at the half-millisecond boundary where the game clock
rounds up. On Mac the final spin allowance is capped at 50 microseconds.

Windows clients keep the 0.6.3 loop. They check the multimedia clock on
each pass through the event loop and yield with `NET_Sleep(0)` while time
remains. On Windows 10, sleeping on a high-resolution timer between clock
reads made frame intervals less even. The integer frame budget, competitive limit,
simulation clock and command packet schedule are unchanged.

## Browser review of menu replies and packet fields

At `3ee503e04` the two WebAssembly editions use the same opening script
and byte copies as the native ports. The menu fixture decodes the reliable
commands in order before the first paint. The frame wait in `common.c`,
the clock conversion in `win_shared.c` and the Mach sleep in
`macos_system.c` are native only. The browser continues to use its host
clock and input loop. The inactive i386 implementations stay as they were.

## Unaligned message fields

A packet can put a two- or four-byte field directly after a single byte.
The message reader and writer copy the bytes without assuming alignment.
The field widths, signed values and wire bytes stay the same.

## Script menu replies during a join

When the connected server opens a menu, its opening script can send a
single-token response in the current frame. The client adds it after any
outstanding reliable messages and writes the packet before painting. This
keeps slow drawing out of the server's reply deadline. Other console
commands, waits, close scripts and responses that need console parsing
keep their normal order and timing. Demo playback sends no early reply.

## Large downloads

The multiplayer download screen uses wide products for the percentage,
the fraction of a gigabyte and the estimated time left on every platform.
The stock percentage wrapped at just over 20 MiB. At 136.21 of 169.84 MiB
a native client showed 7% instead of 80%. The browser already used a wide
percentage. The byte counts, units and rounding rules are unchanged.

The download screen keeps the copied byte count visible when the server
pauses. After five seconds without progress it shows “Waiting for the
server…” in place of both estimate labels and the old speed. More bytes restore the
estimate. This display does not control the connection. Native HTTP
downloads already retry after 30 seconds without data and ask for the
remaining bytes when the server identifies the file version. A second
timeout returns control to the game for the server download.

## Long translated messages

Every multiplayer client keeps the longest prefix of a translated HUD
or server message that fits in 255 bytes and ends on a character boundary.
Previously, a message of 256 bytes or more left the caller's buffer unset.
Directives in the retained text still use the player's bindings.

## Unknown surfaces in CoD2x

The map encodes a material in five bits. The CoD2x penetration tables
have entries 0 through 22. All CoD2x servers use the default material
for numbers 23 through 31 when tracing a shot, including its exit.
Known materials and the Original edition keep their behaviour.

## Browser review of download text, messages and wall materials

At `550d49d88` the waiting line replaces both estimate labels in each
edition. The download card uses the same arithmetic and progress
clock in both editions. The older Linux-only menu initialization guard
does not apply in the browser. The HUD correction is after translation
and before key-name substitution. Neither edit changes the loading
sequence, menu input, server list or available game modes. The CoD2x
host checks the material at the shared lookup, before the entry, further
surfaces and exit use it. Its record is separate from changes to voting
and identity. The inactive i386 paths retain their earlier code. At `1c7e9a756` the braces around the two
labels are guarded too. Both browser editions keep the same preprocessed
code, and the eight i386 checks see the original statements again.

## Browser review of cancelled folder choices

At `bfb0ca0c7` the chooser keeps focus and treats only its own cancellation
as a dismissal. An aborted import, permission request or cache operation
restores the controls and shows the error. Startup uses the exception
name when its message is empty. The download card distinguishes the
game server from the file host. These edits to the startup script keep
the order of engine startup, input, server selection and mode checks.
