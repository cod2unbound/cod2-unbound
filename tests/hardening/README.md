# Network and file input checks

Tests for the validation the original game lacks and every CoD2 Unbound build
now applies (issues 214, 215 and 216). Each test compiles production C with the
engine's own flags from a configured `COD2_X64` build, plus small stand-ins for
the engine services around it, under AddressSanitizer and
UndefinedBehaviorSanitizer. A stand-in the test does not provide aborts when
called. No game, server or network is started.

```sh
cmake -S . -B build-macos -DCOD2_X64=ON -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
python3 tests/hardening/run.py --build build-macos --data "$HOME/Games/CoD2"
# The same tests against the code before the fixes: each one fails.
python3 tests/hardening/run.py --build build-macos --baseline ea7f1f3c
```

Configure a second build with `-DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1` to run them
as the CoD2x edition. `--data` extracts every map in the licensed IWDs into a
temporary folder outside the repository and loads each through `Com_LoadBsp`.

| Test | Production code | What it checks |
| --- | --- | --- |
| `net_hardening` | `net_hardening.c`, whole file | Download names, referenced IWDs, redirect addresses, the acknowledgement window, password compare, query rate limit. The names that must pass are real IWD, checksum-copy and `.tmp` names. |
| `bsp` | `com_bsp_load_obj.c`, whole file | Lumps outside the file are refused, unless nothing reads them; an entity lump past the end is cut; a short or wrong-version map is refused and freed once, with its name passed as text; a node tree that loops, has no end, is over 1024 levels deep or names a node or leaf that is not there is refused, and so are leaf brushes outside their tables; other wrong leaf words and a short visibility table are left out, with one console line; lists that share a table are checked at once, up to 4096 brushes in one and 131,072 in all, and refused above that; every stock map loads unchanged. |
| `map_tables` | `com_bsp_load_obj.c`, `cm_load_obj.c`, `cm_mesh.c`, `cm_test.c`, `r_loadworld_new.c`, `r_bsp_load_obj.c` and `q_parse.c`, whole files | A small map with each number that is followed made wrong, one at a time: it is refused, or it loads with one console line, and nothing the collision code or the renderer follows is then outside its table; entity text without an end or that ends within quotes is not read past its end. Every stock map loads and is followed the same way. |
| `mover` | `ScriptMover_TimeToMsec`, `BG_EvaluateTrajectory`, `BG_EvaluateTrajectoryDelta` | Times under 1 ms; zero-length moves stay finite; ordinary moves give the same values. |
| `packet` | `sv_main_mp.c`, whole file | Acknowledgements ahead of the server or far off are dropped; real ones pass. |
| `download` | `SV_WriteDownloadToClient` | Only listed IWDs are opened or redirected; config files, `../`, `_svr_` and stock IWDs are refused. |
| `client_message` | `sv_client_mp.c`, whole file | A settings update no longer drops the next chat line; the flood window otherwise behaves as before; an active client is not sent the gamestate again. A client whose round restarted while it downloaded has its "donedl" read, is not put into the world meanwhile and gets a lost gamestate again; one that downloaded nothing enters the world as before. |
| `connect` | `sv_client_mp.c`, whole file | Reserved slots need a non-empty password; one unfinished connection per internet address. |
| `commands` | `g_cmds_mp.c`, whole file | `printentities` needs cheats. |
| `menu_source` | `l_precomp.c`, `l_script.c`, `l_memory.c`, whole files | Menu includes, pasted tokens, long menu names and doubled path separators stay in their buffers, and a menu whose archive names a wrong length for it is read to its end and no further; ordinary menus read the same tokens. Set `MENU_DEBUG=1` to see the precompiler's messages. |
| `format_text` | String table line reader, `SEH_LocalizeTextMessage`, `DeathmatchScoreboardMessage` | Progress after a clipped line, localized argument order, clipping to output capacity, the developer warnings-as-errors error, complete scoreboard rows, and game-type menu names. |
| `demo` | `CL_ReadDemoMessage`, `FS_Read`, `FS_FileRead`, `MSG_ReadLong` | A negative message length in a recording, other than the end marker, is refused with the too-long error before anything is read; a recording as the game writes it, the longest message, a too-long length, a file that ends early and a message shorter than its acknowledgement read as before. Each case runs in its own process. |
| `demo_facts` | `demo_facts.c`, `msg_mp.c`, `huffman.c`, `tools/demofacts/demofacts.c`, whole files | The reader of recordings. Every fact of a made-up recording: warm-up, rounds, half-time, kills seen in several snapshots, a repeated command, a kill cam, a bomb, a map change; in a second one shots, grenades and team kills, with a list that runs full and the ways a count could go wrong (events pushed out, missing snapshots, a script that empties or fills the magazine, a kill cam, a player who comes into sight or spawns). That file cut at every byte, impossible lengths and numbers, another version, a clock that goes back or leaps, and broken commands each end with the right reason. Then 55,000 files, all but one in 32 with random changes, in the packing or inside it, spread over the processors; the unchanged ones have to be read to their end, and what the reader returns keeps its promises for each. `--recordings FOLDER` adds real recordings as seeds, `--changed-files N` sets the number. |
| `map_plan` | `tools/mapplan`, whole files | The drawing of a map from above. A made-up map with a wall and a way round it, a ramp to an upper floor, a crate, a slanted brush, a pond and open water is checked cell by cell; the same map packed and unpacked in an archive, and loose. That file cut at many places, impossible lengths, offsets, counts and indices, vertices that are no numbers, no spawn point. Then random changes to the map, to its archive, and with `--data` to the game's own maps: each ends with a plan that keeps its promises or with a reason. |
| `demo_camera` | `cg_demo_camera.c`, `cl_demo_control.c`, whole files | The recording cameras are refused in a match, while recording and in a timedemo; free camera movement at every playback speed and within the map; a followed player who leaves and comes back, and one who is not on the next map; a free camera outside the next map; a player whose eyes are within 40 units of the camera is not drawn, standing, crouched and prone, nor an icon within 64. |
| `demo_bar` | `cg_demo_bar_layout.c`, whole file | The recording bar's places in real pixels from 640 by 480 to 5120 by 2880, in 4:3, 16:9 and 21:9; every kill in exactly one mark, two free pixels between marks and none beside a gap, also with 24 rounds and 215 kills, 60 maps or 1000 rounds; time to place and back; the kill under the pointer; the controls side by side with a long name; which keys are the bar's, and that Escape, the console, the function keys and the movement keys never are. |
| `file_read` | `FS_Read`, `FS_FileRead`; `com_sndalias_load_obj.c`, `g_combat_mp.c`, `bg_weapons_load_obj.c`, `g_weapon_load_obj.c`, whole files | A negative count reads nothing, from a loose file or an IWD, and leaves the position alone. A sound curve, volume groups file, hit location damage table, weapon file or accuracy graph shorter than its header is refused with that loader's "does not appear to be" message, even when the stack already holds the header word; one with only its header, a genuine one and one with a wrong header read as before. Each case runs in its own process. |
| `fx_memory` | `FxPrimitives.c`, `FxMemMgr.c`, whole files; `FX_GetBoltingFrame`, `FxScheduler_CreateEffect` | With the effects memory full, an effect bolted to a bone is left out instead of written through a failed allocation; it starts again once there is room, and frames are shared and given back as before. |
| `test_clients` | `sv_main_mp.c`, whole file | A kicked test client's slot is free again after the zombie time; a playing test client is never timed out; ordinary clients time out and are freed as before. |
| `saved_config` | `FS_IsSavedConfig`, `FS_SanitizeFilename`, `FS_BuildOSPath_Internal`, `FS_FOpenFileRead_Internal`, `FS_FOpenFileWrite`, `FS_Restart` | The settings file of the active profile, or of a dedicated server, is read and written in `main` only: a file of the same name in a mod's archive, a mod's folder or an archive in `main` is never taken for it. A mod's `default_mp.cfg` still wins. A change of game folder runs no config. Built as the client and as a dedicated server. |
| `server_id` | `CL_ServerIdWhileConnected`, `CL_SystemInfoFromCommand` | The new server id of a round restart is read from the command that carries it, whole or in parts, only while the client is connected with no game module. Other commands and configstrings, a last part without its first and parts past the size of an info string change nothing. |
| `report_console` | `Conbuf_AppendText` (`win_syscon.c`), `Cod2x_ConsoleLogs` and the copy it reads (`cod2x_report.c`) | CoD2x edition: no command typed or printed in the Windows console reaches the text a CoD2x report takes, whichever thread printed it, and the console window still shows it. The Windows function is compiled here with stand-ins for the window calls. |
| `max_clients` | `dvar.c`, whole file; `SV_Startup`, `SV_ChangeMaxClients`, `SV_MapRestart`, `GScr_SetDvar` | Raising `sv_maxclients` above the slots in use waits for the next map; lowering it, or raising it within the slots, works at once. |
| `file_copy` | `FS_CopyFile`, `Com_CopyFinalStringEdFile`, `Sys_StreamedRead` | A file whose size cannot be told is refused with the short-read message; ordinary and empty files are copied whole; a read size that does not fit reads nothing. Each case runs in its own process. |
| `fx_nesting` | `FxScheduler_load_obj.c`, `GenericParser2.c`, whole files; `FX_TryRegisterEffect` | An effect file with groups over 32 deep is refused with a message and the default effect stands in; effects that name themselves or each other, or a chain over 32 long, end with a message; a name too long for its buffer is refused with a message; ordinary effects load as before. Each case runs in its own process. |
| `server_numbers` | `cg_ents_mp.c`, `cg_snapshot_mp.c`, `cg_event_mp.c`, `cg_servercmds_mp.c`, whole files; `CG_SetupWeaponDef` | Each number a server sends that the client game follows as an index, made wrong one at a time: moving map part, model, body, player, weapon, surface, effect, event, hint, sound level and shock numbers, and a list of over 127 weapons. It is left out with one console line for the map, or the join ends with a message. A server name that is too long ends in its place. The highest right numbers pass unchanged and without a line. |
| `far_cells` | `r_dpvs.c`, whole file | A row of more cells than the renderer's list of visible cells holds: the list ends at its 1024th and nothing is written behind it. |
| `csv_text` | `q_parse.c`, whole file | A comma-separated table whose quote never closes ends with its text; quoted commas, quotes and line breaks read as before. |
| `server_twice` | `SVC_Info`, `CL_ServerInfoPacket`; `net_hardening.c`, `q_shared.c`, whole files | A server that answers from two addresses is on the local list once, at the address that answered first; two servers with the same name and map stay two; servers that send no value are listed as before. The value changes at each start, and with names of every length up to 1100 characters the answer keeps its size and all its other keys. |
| `archive` | `unzip.c`, whole file; `FS_LoadIwd`, `FS_ListFilteredIwdFile`, `FS_Read`, `FS_Seek`, `FS_ReadFile` | Damaged archives: every call comes back, stays in its buffers and gives usable names and lengths, for made archives, every byte of a good one changed in turn, and 200,000 random changes (about half a minute). A good archive keeps its list, checksums and contents. The program lists real archives given as arguments, to compare two versions. |
| `files` | `com_files.c`, `com_fileaccess.c`, `unzip.c` and others, whole files | On the Mac, runs `tests/platform/run_files.py`: archive seeks, and Windows' rules for upper and lower case in names. |
| `scheduling` | `CL_WritePacket`, `CL_InitDownloads`, `CL_Disconnect` and others | On the Mac, runs `tests/input/run_scheduling.py`: when commands are sent, and a download from start to end. |
| `display_mode` | `Dvar_SetFromStringFromSource` and the rest of `dvar.c`; `R_SaveAdapterEnum`, `R_RegisterAdapterEnum` (`r_init.c`) | A saved or launch resolution the display lacks steps down to the largest size that fits; after startup it is refused with the list of sizes and nothing changes. Other settings with a list keep the original's rule. The renderer's two Windows functions are compiled here with stand-ins for the renderer's imports. |
| `format_compat` | `CStringEdPackage_ReadLine`, `SEH_LocalizeTextMessage`, `UI_ReplaceConversions`, current and at `7cac1520` | Identical output for every stock string-table line and value and for generated messages with one to nine insertions in and out of order. |

