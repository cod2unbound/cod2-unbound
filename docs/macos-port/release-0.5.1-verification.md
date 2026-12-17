# CoD2 Unbound 0.5.1 verification

Recorded on 13 and 14 December 2026. See the
[release notes](../../CHANGELOG.md#051---2026-12-14). The fixes were seen
on an Apple silicon Mac (Metal and OpenGL builds of both editions), on a
Windows 11 x64 virtual machine that draws in software, and on a Windows 10
22H2 PC with integrated Intel graphics. Each check used made-up game
folders, profiles, names and servers on loopback; nothing joined an
internet server.

## For players

**On Windows, the game's resolution list now comes from your display, as in
the original game.** On the Windows 10 PC the console's `r_mode` list was
exactly the 17 sizes the display adapter reports from 640×480 up, and both
`vid_restart`s applied. In the virtual machine the list started at
1024×768, matching its adapter; an unlisted 1600×900 became 1440×900 and a
listed 1312×848 was accepted.

**On Windows, keypad Page Up and Page Down scroll the scoreboard.** On the
PC, in both editions on a listen server with 40 test clients, keypad 9 and
3 scrolled the open scoreboard like Page Up and Page Down, with Num Lock on
and off; a bind on those keys ran with the board closed and was swallowed
with it open. The virtual machine showed the same in both editions.

**On Windows, the `r_gpuSync` setting works, as in the original game.** A
renderer trace on the PC showed no query at 0, a query before the scene at
1, and a query between the end of the scene and the swap at 2 and 3. At the
default setting, 3, Direct3D 9 in exclusive full screen averaged 4.03 ms a
frame in Original and 7.06 ms in CoD2x, against 4.00 and 6.85 ms at 0.
Three exclusive switches away and back each recovered the device, followed
by two clean `vid_restart`s.

**On Windows, Ctrl+Enter and Ctrl+Shift+Enter work right after Settings
closes.** In the virtual machine, on the Windows 11 and the forced
Windows 10 launcher paths, both shortcuts pressed 50, 100, 250 and 500 ms
after Settings closed each started the expected command. The launcher's
own trace shows its window back in front about 40 ms after Settings
closes; nothing is pressed before that.

**On Windows, Setup and Settings refuse a game folder whose path is too
long for the game to open, and say what to do.** In the virtual machine,
on both launcher paths, Setup refused a 161-byte folder with the Mac's
sentence and accepted 160 bytes. With a 161-byte folder saved earlier,
Settings showed "Path too long", and Launch, Join and a hosted-server
start each refused with the same sentence; no game or server process
started. Both clients reached the menu and loaded Toujane from a real
game copy at 160 bytes.

**On Windows, Setup's Continue becomes available as soon as the config
step shows Ready.** In the virtual machine, Continue was enabled at the
first sample showing Ready, in dark and light, on both launcher paths, and
Setup finished.

**Join Server: a saved Game Type filter outside the list no longer crashes
the game.** On the Mac, a build of the commit before the fix crashed on
opening Join Server with `ui_joinGametype` at 6. With the fix, both
editions opened Join Server at 6 and at 2147483647 with the header reading
All and both local test servers listed. The menu test built from the game's
own code passed its 19 cases in both editions.

**Join Server: servers on your local network appear on the first refresh.**
On the Mac, with three local dedicated servers answering, the 0.5.0 game
listed none after the first refresh and all three only after a second; the
fixed game listed all three after the first, in both editions. In the
Windows virtual machine both editions listed both local test servers on the
first refresh. A broadcast over a real network card was not tried.

**Create Server: a saved map choice outside the list no longer crashes the
game, and after switching to a mod with fewer game types, the game type
and map stay within their lists.** On the Mac, a build of the commit
before the fix crashed on opening Create Server with `ui_currentNetMap` at
1000000; with the fix it opened with the first map selected, and Start
Server at that value started nothing while a listed map started a listen
server, in both editions. The mod switch was checked with the menu test
built from the game's own code: 32 cases pass in both editions, where the
commit before the fix kept the old game type limit and failed 8. The
switch between two mods was not done in a game window.

**A damaged recording is refused instead of crashing the game.** On the
Mac, a recording with one message length set to -2 crashed a build of the
commit before the fix; with the fix both editions showed the error over the
main menu, stayed up, and played a genuine recording afterwards. The
genuine recording played the same 1015 frames before and after the fix.

## Known limitations

**The first update the Windows launcher installs by itself.** A launcher
in players' hands accepts only an update signed by the project and checks
its revocation online, so before the release the whole in-app update could
only be run with test builds and a test signature. In the virtual machine,
on both the Windows 11 and the Windows 10 launcher paths, a test launcher
built from 0.5.0's code installed five updates in a row from its own
shortcut, and an update interrupted by a Windows restart was resumed. On
the Windows 10 path Setup with recovery then restored the earlier version
with the sample key still readable. With the virtual machine online, the installed 0.5.0 launcher's
own checks accepted the signed 0.5.1 Setup: the release list offered it,
its `SHA256SUMS` line, size and version matched, and the publisher check
passed with revocation checked for the whole chain. Offline, the same
publisher check refused it because revocation could not be checked.

**Anti-aliasing quality and the window's display.** The PC's driver offers
one quality level for 2×, 4× and 8×; the game logged `1 color quality
levels, 1 usable, using quality 0` at 2× and 4×, windowed and exclusive,
the same level as 0.5.0. The virtual machine's driver also offers one. Both
have one display, so the choice of display for a window was seen only as
the window opening at the saved position on that display.

## Technical

**On Windows, the game log names the graphics card, and a dedicated server
says it has no display.** On the PC both clients named the Intel adapter
at ordinal 0, matching the adapter probe; both dedicated servers logged `No
display (dedicated server)`. The virtual machine named its software
adapter.

**On Windows, models skinned outside the skin cache keep their vertex
colours, and static-model buffers are locked as the original locks them.**
On the PC, with `r_skinCache` 1 and 0 in both renderers, the cached and
uncached paths drew the same materials and the hands' colour matched (mean
difference 0.3 of 255). `r_smc_flush` on Carentan in both renderers logged
no buffer-lock error.

