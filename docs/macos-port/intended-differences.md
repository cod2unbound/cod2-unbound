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
The totals that follow were counted before these entries. Fifty-two catalogued files differ in all ten include-free
configurations, bringing the total to 520. Player effects come from source
inspection. The compiler controls establish which objects change.

## Shared fixes

| Entry | Source and functions | Upstream | CoD2 Unbound and player impact | Evidence |
| --- | --- | --- | --- | --- |
| Mac OpenGL decal depth bias | [`lp64_device_render_state.inc`](../../src/Mac/DirectX_9/lp64_device_render_state.inc), `DeviceRenderState_Set` | Halves the constant polygon offset even though the projection and viewport already preserve the Direct3D depth scale. Decals can remain behind the surface they should cover. | Mac OpenGL uses the full constant offset. The slope term and the game's bias settings stay the same. | The projection maps the Direct3D clip depth to `2z - w`. At the default settings, the constant for a one-step material goes from −128 to −256 units of 24-bit depth. The slope remains −1. [Issue 1097](https://github.com/cod2unbound/cod2-unbound/issues/1097) |
| Original 1.3 chat background | [`cg_draw_mp.c`](../../src/PC/cgame_mp/cg_draw_mp.c), `CG_DrawChatMessages` | Selects the white material for Original 1.3, leaving a hard edge beside short messages. The original game draws this background with the HUD color bar. | Both editions use the registered `hudcolorbar` material, so short messages fade at the right edge. | The original game's registration writes the HUD color bar into the same material slot that the chat draw reads. A draw-submission check captured the white material on the previous Original 1.3 and legacy paths and the HUD color bar after the fix. CoD2x submitted the HUD color bar in both checks. [Issue 1096](https://github.com/cod2unbound/cod2-unbound/issues/1096) |
| Query allocation | [`CDirect3DDevice.c`](../../src/Mac/DirectX_9/CDirect3DDevice.c), `CDirect3DDevice_CreateQuery`, `Q_Release` | If allocation fails, query initialization writes through a null pointer. | Returns `E_OUTOFMEMORY` before initializing the query. A player avoids a crash on this failure path. The release braces and omitted unused `Type` cast also differ in source. | The Linux i386 object matches upstream after stripping debug and reversing only the allocation check. This control retains the braces and cast changes. |
| Clipboard byte | [`cl_keys_mp.c`](../../src/PC/client_mp/cl_keys_mp.c), `Field_PasteClipboard` | A clipboard byte such as `0xe9` reaches `Field_CharEvent` as a negative value on signed-char targets and is rejected as a control character. | Converts the byte to `unsigned char`. Extended characters in the game's encoding survive paste. | Reversing the cast alone reproduces the stripped upstream Linux i386 object. |
| Image filter pass limit | [`rb_imagefilter.c`](../../src/PC/gfx_d3d/rb_imagefilter.c), `RB_GenerateGaussianFilterChain` | Always allows 16 passes even when glow has already used one. Downsampling can also run with no passes left. | Mac, Windows and browser clients keep the existing filter order and stop at the remaining capacity. Ordinary blur and glow settings keep their original passes. No observed gameplay failure motivated this change. | [Image filter test](../../tests/lp64/renderer/imagefilter.c), `pass-budget`, issue 557; it fails against `ac5ec7ac` and passes after, in both editions. Mac Metal pictures of Toujane at the default glow and with `r_blur 2`, both editions: the change differs from `ac5ec7ac` by 0.12 to 0.17 of 255 on average, the same as two pictures of one build taken a second apart (0.13 to 0.18). |
| Screenshot queue | [`r_screenshot.c`](../../src/PC/gfx_d3d/r_screenshot.c), `R_ScreenshotCommand`, `R_HasPendingScreenshot`, `R_CapturePendingScreenshotBeforePresent` | One pending slot holds the filename and delay. A second request overwrites the first and resets its delay. | Holds requests in a queue with their own filename and delay. Closely spaced requests can each produce a screenshot. | Reversing the queue alone reproduces the stripped upstream Linux i386 object. |
| Favorite selection | [`ui_main_mp.c`](../../src/PC/ui_mp/ui_main_mp.c), `UI_RunMenuScript` for `deleteFavorite` | Copies the selected row before refreshing the count. A rebuild can reset selection while deletion still uses the old index. | Refreshes first, then reads and bounds-checks selection. If the rebuild clears selection, deletion stops before removing a favorite. | Reversing the call order alone reproduces the stripped upstream Linux i386 object. |
| Fatal exit status | [`mac_main.c`](../../src/Mac/Main/mac_main.c), `Sys_Error`, `Sys_Quit` | Normal cleanup exits with status 0 after a fatal error. | Stores status 1 before fatal cleanup. Launchers, shells and service supervisors can distinguish failure from normal shutdown. Players still get the fatal error message. | Reversing the status change alone reproduces both stripped upstream Linux i386 entry-point objects. These are the client and dedicated compile targets that the ordinary build never reaches. |
| Specularity prototype | [`r_image_load_obj.c`](../../src/PC/gfx_d3d/r_image_load_obj.c), `Image_Load` and its declaration of `Image_BuildSpecularityMap` | Declares the first parameter as `int` at the call site even though the [definition](../../src/PC/gfx_d3d/r_specularityimage.c) takes `float`. | Declares the same `float` parameter type as the definition. The current call passes zero. The Linux i386 build showed no player-visible change. | Source inspection confirms the type mismatch. The stripped Linux i386 object matches upstream. |
| Renderer helper declarations | [`D3DXTex.c`](../../src/Mac/DirectX_9/D3DXTex.c), `D3DXTex_SetupView`, and [`r_water.c`](../../src/PC/gfx_d3d/r_water.c), `RB_UploadWaterTexture` | The reconstructed C can call `gluOrtho2D` and `sqrtf` without their declarations in some native builds. | Declares the four-double, void-returning GLU helper and includes the standard prototype for the float-taking, float-returning square root. | Apple arm64 text and relocations match before and after. The include-free legacy projections have no new differences for these declarations. |
| Map loader prototypes | [`r_loadworld_new.c`](../../src/PC/gfx_d3d/r_loadworld_new.c), `R_LoadWorldInternal` | Calls functions that take `GfxBspLoad *` through a function pointer type that takes `void *`. The `R_LoadCells` declaration also omits the legacy register convention used by its definition. | Calls each loader through its declared type and gives `R_LoadCells` the matching register convention. This removes undefined behavior from loading map geometry. | MinGW diagnoses the incompatible call before the fix. Apple arm64 text and relocations match before and after. GCC 14 produces the same stripped Linux i386 object at the upstream base, the reviewed commit and the Windows integration baseline. |
| Directory size split | [`MacWin32.c`](../../src/Mac/Tools/MacWin32.c), `FindFirstFileA`, `FindNextFileA` | Shifts the file size right by 32, which is undefined with a 32-bit `st_size`. | Widens the signed size to `int64_t` before the split. Native Windows already reads directories through its Unicode file layer and skips this emulation. | The i686 Windows probe reports the two invalid shifts before the fix. Apple arm64 text and relocations match before and after. |
| Thread locals after a wait | [`scr_vm.c`](../../src/PC/script/scr_vm.c), `VM_RestoreLocalVarsFromSibling`, called by `VM_Resume` | Rebuilds no local cache when the waiting thread's local object has id 1 or 2. The thread resumes with none of its parameters or locals. | Walks the local object's children for every id. A level whose script thread is given id 1 or 2 after a level change keeps that thread's values. Before, such a thread read its parameters as undefined; on `mp_burgundy` that stopped the level load with "undefined is not an array index" whenever the log file or `developer` was on. | Mac 1.3 `VM_Resume` walks the siblings with no id test, at `0x86b33` for the resumed frame and `0x86cc4` for its callers. A diagnostic build caught local id 2 resuming with 0 of its 8 locals, followed by the same error. |
| Web download after a map restart | [`sv_client_mp.c`](../../src/PC/server_mp/sv_client_mp.c), `SV_ExecuteClientMessage`, `SV_BeginDownload_f` | A client fetching a file from the server's web redirect (`sv_wwwDownload`, with `sv_wwwDlDisconnected 0`) is still marked as downloading from the web after a map change. The new map's download request is then never answered. After `map_restart` or `fast_restart` the server reads that client's commands only while a server download is open, so the client's `wwwdl done` and `donedl` are dropped and it never gets the new gamestate. Either way the client waits on the connecting screen with no error until the player reconnects. | A new download request ends the earlier web download, and the commands of a client downloading from the web are read after a map restart as a server download's are. The download goes on through a map change or restart, the client gets the new gamestate when it is done, and the player joins. | Live Mac test on 127.0.0.1 (Original 1.3 server and client, a 3 MB mod over a slow local web server): `map`, `map_restart` and `fast_restart` during the download left the client waiting for 150 seconds before the change, and after it the client joined without help about 25 seconds later. Stopping and starting the server process still ends the download with the original's "Server Disconnected" and a working reconnect, before and after. The retail Mac 1.3 server takes the same two paths: its `SV_BeginDownload_f` leaves the flag set, and its `SV_ExecuteClientMessage` reads commands with an outdated id only while a download name is set. |
| Web download stall end | [`dl_main.c`](../../src/PC/qcommon/dl_main.c), `DL_BeginDownload`, `DL_DownloadLoop`, `DL_HeaderCb`, `DL_WriteCb` | Ends a download from a server's web address after 30 seconds without a header or data only in the Mac build. The Windows build has a 30-second limit for connecting and none after that, so a download that stops part way keeps the player on the download screen until they leave. | Every native build ends it after 30 seconds without a header or data, by the engine's own clock, and the download then fails or is tried again as below. (An ftp address is no longer downloaded: see Web download addresses.) | `tests/hardening/web_download.py`, which compiles `dl_main.c` as the Mac build and as the Windows build compile it: against `ac5ec7ac` the Windows projection of a stalled download was still running after 75 seconds in both editions, the Mac projection ended at 30 seconds; with only this change both ended at 30 seconds. With the Windows build's static libcurl under Wine, the code at `ac5ec7ac` was still waiting after 75 seconds; now it tries again after 31 seconds. |
| Web download retry, resume and checks | [`dl_main.c`](../../src/PC/qcommon/dl_main.c), `DL_StartRequest`, `DL_FirstBody`, `DL_WebTryFailed`, `DL_WebDone`, `DL_HasRoom`; `Sys_DiskFreeBytes` in [`linux_common.c`](../../src/unix/linux_common.c) and [`win_files.c`](../../src/win32/win_files.c) | One request. Any failure ends the web download and the game server then sends the file over the game connection, which is slow; a cut transfer is not continued. Whatever the web host answers with status 200 is installed as the file, a web page included, and a file of another size is used. Nothing checks the disk first. A failed download leaves its partial temporary file. | A temporary failure (the connection cut, a timeout, 30 seconds without data, or 502, 503 or 504) is tried once more after a second, continuing from the bytes already written with a Range request tied to the first answer's ETag or Last-Modified date (If-Range); a web server that ignores ranges, or whose file changed, sends it whole and the file starts again. 403, 404, a refused connection and an unsupported address are not retried. An answer that does not start as a zip archive is refused at its first bytes; the finished file must not be empty, must start as a zip archive and must have the size the game server announced. When the size is known and the disk has no room, nothing is written. A download that still fails is removed and falls back to the game server as before. The messages between client and server are unchanged, and zPAM files from CoD2x's own site keep their own rules. | `tests/hardening/web_download.py`, 16 cases in each of the Mac and Windows projections, both editions: 32 of 32 pass; against `ac5ec7ac` 28 of 32 fail (no second request, a web page and a file of the wrong size installed, partial files left, no disk check). The ftp case makes libcurl refuse ftp, as the Windows build's does, and fails within milliseconds; with the Windows build's own libcurl under Wine it fails in under 0.1 seconds, before and after this change, which before it left an empty file. Live Mac test (`tests/hardening/web_download_live.py`, our dedicated server and Metal client on 127.0.0.1, both editions): a cut transfer went on from the byte it had reached (206), a web server that ignored the range or whose file changed sent it whole, a 503 was tried again, a stall ended after 30 seconds and went on; a 404, a web page and a transfer cut twice fell back to the game connection; every case ended in the match with the server's file. Against `ac5ec7ac` each of these waited for the game connection instead, and the web page was installed and then asked for again 86 to 93 times in two minutes. Built with the Windows build's static libcurl and run under Wine, 16 of 16 cases pass in each edition. |
| Web download failure reason | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_WWWDownload`, `CL_ParseWWWDownload` | "Download failure while getting '<address>'", in the console or, when the server disconnected the player for the download, in the error box, with no cause. | The same line ends with the cause when it is known: not found, the web server refused it, the address did not answer, no data for 30 seconds, the connection was cut, not a game file, the file is not the size the server announced, not enough disk space. "Failed to initialize download" names its cause too. No translated text is added. | Live Mac test: the error box reads "Download failure while getting '…': not found" for a missing file. |
| Server download address | [`sv_client_mp.c`](../../src/PC/server_mp/sv_client_mp.c), `SV_WWWRedirectClient`, `SV_WWWDownload_f` | Sends players `sv_wwwBaseURL` + "/" + file without looking at the address: an empty one gives a link with no host, one ending in "/" gives "//". The line for a failed web download names the file after the name was cleared, so it reads ''. | An empty address means no web redirect: the server sends the file over the game connection. An address ending in "/" gets no second one. The failure line names the address the player could not download. | Live Mac test with our dedicated server: with an empty address the client got the file over the game connection and played; with an address ending in "/" it fetched `…/whole/dl1022/dl1022.iwd` and played. |
| Refused download address | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_ParseWWWDownload` | (No refusal: the original follows any address.) Our client refuses an address that is not http, https or ftp, and a file name that leaves the game folder, but then answered the server with "fail" alone, which the server reads only after "ack", so the server dropped the player ("Server Disconnected"). | The client answers "ack" and then "fail", as when a download cannot start, and the server sends the file over the game connection. | Live Mac test: a server whose `sv_wwwBaseURL` has no "http://" ended in "Server Disconnected" against `ac5ec7ac` (seen there with an empty address, which our server no longer sends); now the player gets the file from the server and plays. |
| Transfer past 64 MB | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_ParseDownload`, `CL_DownloadBlockNumber` | The server numbers the 2,048-byte blocks of a transfer in 16 bits; the client compares the signed 16 bits with its own count, so from block 32,768 they never match: a map or mod sent by the game server stops for good at 64 MB, and later wrapped numbers can be taken for a redirect or a new file. | The block is the one the 16 bits stand for nearest the block expected, once a transfer is under way. Nothing changes in what travels between client and server. | `tests/hardening/download_block.c`: every block of a 200 MB transfer and both wraps. Live Mac test (`web_download_live.py`, sessions `large64` and `large128`, our dedicated server with no web address, `sv_fps 200` to send faster): against `ac5ec7ac` a 69,210,482-byte mod stopped at 67,104,768 bytes (32,767 blocks) in both editions; now a 136,319,346-byte mod (past both wraps) arrives whole and the player is in the match, in both editions. |
| Newly installed file | [`com_files.c`](../../src/PC/universal/com_files.c), `FS_ConditionalRestart`, `FS_IwdArrived`; [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c) | A downloaded file is mounted only when the whole batch ends. In the Original edition the file system restarts at a join only for a new game folder or checksum feed, so after one file arrived and the next failed, the next join asked for the first one again, without end. (The CoD2x edition restarts for its own reasons.) | A file installed from the web address or the game server marks the file system for a restart at the next join. | Live Mac test, session `more`, case `second-missing` (the mod from the web address, the map missing there), Original edition: against `ac5ec7ac` and without this change the server sent the mod over the game connection four times in two minutes, once after each failure of the map; with it, never, and the map comes over the game connection and the player is in the match (both editions). |
| Older copy on the web host | [`com_files.c`](../../src/PC/universal/com_files.c), `FS_DownloadMatchesServer`; [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_WWWDownload` | Whatever archive the web host sends under the file's name is installed. An older copy is still not the server's file, so the next join downloads it again, without end. | A file from the web address whose archive checksum (the one the file system computes) is not the one the server lists counts as a failed web download: it is removed, the player is told "not the version the server uses", and the game server sends the file. Files from CoD2x's own site keep their own checks. Together with the archive and size checks above, any wrong file from the web host ends in the game server's copy. | Live Mac test, case `older` (the host serves another version of the same size): against `ac5ec7ac` the client asked for it 92 times (Original) and 83 times (CoD2x) in two minutes; now once, with "not the version the server uses", then the game server sends it and the player is in the match, in both editions. |
| Web failure while disconnected | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_RetryWWWFromServer`, `CL_ReportWWWRetry`, `CL_WWWDownload` | When a server disconnects players during web downloads (`sv_wwwDlDisconnected`) and the download fails, the player gets "Download failure while getting …" and has to turn web downloads off and reconnect by hand; reconnecting as before fails the same way. | The client reconnects once; when the same server sends it to the same file within a minute, it answers that the web download failed, and the server sends the file over the game connection. A failure on the player's own disk (no room, cannot write) still ends with the error. | Live Mac test, cases `missing-disconnected` and `second-missing-disconnected`: against `ac5ec7ac` an error box, and the same error after a reconnect by hand; now the file comes over the game connection and the player is in the match. |
| Next file before a reconnect | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_WWWDownload` | With `sv_wwwDlDisconnected`, after a file arrives the client starts the next file of the old list and the reconnect cancels it. | The batch ends there (the file system restarts for the new file) and the reconnect brings the new list. | Live Mac test, case `two-disconnected`: against `ac5ec7ac` the Original edition joined with only the custom map and without the mod; now both files arrive from the web address and the player is in the match, in both editions. The cancelled transfer itself leaves no line in either log, before or after. |
| Maps referenced by a non-pure CoD2x server | [`com_files.c`](../../src/PC/universal/com_files.c), `FS_NonPureReferencedIwd`, `FS_AddIwdFilesForGameDirectory` | CoD2x 1.4.6.8 uses the loaded archive list to admit a server's custom map from `main/`. A non-pure server leaves that list empty. The client can download a map from that server, leave the archive out of its search paths, and request it again indefinitely. | When the current remote non-pure server sends an empty loaded list, the client can also mount a referenced archive whose folder, name and checksum match the server's reference. This includes the checksum-suffixed name used when a different local copy exists. The existing pure-server, demo and Create Server rules still apply. | In a Mac Metal CoD2x session, a non-pure server's map in `main/` was requested again after installation before the change. After it, the client downloaded the archive once, played the map and rejoined without downloading it again. |
| Web download size limit | [`dl_main.c`](../../src/PC/qcommon/dl_main.c), `DL_WriteCb`, `DL_FirstBody`; [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_ParseDownload`, `CL_RefuseDownload`; [`files.c`](../../src/PC/qcommon/files.c), `FS_SV_DownloadProblem` | The size the game server announces is compared only when a download ends: a web reply without a length keeps writing past it while data arrives, a reply over 2 GB loses its progress and resume position, and over the game connection a negative or oversized block is written, a block the disk did not take is acknowledged, and the file is installed at the end whatever its length or content. | Nothing is written past the announced size (or the web server's own size, or 2 GB, the most the game's messages can carry), checked before each write, and a larger reply is refused at once. Over the game connection a negative block or one over 2,048 bytes, data past the announced size and a block the disk did not take end the download with the reason; the finished file is installed only with the announced size and as a game archive, otherwise it is removed and the player is told why. | `tests/hardening/web_download.py` cases `overlong`, `huge3`, `huge5` (and their https forms): against `becc74c2` the file grew to 9,003,008 bytes for a 614,532-byte announcement and the 3 GB and 5 GB replies were tried twice; now each fails at once with the file never past its size. `tests/hardening/run.py` test `download_parse`: against `becc74c2` a negative, an oversized and a past-the-size block, a refused write, a short file and a web page were each acknowledged or installed; now each is refused. |
| Web download addresses | [`dl_main.c`](../../src/PC/qcommon/dl_main.c), `DL_StartRequest` | The download follows a web server's redirect to another kind of address (libcurl allows ftp). The Mac build also downloads from an ftp address. | Every address of a download, the first and each redirect, must be http or https; an ftp address or redirect fails with "this kind of address is not supported" and the game server sends the file, as on Windows. A libcurl that cannot be held to that downloads nothing. | `web_download.py` cases `redirftp` and `https-redirftp`: against `becc74c2` the download connected to the ftp address after the redirect; now it never does. |
| Https web downloads (CoD2x edition) | [`dl_main.c`](../../src/PC/qcommon/dl_main.c), `DL_BeginDownload` | CoD2x 1.4.6.8's game cannot fetch an https address. Our CoD2x edition sent every https address down the path of CoD2x's own zPAM downloads, without retry, resume, the space and size checks or removal of a partial file. | Only the zPAM download's own marker picks that path. An https address of a server is an ordinary web download with every check an http one has. | `web_download.py` https cases, CoD2x edition: against `becc74c2` a cut, a 503 and a stall were not tried again, a web page, a missing file and a cut left files, a wrong size and no disk space were installed; now all pass, as in the Original edition. The test's TLS stand-in uses a certificate only the test program trusts, so the game itself was not pointed at it. |
| Outside web page request | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_ParseWWWDownload` | A server can ask the client (flag 2 of its redirect) to fetch a file from a web page: the original opens whatever address the server sent with the system's handler and quits the game. CoD2x 1.4.6.8 does the same. | Nothing is opened and the game does not quit. The player is dropped to the menu with the address shown as text when it is a web address (http, https or ftp), and can open it themselves; any other kind of address is not shown. | `tests/hardening/run.py` test `www_redirect`: against `becc74c2` an http and a file address were both handed to the system and a quit was queued; now neither. |
| Download file creation | [`com_fileaccess.c`](../../src/PC/qcommon/com_fileaccess.c), `FS_FileOpenInside`; [`dl_main.c`](../../src/PC/qcommon/dl_main.c); [`files.c`](../../src/PC/qcommon/files.c), `FS_SV_FOpenDownloadWrite` | A download's temporary file is opened with an ordinary write, which follows a link of that name and replaces whatever it points to. | An older entry of that name (a file or a link) is removed first and the temporary file is created new. On Mac and Linux it is created exclusively, never through a link, and its folder must lie inside the game's writable folder; on Windows it is opened through the game's file layer, which refuses to write through a link, a junction or a hard link. | `web_download.py` cases `link` and `outside`: against `becc74c2` the file a link pointed to was overwritten and a file outside the folder was written; now neither. |
| Download names that do not fit | [`sv_client_mp.c`](../../src/PC/server_mp/sv_client_mp.c), `SV_BeginDownload_f`, `SV_WriteDownloadToClient`, `SV_WWWRedirectClient`; [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_ParseWWWDownload` | The server cuts a requested name to 64 bytes and looks for the cut name, and cuts its web address plus the name to 255 bytes; the client cuts a long address or local name. | The server refuses a name that does not fit with a console line and a reason for the player, and sends the file itself when its address would be cut; the client refuses an address or a local name that does not fit, and the server sends the file. | `run.py` tests `download_names` and `www_redirect`: against `becc74c2` a 70-byte name was looked up cut short and a 290-byte address was sent cut; now both are refused with their reasons. |
| zPAM files with downloads off (CoD2x edition) | [`sv_client_mp.c`](../../src/PC/server_mp/sv_client_mp.c), `SV_WriteDownloadToClient`; [`cod2x_zpam.c`](../../src/PC/server_mp/cod2x_zpam.c), `SV_Cod2xZpamManagedDownload` | With `sv_allowDownload 0` and `sv_wwwDownload 1` every file a player lacks is sent to the web address, as in the original and CoD2x 1.4.6.8. A competitive server's web address is zPAM's own site, which does not have the host's files. | With the server's downloads off only zPAM's own packs go to the web address; the host's own files are refused as the switch says. The Original edition keeps the original's order. | `run.py` test `download_names`: against `becc74c2` the host's map was redirected with downloads off; now only `zpam333.iwd` and `zpam_maps_v3.iwd` are. |
| Non-pure map after a drop (CoD2x edition) | [`com_files.c`](../../src/PC/universal/com_files.c), `FS_ConnectionIwdMounted`; [`cl_main_mp.c`](../../src/PC/client_mp/cl_main_mp.c), `CL_Disconnect`, `CL_ShutdownAll` | (Follows the row above.) The Disconnect command rebuilt the file system without the non-pure server's archive; a drop, a timeout or the server going away did not, so the menu read from it and Create Server offered its map. | Any end of the connection, except the disconnect a web download makes on purpose, releases the archive once the menus and renderer are shut down. | Mac Metal session with the server killed while the player was in the match: against `becc74c2` the menu's search path still held the archive and Create Server selected its map after "Server connection timed out"; now the archive is unloaded and Create Server reports the map missing. |
| Record of installed downloads | [`files.c`](../../src/PC/qcommon/files.c), `FS_RecordDownload`; [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_ParseDownload`, `CL_WWWDownload` | (No record.) | Each file a download installs is added to `server-downloads.txt` in the writable game folder: the line `cod2-unbound-downloads 1`, then `<size> <game path>` per file, written once the file is checked and in place, never through a link; errors are ignored. The launchers list only files that match it. | `run.py` test `download_record`. |
| Archive lifetime for thread locals | [`scr_vm.c`](../../src/PC/script/scr_vm.c), `VM_TerminateStack`, `VM_TrimStack`, `Scr_Init` | A canceled wait in the legacy 32-bit VM can leave cached locals behind after the thread ends or its locals are cleared. A later restore can select the old entry by its recycled thread ID. | Clears the cache entry when a saved stack is terminated or trimmed and resets the cache with the ID allocator. The next restore uses the live locals, including when cancellation resumes a caller. The cache is used by the legacy reference builds. | A 32-bit regression check using the VM code and test stand-ins failed four cancellation and trimming cases before the fix. All four, a normal resume and the caller handoff passed afterwards. |
| Script parser counter size | [`bss.c`](../../src/blobs/bss.c) and its [generated snapshot](../../build/lp64_gen/bss_native.c), `yy_start`, `yy_n_chars`, `yy_did_buffer_switch_on_eof`, `yyleng`, `yynerrs` | Defines the five counters with pointer-width storage. The parser accesses them as `int`. | Defines each counter as `int`. The native definitions agree on four bytes and the i386 size stays four bytes. No player-visible change was observed. | GCC 14 and GNU ld report five 4-to-8-byte discrepancies before the fix. Both Linux dedicated editions link with four-byte symbols after the fix. |
| Material colour fallback | [`r_material_load_obj.c`](../../src/PC/gfx_d3d/r_material_load_obj.c), `Material_SetPassShaderArguments_impl` | Compares a fallback sampler's name with `materialColor` after `Com_Parse` has read the following tokens into the same buffer, so the comparison never matches and the constant is dropped. | Reads the name before parsing on. A `materialColor` fallback constant reaches `env[0]`, where the native channel mixer reads its weights. | `Com_ParseExt` in `q_parse.c` returns the parse level's single `token` buffer. |
| Server cache lengths | `cl_ui_pc_mp.c`, `LAN_SaveServersToCache` and `LAN_LoadCachedServers` | On the legacy path the header records only the global array length. The reader expects the combined length. Both functions use fixed prefixes of the arrays and the reader rejects a full table. | Stores both complete arrays with their combined size, accepts a full table and restores complete entries from previous 32-bit files. A truncated file clears the counts. | The GCC 14.2 i386 round-trip failed before the change. The corrected full-table, old-format and truncated-file checks pass. The native arm64 round-trip and truncation checks also pass. |
| Follow banner without a next snapshot | [`cg_draw_mp.c`](../../src/PC/cgame_mp/cg_draw_mp.c), `CG_DrawFollow` | Reads the next snapshot's player flags without checking that a next snapshot exists. | Draws no follow banner until a next snapshot arrives instead of reading through a null pointer. | `CG_DrawGrenadeWarnings` in the same file tests `cg->nextSnap` before using it. |
| Effect attachment orientation | `FxPrimitives.c`, `FX_GetBoneOrientation` callers | Reads a Boolean result as an integer and casts the attachment record to an integer pointer. | Passes the attachment record with its declared type and uses the Boolean result when an effect loses its attachment. | `FxUtil.c` defines the function with a constant `FxBoltInfo` pointer and a `Bool` result. |
| Script field and builtin callbacks | `g_client_fields_mp.c`, `g_client_script_cmd_mp.c`, `g_scr_main_mp.c`, `g_funcs.h` and `scr_vm.c` | Several script callbacks fabricate a C return value or forward a value from a void stack-writing helper. | Returns script values on the VM stack and uses a void callback at dispatch. The entity-method path supplies its entity reference and the field access path supplies the client and field. | `VM_CandidateCompleteCall` consumes the VM state after dispatch. The field table invokes void setters and getters. |
| Boolean results read as integers | `common.c` (`QuitOnError`), `bg_weapons_load_obj.c` (`G_ParseWeaponAccurayGraphs`), `cl_console_mp.c` and `cl_scrn_mp.c` (`Sys_IsMainThread`) | Declares a function that returns a one-byte `Bool` as returning an integer and tests the whole result register, whose upper bits the function does not set. | Declares the `Bool` result, so the caller tests the byte the function returns. The Mac code is unchanged; the Windows build tests the byte. | `assertive.c`, `g_weapon_load_obj.c` and `win_threads.c` define the functions with a `Bool` result. |
| Menu list bounds | [`ui_main_mp.c`](../../src/PC/ui_mp/ui_main_mp.c), `UI_BuildServerDisplayList` (both copies), `UI_OwnerDraw` and `UI_OwnerDrawWidth` for the Join Server Game Type header and the game type label, `UI_FeederSelection` for the Create Server map list | Reads the game type and map lists at the saved `ui_joinGametype`, `ui_gametype` and `ui_currentNetMap` settings, which accept any non-negative number. The Join Server filter has no check, and the Game Type header compares with `>` where `>=` is needed, so a value equal to the count passes. A value at or past the end of the list, from a config file or the console, read past it. Join Server crashed on opening, and choosing a map, which Create Server also does on opening, stopped the preview cinematic named past the map list and wrote over that entry or crashed. CoD2x already resets the Join Server game type when the client disconnects, so there a typed value reaches it but a saved one does not. | A Join Server game type past the list filters as All, and the header resets it to All, as it already did for larger values. A game type label past the list reads as an entry with no name, which the label shows as All. A map position past the list has no preview to stop. Valid values behave as before. | `tests/lp64/ui/join_gametype.py` compiles the filter (both copies), the header, the label and its width, and the map selection out of the source with the address and undefined-behaviour sanitizers. Against `eb30f239` ten of nineteen cases fail: a null read for a value equal to the count and an index outside the 32-entry or 128-entry array for larger ones. All pass after the change. Mac OpenGL game windows, original shader cache: at `eb30f239` the Original edition stopped with signal 11 in the owner draw on opening Join Server with the setting at 6, the count, and with a bus error in the map selection on opening Create Server with `ui_currentNetMap 1000000`. After the change both editions opened both menus, the header read All at 6 and 2147483647 and listed both local servers, and Deathmatch (5) still listed only the Deathmatch one. |
| Create Server list bounds | [`ui_main_mp.c`](../../src/PC/ui_mp/ui_main_mp.c), `UI_Init` (the Mac and Windows copy) for `ui_netGametype`, `UI_OwnerDraw` for the Create Server game type (owner draw 245), `UI_RunMenuScript` for `StartServer` and `voteTypeMap` | Registers `ui_netGametype` with the game type count as its upper limit, but registering it again when the menus load after a change of mod keeps the first limit. With fewer game types the saved choice could name an entry past the new list; with more, the new ones could not be chosen. The game type owner draw resets the setting only for a value past the count, so a value equal to the count read the entry after the last one. Start Server and the vote menu's map type read the map list at `ui_currentNetMap` without a check; voteMap beside them has one. | The limit follows the list each time the menus load, and a choice past it is clamped as the first registration clamps a saved value. The owner draw resets any value outside the list, as the Join Server header does. Start Server and the map type vote do nothing for a map position outside the list. Valid values behave as before. The browser build keeps its own copy of the menu loading code; its registration is unchanged. | `tests/lp64/ui/join_gametype.py` compiles the owner draw, the registration and the code after it up to the arena list, Start Server and the map type vote out of the source with the address and undefined-behaviour sanitizers, with a stand-in for the dvar system that keeps a setting's first limit as `Dvar_RegisterVariant_impl` in `dvar.c` does. Against `1c7352fd` eight of the thirteen new cases fail: a null read for the owner draw at the count, the limit kept at 8 for three game types and at 4 for nine, Start Server and the vote sending a command for the empty entry at the position equal to the count and reading outside the 128-entry list for 2147483647. All 32 cases pass after the change in both editions. Mac Metal game windows, both editions, shader cache built by the app's setup in a private home: Create Server opens with its game types and maps listed; Start Server with `ui_currentNetMap 1000000` starts nothing and the game stays up; with `mp_toujane` chosen it starts a listen server on that map. |
| Local servers on the first refresh | [`cl_main_pc_mp.c`](../../src/PC/client_mp/cl_main_pc_mp.c), `CL_ServerInfoPacket` | Records a newly found local server with its refresh mark cleared. A Local refresh marks every local slot before it broadcasts, and only marked servers are pinged and listed, so the servers that answered stayed off the list until a second refresh marked them again. | The new entry keeps the mark. The servers that answer a Local refresh are pinged and listed by that refresh, as in the Mac 1.3 game. | The Mac 1.3 `CL_ServerInfoPacket` writes the new entry's other fields but not the mark byte, which `LAN_MarkServerDirty` and `CL_LocalServers_f` address at the same offset; its `CL_LocalServers_f` keeps the mark through the clear, as ours does. `tests/online/browser_packets.c`: the new `lan-refresh` case and the changed `lan-reset` case fail at `1c7352fd` and pass after the change in both editions. Mac Metal game windows with three dedicated servers on this Mac, reached through relays on 127.0.0.1 because the test sandbox cannot broadcast (each relay hands the client its server's answer right after the refresh's broadcast and then carries the pings): the 0.5.0 release game printed `0 servers listed in browser` and `3 servers not listed` after the first refresh, sent no ping, and listed the three only after Quick Refresh; with the change both editions listed all three after the first refresh. A broadcast on a real local network was not run. |
| Favourites before their answer | [`ui_main_mp.c`](../../src/PC/ui_mp/ui_main_mp.c), `UI_BuildServerDisplayList` (the Mac and Windows copy) | Join Game › Favorites judges every favourite, also one that has not answered yet, by the filters. A Refresh builds the list at once, before any favourite is asked, so a favourite whose row is still empty (a new one) or held no players at the last refresh is rejected by "show empty servers" off and marked done, and the client never asks it: it stays off the list even when it has players. A favourite listed on an old answer that now answers with nobody on it stays listed, and the player total adds every favourite's old or empty player number on each pass, also for servers that have not answered. The Mac 1.3 game does the same. | A favourite that has not answered stays to be asked and is judged on its answer; one a filter rejects leaves the list. The player total counts a server once it has answered. Internet and Local lists are unchanged: they already skip servers that have not answered. | `tests/lp64/ui/favorites.py` compiles the function out of the source with the address and undefined-behaviour sanitizers and drives a Refresh with controlled answers: against `ac5ec7ac` four of six cases fail (the new favourite is never asked, the total counts old numbers, a now-empty or silent favourite stays listed), and all pass after the change in both editions. Mac Metal game windows, both editions, with three dedicated servers on this Mac (two players, empty, one player) and "show empty servers" off: before the change Refresh printed `0 servers listed in browser with 0 players` and `2` then `3 servers not listed`, and the list stayed empty; with the change `1 servers listed in browser with 2 players` for the first two favourites and `2 servers listed in browser with 3 players` once the third was added, the empty server staying hidden. |
| Voice encoder switches | [`encode.c`](../../src/PC/groupvoice/encode.c), `Encode_SetOptions` | Passes a one-byte `char` to the Speex encoder for its voice-activity and transmission switches, where the encoder reads four bytes. The extra three bytes are whatever sits beside the variable; the low byte is 1, so both switches read as on. The Mac build already passed an `int`. | Passes an `int` on every build. Both switches stay on, as before, and the encoder no longer reads past the variable. | The Speex encoder reads both options with `*(int *)ptr` (`nb_celp.c`, `sb_celp.c`). The Windows programs cross-compile in the `cod2-build-win` container with the same warnings as before. |
| Movie folder listing | [`cod2x_policy.c`](../../src/PC/qcommon/cod2x_policy.c), `Cod2x_ConfigGame`, used by `FS_BuildOSPath_Internal` | CoD2x edition: during playback of a recording the movie folder of the game folder is added to the search path, and every file of that folder except an archive is read from main. The folder's own listing asks for an empty path, which fell under the same rule, so the game listed main instead of movie and never loaded the archives kept there. CoD2x 1.4.6.8 applies the rule only when a file is opened, so it lists movie. | An empty path keeps the movie folder: the archives a recording needs are loaded from there, as in CoD2x. Other files of the folder are still read from main. | `tests/cod2x/test_policy.c` checks the empty path; it fails against `ac5ec7ac` and passes after the change. Mac Metal, CoD2x edition: a recording made on a custom map kept only in the game folder's `movie` folder stopped with `Couldn't load maps/mp/mp_e052m.d3dbsp` before the change, and played after it, the search path listing the archive as loaded from the movie folder. |
| Mounted gun floor placement | [`g_misc_mp.c`](../../src/PC/game_mp/g_misc_mp.c), `G_PlayerTurretPositionAndBlend`, and [`cg_players_mp.c`](../../src/PC/cgame_mp/cg_players_mp.c), `CG_PlayerTurretPositionAndBlend` | Uses a downward trace that stops on other players. A player moving under the gunner can lift them above the ground and leave them there after moving away. | The server and observing clients exclude player bodies from that trace. The ground and other solid surfaces still support the gunner. | Mac Metal with the original shader path, both editions: two local clients and a dedicated server tested the same gun on Toujane. In the 0.5.1 build the gunner rose from 158.125 to 218.125 units and stayed there after the second player moved away. With the change the gunner remained at 158.125 before, during and after contact. The observing client also showed the corrected placement. |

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
| Map lump bounds | [`com_bsp_load_obj.c`](../../src/PC/qcommon/com_bsp_load_obj.c), `Com_LoadBsp` | Has an empty loop where lumps should be checked, so loaders trust any offset and length. | Refuses a map with a lump outside the file. An entity lump that runs past the end is cut at the end of the file and ends in a zero byte, so those maps still load. | `bsp` test; all 54 maps in the stock IWDs load unchanged. |
| Static model text | [`cm_staticmodel_load_obj.c`](../../src/PC/qcommon/cm_staticmodel_load_obj.c), `CM_LoadStaticModels` | Copies entity keys and values into 64-byte buffers with `strcpy`. | Copies with `I_strncpyz`. | The longest such text in the 54 stock maps is 49 characters. |
| Mover times | [`g_scr_mover_mp.c`](../../src/PC/game_mp/g_scr_mover_mp.c), `SetupVelocityTrajectory`, `ScriptMover_Updatemove`, `ScriptMover_SetupMove` | A script time under 1 ms becomes a 0 ms duration that an accelerating or timed move divides by, giving infinite or not-a-number positions. | Where the duration is divided by, a positive time under 1 ms gives 1 ms. Other conversions are unchanged. | `mover` test; ordinary times convert as before. |
| Zero-length trajectories | [`bg_misc.c`](../../src/PC/bgame/bg_misc.c), `BG_EvaluateTrajectory`, `BG_EvaluateTrajectoryDelta` | Divides by a zero duration for accelerating, decelerating and sine moves. | Returns the start position for an accelerating or decelerating move of zero length, and evaluates a zero-length sine move at its start phase. | `mover` test. The Toujane replays and snapshot wire still match the licensed server. |
| printentities needs cheats | [`g_cmds_mp.c`](../../src/PC/game_mp/g_cmds_mp.c), `ClientCommand` | Any player can print the whole entity list to the server console and log. | Does nothing unless cheats are on, like `entitycount`. | `commands` test. |
| Hud enum error bound | [`g_hudelem_mp.c`](../../src/PC/game_mp/g_hudelem_mp.c), `HudElem_SetEnumString_impl` | Builds the error text from a script string with `sprintf` and appends the list of allowed values with a full-buffer allowance on each append. | Bounds both the initial message and the append. A long message fits the buffer and ordinary errors show the same text. | The Windows compiler diagnosed the append. The `format_calls` test checks its destination bound. |
| Animtree name bound | [`scr_animtree.c`](../../src/PC/script/scr_animtree.c), `Scr_LoadAnimTreeInternal` | Builds the animtree file name with `sprintf`. | Uses `Com_sprintf`; a cut name is not found through the existing error path. | Source inspection. |
| Field file name bound | [`scr_variable.c`](../../src/PC/script/scr_variable.c), `Scr_AddFields` | Builds the field file name with `sprintf`. | Uses `Com_sprintf`. | Source inspection. |
| Effect file name bound | [`FxScheduler_load_obj.c`](../../src/PC/EffectsCore/FxScheduler_load_obj.c), `FX_ParseEffectFile` | Builds the effect file name with `sprintf`. | Uses `Com_sprintf`. | Source inspection. |
| String file name bound | [`stringed_interface.c`](../../src/PC/stringed/stringed_interface.c), `SE_R_ListFiles` | Builds two string file paths with `sprintf`. | Uses `Com_sprintf`. | Source inspection. |
| Accuracy graph name bound | [`g_weapon_load_obj.c`](../../src/PC/game/g_weapon_load_obj.c), `G_ParseWeaponAccuracyGraph`, `G_ParseWeaponAccurayGraphs` | Builds the graph file paths from weapon data with `sprintf`. | Uses `Com_sprintf`. | Source inspection. |
| Command reply and vote text | [`g_cmds_mp.c`](../../src/PC/game_mp/g_cmds_mp.c), `ClientCommand`, `Cmd_CallVote_f`, and [`g_main_mp.c`](../../src/PC/game_mp/g_main_mp.c), `CheckVote` | Builds responses and queued vote text through a shared scratch string. | Bounds the reply and keeps the closing quote. Queued votes have room for the command and terminating newline. | `format_calls` checks the reply and both vote paths. |
| Authorization and match summary text | [`sv_client_mp.c`](../../src/PC/server_mp/sv_client_mp.c), `SV_AuthorizeRequest`, and [`sv_main_mp.c`](../../src/PC/server_mp/sv_main_mp.c), `SVC_GameCompleteStatus` | Formats replies through a shared scratch string and copies the game name without a destination bound. | Formats into caller-owned buffers with room for the fields the server already accepts. The match summary uses the same capacity as the ordinary status reply. | `format_calls` checks the game-name copy and both reply formatters. |
| Original edition item mask | [`cg_weapons.c`](../../src/PC/cgame_mp/cg_weapons.c), `CG_RegisterItems` | Original copies the item mask without a destination bound. | Original fits the item mask to the destination and reads only the supplied mask bytes. CoD2x retains its existing overflow error. | `format_calls` checks the Original bounds. `items` exercises the Original bounds and the CoD2x rejection under ASan. |
| Model and shellshock paths | [`cg_weapons.c`](../../src/PC/cgame_mp/cg_weapons.c), model registration, and [`cg_shellshock.c`](../../src/PC/cgame_mp/cg_shellshock.c), `CG_LoadShellShockDvars` | Builds client asset paths with an unbounded formatter or the shared scratch string. | Bounds these paths, preserving the shellshock extension. | `format_calls` checks seven model paths and the shellshock loader. |
| Map and arena names | [`files.c`](../../src/PC/qcommon/files.c), `FS_GetMapBaseName`, and [`ui_gameinfo_mp.c`](../../src/PC/ui_mp/ui_gameinfo_mp.c), `UI_LoadArenas` | Copies map base names and formats arena paths without destination bounds. | Fits the names to their buffers. Keeps the map prefix, extension and percent-character handling for ordinary names. | `format_calls` checks both bounds. |
| Impact effect diagnostics | [`cg_effects_load_obj.c`](../../src/PC/cgame/cg_effects_load_obj.c), `CG_RegisterImpactEffectsForDir` | Formats parser messages into the shared scratch string. | Cuts long diagnostic text to the size of a caller-owned buffer and reports the parse problem. | `format_calls` checks all four diagnostics. |
| Model detail names | [`xmodel_load_obj.c`](../../src/PC/xanim/xmodel_load_obj.c), `XModelLoad` | Copies detail names without a destination bound or a check that the name ends in the file. | Cuts the name to the storage limit and advances over the whole file field. Refuses incomplete configuration headers. | `format_calls` checks the file and destination bounds. |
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
| Game state arrival line | [`cl_parse_mp.c`](../../src/PC/client_mp/cl_parse_mp.c), `CL_ParseGamestate` | Prints nothing when a game state arrives, so a log cannot tell a game state that never came from one that came and stopped later. | Prints one line when a game state arrives (outside demo playback) and one when its server settings are applied, with the message number, the connection state and whether the server is pure. Console text only. | Local relay runs of the stalled map change. |
| File read count | [`com_files.c`](../../src/PC/universal/com_files.c), `FS_Read` (the Mac and Windows copy) | Loops until the count reaches zero and passes the count to the system read, and to the IWD read, as an unsigned number. A negative count read the rest of the file into the caller's buffer. | A count below zero reads nothing and returns 0, as a count of zero did; the file position does not move. The browser build's copy already did this. | `file_read` test: against `1c7352fd` counts -1, -4096 and the most negative value give a heap-buffer-overflow write of the 4 KB file into a 64-byte buffer, and the IWD read is asked for 4294967295 and 2147483648 bytes; after the change none reads and the next ordinary read starts at the beginning, in both editions. |
| Files shorter than their header | [`com_sndalias_load_obj.c`](../../src/PC/universal/com_sndalias_load_obj.c), `Com_LoadVolumeFalloffCurve`, `Com_LoadSoundAliasFile` (volume groups); [`g_combat_mp.c`](../../src/PC/game_mp/g_combat_mp.c), `G_ParseHitLocDmgTable`; [`bg_weapons_load_obj.c`](../../src/PC/bgame/bg_weapons_load_obj.c), `BG_LoadWeaponDefInternal`; [`g_weapon_load_obj.c`](../../src/PC/game/g_weapon_load_obj.c), `G_ParseWeaponAccurayGraphs` | Each reads a fixed header word, compares it, then reads the file's length minus the header into an 8 KB stack buffer and ends it with a zero at that length. A file shorter than its header, which a mod can carry, is read only in part, so the compare also sees whatever the stack held; when that matched, the length went negative and the zero was written before the buffer. | A file whose header cannot be read whole is refused with the loader's existing message for a file that is not of its kind ("does not appear to be a …"): an error for the volume groups file and the damage table, as for a wrong header, and a warning that skips the file for the others. Game and mod files, which carry the whole header, load as before. | `file_read` test, which leaves the header word on the stack before each load as an earlier call can: against `1c7352fd` all five loaders write the zero at index -3 of their 8 KB buffer; after the change each is refused, and a header-only file, a genuine file and a wrong header read as before, in both editions. Mac Metal game windows: listen servers and dedicated servers on `mp_toujane`, `mp_carentan` and `mp_burgundy` load the stock weapons and damage table with no refusal. |

The shared `va()` limit and its error behavior remain in place.

## Other differences from the source check

| Entry | Source and functions | Upstream | CoD2 Unbound and player impact | Evidence |
| --- | --- | --- | --- | --- |
| Directory name alias | [`mac_common.c`](../../src/Mac/Main/mac_common.c), `Sys_ListFiles` | Reads `d->d_name` directly. | Reads the same directory entry through a local `name` alias. No legacy behavior change. | The stripped Linux i386 object matches upstream. |
| DPVS cell declaration | [`r_dpvs.c`](../../src/PC/gfx_d3d/r_dpvs.c), `R_AddWorldSurfacesDpvs_impl` | Initializes `cell` in its declaration. | Declares `cell` separately so the native code can select an alternate value. The legacy branch still makes the same call and assignment. No legacy player effect. | The stripped Linux i386 object matches upstream. |
| Vertex color block | [`rb_shade.c`](../../src/PC/gfx_d3d/rb_shade.c), `RB_CopyVerticesWithColorConvert` | Issues the conversion call as a bare statement. | Wraps the same call in an extra block in the legacy branch. No legacy player effect. | The stripped Linux i386 object matches upstream. |
| Depth target predicate | [`rb_state.c`](../../src/PC/gfx_d3d/rb_state.c), `RB_SetRenderTarget` | Places the closing parenthesis on the pointer-comparison line. | Places it after the native-only clauses. The legacy predicate is the same pointer comparison. No legacy player effect. | The stripped Linux i386 object matches upstream. |
| File handles and removal | [`com_files.c`](../../src/PC/universal/com_files.c), `FS_HandleForFile`, `FS_Shutdown`, `FS_Read`, `FS_DisplayPath`, `FS_OpenFileOverwrite`, `FS_WriteFile`, `FS_FOpenTextFileWrite`, `FS_FOpenFileAppend` | Spells the handle bounds as 61 and 74 and calls `remove` directly on write failure. | Expresses the same bounds arithmetically and calls `FS_Remove`, which forwards to libc `remove` on the legacy path. No legacy player effect. | The stripped Linux i386 object matches upstream. |
| Sound global expression | [`snd_driver.c`](../../src/PC/win32/snd_driver.c), `SND_StartAlias2DSample`, `SND_StartAlias3DSample`, `SND_StartAliasStreamOnChannel`, `SND_Update3DChannel`, `SND_InitDriver`, `SND_SetStreamChannelFromSaveInfo` | Dereferences the imported sound-global pointer directly. | Parenthesizes the same dereference in the macro that selects the native or legacy pointer. No legacy player effect. | The stripped Linux i386 object matches upstream. |
| Ban-list symbol spelling | [`bss.c`](../../src/blobs/bss.c), file-scope `g_banIPs_dvar` alias | Emits the ELF symbol spelling in the assembly alias even on Apple i386. | Emits leading underscores for Mach-O and 32-bit native PE, matching those ABIs. This affects symbol resolution at link time. | Both Apple i386 source projections show the prefix change. The Linux i386 object matches upstream. Mach-O i386 linking was outside the comparison. |

## Native audio output

| Entry | Source and functions | Previous native output | Current native output | Evidence |
| --- | --- | --- | --- | --- |
| Mixer lock contention | [`macos_audio.c`](../../src/platform/macos_audio.c), `RenderOutput`, `PrepareSample`, `AIL_load_sample_buffer` | A busy audio lock made the Mac and Windows callbacks return a full buffer of zeros and left the playback cursor where it was. | Game-side decoding and cleanup run outside the mixer lock. Each callback mixes the published audio state directly into the requested buffer, including while a game-side operation holds the control lock. | The device-free native output test holds the control lock while rendering eight buffers. The old code returned eight silent buffers. The current callback returns the expected consecutive source samples. |

## Windows Direct3D 9 rendering

| Entry | Source and functions | Reconciled behavior | Windows Direct3D 9 behavior | Evidence |
| --- | --- | --- | --- | --- |
| Dynamic vertex colours | [`rb_shade.c`](../../src/PC/gfx_d3d/rb_shade.c), `RB_CopyVerticesWithColorConvert` | The byte converter reverses the mark's A, R, G, B bytes. The native OpenGL path rotates them to R, G, B, A for two vertex layouts. | Strides `0x20` and `0x44` use the byte converter and supply B, G, R, A to Direct3D. | Mark producer and vertex upload source. |
| Uncached skinned vertex colours | [`rb_tess.c`](../../src/PC/gfx_d3d/rb_tess.c), `RB_TessXModelSkinned`, and [`rb_shade.c`](../../src/PC/gfx_d3d/rb_shade.c), `RB_CopyVerticesWithColorConvert` | Cached skinned colours reach the device unchanged. The dynamic upload converted colours for the same skinned data when the cache was bypassed. | Skinned vertices retain the colour bytes emitted by skinning in both paths. Other vertices in a mixed draw batch keep their existing conversion. | Skinning output, cache binding and dynamic upload source. |
| Adapter video modes | [`r_init.c`](../../src/PC/gfx_d3d/r_init.c), `R_InitNativeDisplayModes` | The Windows menu took a shared list that included fixed sizes. | Lists unique sizes of at least 640 × 480 from the selected Direct3D adapter and enumerates its refresh rates. A window uses the adapter under its saved position. | Mode enumeration, enum registration and adapter selection source. |
| JPEG texture colours | [`win_jpeg.c`](../../src/win32/win_jpeg.c), `WinJpeg_Decode` | Widens the JPEG library's R, G, B rows with an opaque alpha channel. | Widens to B, G, R, A for `D3DFMT_A8R8G8B8`, preserving the picture's red and blue channels. | JPEG component definitions and the raw image upload format. |
| Saved-screen blur | [`rb_backend.c`](../../src/PC/gfx_d3d/rb_backend.c), `RB_BlendSavedScreenCmd` | The quad reverses the vertical coordinates for a bottom-row-first screen copy. | Uses top-to-bottom coordinates for the top-row-first Direct3D copy and the existing half-pixel-biased 2D projection. | The `StretchRect` copy, saved target dimensions and `RB_Set2D` projection. |
| Hardware gamma opt-out | [`r_init.c`](../../src/PC/gfx_d3d/r_init.c), `R_SetColorMappings`, and [`win_d3d9.c`](../../src/win32/win_d3d9.c) | The reconciled backend skips setting gamma when `r_ignorehwgamma` is on. The native backend bypassed that check and forced gamma support. | Respects the device capability and the dvar for startup and live changes. Restores the saved ramp when the player opts out or closes the device. | Native startup, dvar update and shutdown paths. |
| Hardware gamma recovery | [`win_d3d9.c`](../../src/win32/win_d3d9.c), `Win_D3D9_CheckGammaRamp`, and [`r_init.c`](../../src/PC/gfx_d3d/r_init.c), device recovery | Submits a ramp without reading back the result. | Checks the swap-chain ramp after a gamma change, renderer restart, device reset or focus return. Reapplies a mismatched ramp and bounds retries when the driver declines it. | Direct3D ramp readback and renderer lifecycle source. |
| Multisample quality | [`win_d3d9.c`](../../src/win32/win_d3d9.c), `Win_D3D9_MultisampleLevels`, and [`r_init.c`](../../src/PC/gfx_d3d/r_init.c), device creation and reset | Uses the highest quality level reported for the back-buffer format. The Windows build previously always selected index zero. | Uses the highest level supported by both the back buffer and its depth-stencil surface on the selected adapter. A driver that reports fewer depth levels can limit the selection. Device reset uses the quality selected at creation. | Startup logs the reported color level count, the usable count and the selected index. Physical driver results are pending. |
| GPU synchronization | [`rb_backend.c`](../../src/PC/gfx_d3d/rb_backend.c), `RB_IsGpuFenceFinished` and `RB_ExecuteRenderCommands`, and [`r_init.c`](../../src/PC/gfx_d3d/r_init.c), device creation and reset | The Windows build polled a stand-in that always completed. | A device-owned event query implements the beginning-of-scene and before-present waits. Explicit waits stop if a driver keeps returning pending past the signed cycle limit. If the driver cannot create an event query, the renderer logs that and continues. | Query lifecycle and frame call sites. Hardware timing and device recovery checks are pending. |
| CoD2x film colour | [`r_cod2x_film.c`](../../src/PC/gfx_d3d/r_cod2x_film.c), [`r_rendercmds.c`](../../src/PC/gfx_d3d/r_rendercmds.c), [`win_film.c`](../../src/win32/win_film.c) | The Mac clients apply the enabled film controls to the completed scene before the HUD. | The Windows CoD2x Direct3D 9 client applies the same controls. It uses scene depth for separate sky saturation when depth is available. DirectX 7 mode skips the pass. | A Direct3D 9 device under Wine compiled the film shader, read back the expected world and sky pixels from the graded region, and kept the surrounding pixels, alpha, viewport and shader constants. Physical Windows colour and multisample comparisons are pending. |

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

## Mac multiplayer menu parity

Original multiplayer identifies itself as 1.3 and CoD2x as 1.4.6.8. The
download screen uses each edition's original text scale, 0.50 in Original
and 0.35 in CoD2x. Both show the file name, progress, transfer rate, estimated
time left and copied and total sizes.

The Mac game browser keeps the PunkBuster labels and reads the flag each
server advertises. The native Mac game does not run PunkBuster.

## Native startup dialogs and server links

Native Mac and Linux builds use the original English startup messages when
their localization file cannot supply a message. The Linux dedicated server
prints those messages to stderr. Windows already uses the same fallback table.

On the Mac, the game accepts server links during startup, including while it
waits for the player to answer an early dialog. The game keeps the links in
arrival order and submits each one once after startup. Original 1.3 still
checks the saved machine settings. CoD2x keeps its existing behavior of
recording the current hardware without prompting.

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
  "reviewed": "da57280b018913899204296da9593e3ac7fe7caf",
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
      "id": "Mounted gun floor placement (server)",
      "source": "src/PC/game_mp/g_misc_mp.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/game_mp/g_misc_mp.c.o"]
    },
    {
      "id": "Mounted gun floor placement (client)",
      "source": "src/PC/cgame_mp/cg_players_mp.c",
      "objects": ["CMakeFiles/cod2_objs.dir/src/PC/cgame_mp/cg_players_mp.c.o"]
    },
    {"id": "Weapon file shorter than its header", "source": "src/PC/bgame/bg_weapons_load_obj.c"},
    {"id": "Sound global expression", "source": "src/PC/win32/snd_driver.c"},
    {"id": "Ban-list symbol spelling and script parser counter size", "source": "src/blobs/bss.c"},
    {"id": "Image filter pass limit", "source": "src/PC/gfx_d3d/rb_imagefilter.c"},
    {"id": "Voice encoder switches", "source": "src/PC/groupvoice/encode.c"},
    {"id": "Movie folder listing", "source": "src/PC/qcommon/cod2x_policy.c"},
    {"id": "Maps referenced by a non-pure CoD2x server", "source": "src/PC/qcommon/cod2x_policy.h"},
    {"id": "Void shader helpers", "source": "src/Mac/DirectX_9/CDirect3DPixelShader.c"},
    {"id": "Void video card helper", "source": "src/Mac/Main/mac_configure.c"},
    {"id": "Void preferences writer", "source": "src/Mac/Tools/MacPreferences.c"},
    {"id": "Script weapon comparison declaration", "source": "src/PC/game_mp/g_client_script_cmd_mp.c"},
    {"id": "Unused entity attachment mask", "source": "src/PC/game_mp/g_utils_mp.c"},
    {"id": "Socket option buffer type", "source": "src/PC/win32/win_net.c"},
    {"id": "Zero compression links", "source": "src/PC/qcommon/huffman.c"}
  ]
}
```