`format_compat` needs local Git history containing `7cac1520` (it is skipped
when the commit is missing, and in `--baseline` runs). Each edition compiles the
current and the `7cac1520` functions side by side in one test binary. To run it
alone:

```sh
python3 -B tests/hardening/run.py --build build-macos --test format_compat --data "$HOME/Games/CoD2"
```

The test compares string table line text and reader positions, localized
messages with one to nine insertions, and UI substitutions. With `--data` it
also reads the installed stock language tables and checks their values in
localized and literal message forms. The baseline UI comparison captures
substitution output before it reaches the formatter.

`net_hardening` has no baseline run: the functions it tests did not exist
before the change.

`python3 -B tests/hardening/format_calls.py` checks the caller-side bounds for
network text and asset names. It reads source only. Run it with
`--baseline 7cac1520` to check the pre-fix source. The assertions are edition
independent. The runtime `format_text` test uses that source check for the
baseline. The build and sanitizer tests above check the compiled editions.

## Live custom mod (`custom_mod_server.py`)

The tests above compile single functions. `custom_mod_server.py` runs the
ordinary thing a player does instead: it writes a small mod of its own (a
script menu with an include, macros and a pasted token, wrapped and
auto-wrapped text, a long unbroken word, a game-type menu name and a
server-set menu text; a sound alias file; a language file), starts the
dedicated server with it on 127.0.0.1 and has a client without the mod join,
download it and open the menus. The client opens a small window. Every engine
gets a private home and the CoD2x stand-in services; only the licensed game
folder is read.