**On Windows, a 1 ms wait in the game lasts about 1 ms instead of a whole
system clock tick.** On the PC a 1 ms wait through the C library's
`nanosleep` took 15.5 ms and through Windows' own `Sleep` 1.25 ms. With the
change, `r_gpuSync 3` in Direct3D 9 dropped from 14.75 to 4.03 ms a frame
in Original and from 15.10 to 7.06 ms in CoD2x; a dedicated server idle on
Toujane for 30 seconds used no measurable processor time, as before.

**Reading a file: a negative byte count reads nothing, and weapon, sound
and damage tables shorter than their header are refused.** The file read
test built from the game's own code passed 26 cases in both editions; the
commit before the fix failed 10 with memory errors.

**The Windows server download's README shows how to check the download.**
In the virtual machine its first step, run as written in Windows
PowerShell 5.1, matched both SHA-256 values; on a test package the
catalogue signature check stopped, and on the release package it read
Valid. Steps 2 and 3, run as written on a test package, started both
editions' servers and answered a status request with mp_toujane.

**Mac and Windows packages are built from the same release commit.**

## Windows package

- Setup, the server ZIP and its catalogue match `SHA256SUMS`. The build
  made 287 signatures with one signer and found every signed file carrying
  it. In the virtual machine 343 signatures in the downloads and the
  installed copy were valid and time-stamped: 290 of the project's and 53
  of the Windows App SDK's. The repository's publisher check passed.
- Setup, the launcher, both clients and both dedicated servers report
  0.5.1. A silent per-user install listed CoD2 Unbound 0.5.1 in Windows'
  installed programs, Settings > About read Version 0.5.1, and both
  editions started from the installed copy through the launcher and reached
  the main menu with the Direct3D 9 renderer. With both report questions
  declined, all three sharing switches read Off, no usage journal or crash
  report was kept, and the virtual machine had no network. Uninstall removed the
  install folder and the programs entry and kept the player's data.
- 0.5.0's Setup and then 0.5.1's Setup run over it, as a player who
  downloads Setup by hand would do: the second Setup installed into the
  same folder with the same 566 files, left the 16 player-data files and
  the saved CD key unchanged, and the launcher opened at Home without
  asking Setup again. About read Version 0.5.1, Launch reached the Original
  menu, and uninstall removed everything it had installed.
- The whole test kit ran once on each launcher path, 156 steps each, with
  the update steps above passing. The failures came from the virtual
  machine: its display offers no 640×480, so the game ran at 1024×768 and
  the kit's 640×480 picture checks for the Harbor water and saved
  recordings could not compare; the Start menu and Explorer "Open with"
  shell checks cannot run there; and one of three Alt+Tab attempts timed
  out. The PC lists 640×480.

## Mac package

- Apple accepted the app (submission `d8281c4f-f173-4cba-97e7-d19c9dcaaa77`)
  and the disk image (submission `009091bb-58e9-4ea1-a2d7-6c9f9fb0fed1`).
  Both were stapled. The app from each archive passed the strict signature,
  Gatekeeper, staple and bundle checks, and the two apps are identical. The
  launcher, its embedded metadata and the game helper report 0.5.1.
- Both archives match `SHA256SUMS`. The app had 41 components and the disk
  image 47, with zero unexpected or missing components. The final content
  check passed for 89 files. The SDL, shader and Metal libraries match the
  0.5.0 package byte for byte.
- The only launcher change is the 0.5.1 text on Home and in What's New.
  Both were captured again in dark and light at the standard and the
  minimum window size: 80 shapes checked, no findings.

## Packaged Mac app

The app ran from the notarized disk image. Each run used a private home,
made-up names and loopback servers on Toujane, and drew with the original
shaders: on OpenGL from a cache built by the packaged shader generator
(834 shader and constant files verified), on Metal compiled in the game.

- All six packaged programs passed the smoke test; each client showed its
  window title and loaded Toujane.
- Launch opened the game's menu and Join reached the Toujane briefing with
  the server logging the player as active, in both editions with both
  renderers: eight runs.
- What's New showed "CoD2 Unbound 0.5.1" with the release text.
- Join Server with a saved Game Type of 7 showed All, and both local
  servers appeared on the first Local refresh, in both editions. The CoD2x
  edition resets that setting when it starts, so there the value was typed
  after the start.
- Create Server with a saved map position of 64 started nothing, and
  choosing Toujane started a listen server, in both editions.
- A damaged recording showed its error over the menu, the game stayed up,
  and a genuine recording played afterwards, in both editions.
- Not run: an update from the installed 0.5.0 app to 0.5.1. A released
  launcher asks only the public release list, so this can be seen only
  after the release. The launcher's own update tests against a local
  release list passed.