```sh
B=build-macos
python3 -B tests/hardening/custom_mod_server.py run --client $B/cod2_macos \
  --server $B/cod2_macos_ded --output output/mod/ordinary --variant ordinary
# The same against a build of the previous release: text and pictures must match.
python3 -B tests/hardening/custom_mod_server.py compare output/mod/ordinary-old output/mod/ordinary
# Edge content, one entry per bounded buffer at its size -1, 0, +1 and far past it:
python3 -B tests/hardening/custom_mod_server.py run ... --variant over --output output/mod/over
python3 -B tests/hardening/custom_mod_server.py check output/mod/over
```

`check` fails when a bound is missing: the long alias file name must be cut to
its 63 characters in the duplicate-alias message, an over-long include must be
refused as "not found" under its cut name, the reference after an over-long
language line must still load, an over-long translated message must arrive cut
to 1,023 characters, every edge menu must open, both engines must quit cleanly
and, with a sanitizer build, no fault may be reported. `--server-only` runs the
server half without a window. Each case's buffer size is listed at the top of
the script with the function it comes from.

## Web downloads (`web_download.py`, `web_download_live.py`)

`web_fault_server.py` is a web server on 127.0.0.1 that serves a game archive
well or badly on purpose: whole, slowly, cut part way, stalled with the
connection open, 404, 403, a web page with status 200, 503 once, a file that
changes between two requests, and with or without honouring a Range request.
It records every request.

`web_download.py` compiles the shared download code (`dl_main.c`) with the
engine's flags, once as the Mac and Linux builds compile it and once as the
Windows build does (its own libcurl declarations, no Mac-only parts), links it
with the Mac's libcurl and small stand-ins, and downloads from that server: a
cut or stalled transfer continues from its last byte, an answer that is not
surely the rest of that file is dropped and the whole file asked for once, a file
sent compressed is saved decompressed and never past its size, a 503 is tried
once more, a web page, a file of the wrong size or a disk without room is refused
with a plain reason and leaves no file behind, and an ftp address fails at once
when libcurl lacks ftp, as the Windows build's does. Stalls take about 30
seconds; the cases run side by side. No game, server or window.

```sh
python3 -B tests/hardening/web_download.py --build build-macos
# The same cases against the code before the change: they fail.
python3 -B tests/hardening/web_download.py --build build-macos --baseline <commit>
```

`web_download_live.py` does the same in the game: a dedicated server of ours
with a small mod (and a custom map in `main/` for some cases), and a client of
ours in a game window that lacks them, through the session's cases
(`web`, `allow`, `restart`; see its help). It uses the original shaders through
`tools/macos/game_window.py` and keeps the client's and the server's lines,
the web requests, both copies' digests and pictures of the download screen,
the match and any error box. Run it only when the screen is free.

```sh
python3 -B tests/hardening/web_download_live.py run --session web \
  --client <build>/cod2_macos --server <build>/cod2_macos_ded --output output/web-live \
  --shader-home <a folder outside the repository>
```
