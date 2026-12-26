# CoD2 Unbound 0.6.2 verification

Recorded on 26 December 2026. See the [release
notes](../../CHANGELOG.md#062---2026-12-26). It is one release for Mac, Windows
and the browser.

The checks ran on an Apple silicon Mac, in Chrome for Testing without a window on the
same Mac, and on a Windows 11 virtual machine that draws in software and has no
network. Unless a point says otherwise, the servers, names and recordings were made
for the test and ran on the same computer. "Test" below means an automated check
without a window.

## Join codes

The three launchers write and read the same codes; one list of cases holds them
together. Every single wrong character, and every two neighbours that changed places,
was refused in the test. In the browser a right code, a wrong one, a silent one and one
of a home network were typed into Connect to Address and looked at. On the Mac they were
looked at in pictures of the finished screens.

**Not checked:** a code sent by one player and used by another on a second computer.

## Is my server in the public list?

The four answers (looking, seen, not seen, no answer) were tried on the Mac against a
stand-in on the same computer. Then the two questions the page asks were put to the real
lists once: they said which internet address the Mac has and sent the whole list, 582
servers for CoD2x and 417 for the original game. That run also found that the real list
writes the address in quotation marks, which the first version of this page did not
understand; it was repaired before this release.

**Not checked:** a public server of ours seen in the real list through a home router.

## The numbers of a recording

Kills, deaths, head shots, first kills, rounds and the reasons they ended were compared
with what the recordings say, for eleven recordings made for the test, up to an hour long
with 37 players. A file cut at every byte and 55,000 damaged ones ended without a crash.
The page and the saved files were looked at on the Mac and in the browser.

## Recordings in the game

In both editions, with Metal and with OpenGL, a player who was not on the next map was
followed again as soon as they were there, and a line said so in between. An icon was
gone at 30 and 50 units from the camera and still there at 70 and 150. After a jump the
legs of running players were within a twentieth of a step of straight playback, at most
an eighth; before it was up to four tenths. A muzzle flash can still start one picture
earlier or later than in straight playback, as it does between two playbacks.

## Colors on the Mac

With `r_skinCache 0` soldiers had red and blue exchanged. With OpenGL the picture is now
the same as with the default, in every byte, and with Metal but for a few points. With
the default setting nothing changed in any byte. An ordinary match does not fill that
memory; more than twenty soldiers close by in one picture do.

## The launchers

**A complete game folder.** A folder whose download was finished is taken, one that
stopped in the middle is refused, by the download tool's own record. Fourteen forms of
that record were tried in a test, a real one among them.

**A found update.** After the launcher was closed and opened again it was offered without
a new question to the network. A version that had gone from the list was not installed,
and the launcher said so. This was seen in tests, with a stand-in list.

**A large mod.** One with 65,535 entries was read in 0.27 seconds on the Mac, 4.8 before.

**The Windows screens.** In the running launcher on the virtual machine: Connect to
Address with a right code, a wrong one, small letters and no dash; the page of a running
server with all four answers about the public list and with a server for the own network
only; a recording's page with its players and one player's page, up to 71 rounds; a
finished and an unfinished download as the game folder; a found update after the launcher
was opened again, and one that had been taken from the list. Most were looked at dark at
normal size, and the pages of a recording and of a server also light and with text at 200
percent. The server list kept every row in its place while servers answered, at 150 and
200 percent.

**A server after a crash.** The launcher was ended while its server ran. The server did
not start again, five times of five, since 0.5.0. That is repaired.

**A changed Setup.** The last byte of the signed 0.6.1 Setup was changed. Windows still
calls such a file valid, because no part of the program differs. The launcher refused it
and installed nothing.

**The uninstaller.** With a Recycle Bin too small for some files it said so, then that the
program was removed, and only then opened the folder of those files, in front.

**Not checked on Windows:** what a join code's server answers, because the machine has no
network; saving a recording's numbers through the window, of which only the contents of the
file are tested; Add Map with a mod of several hundred maps; high contrast and a screen
reader on the new pages; closing the launcher several hundred times.

## The browser version

After a slow match in a running game, in view, the hint for a smaller render scale came
once; after one in a hidden tab it did not come.

## The finished packages

All three are built from commit `80d4c83f5`, which carries the tag `v0.6.2`.

**Mac.** The app and the disk image are signed and accepted by Apple. The zip and the disk
image hold the same app, and no file in it names a personal path. The update
code built from the source of 0.6.1 took it from a list on this Mac, and refused a file
with one changed byte. From the disk image both dedicated servers answered, and all four games
(both editions, OpenGL and Metal) loaded mp_toujane with the original shaders and quit
cleanly. From the finished launcher a local server was joined in both editions.

**Browser.** The final package was set up in two browsers from a game folder. In both
editions one hosted a match and the other joined it, and both played on after the line had
been cut for ten seconds.

**Windows.** All 344 signatures in the package are valid and time-stamped. A fresh install
said 0.6.2, both editions reached the menu with Direct3D 9 and loaded mp_toujane, and
uninstalling left no program folder and no entry. Over the released 0.6.1 all 16 files of
a made-up player and the stored key stayed unchanged, and setup was not asked again. From
the button, a launcher made from the source of 0.6.1 installed the signed 0.6.2 and it
opened again by itself after 29 seconds. A 0.6.2 Setup with one changed byte, in the
middle or at the very end, was refused by the launcher's update code, although its
checksum was in the list. The installed program was looked at in dark: Connect to Address
with a right and a wrong code, a recording's players, the hosting page and About.
DirectX 7 was not started from this package.

## After it was public

**The update.** Three copies of the released 0.6.1 for the Mac updated themselves to 0.6.2
from the internet, with 0.6.1's code: once with everything reachable, once without GitHub,
and once without GitHub's files. Signature and Apple's check were right each time.

**The live browser version.** Two browsers on one Mac used the public site. In both
editions one hosted a match and the other joined it. With nothing but the join code the
second one was told that the server answered, and was in the match seven seconds after
Join. One public server was joined in each edition; both stayed connected.

## Automated checks

All of these ran on 26 December on the release's source, without a failure:

- 109 engine test commands for both editions, memory and address checks among them.
- The platform tests that open windows, with and without memory checks.
- Menus, sound, water, 62 model and 128 image files, damaged ones included, in both
  editions.
- 1,702 tests of the browser version's pages, its small C tests, and 15 test pages that
  draw on the graphics chip.
- 1,862 tests of the Windows core. The shared cases hold it and the browser version to
  the Mac's answers.
- All of the Mac launcher's tests that need no window, and 124 pictures of its
  Servers pages, light and dark, each at full and at the smallest size.
- 156 tests of the build tools.

## Not checked

- Safari, and any phone or tablet.
- A Windows PC with a graphics card of its own.
- A recording played in the browser with the changes to the camera.
- Everything the 0.6.1 page lists as not checked, as far as it isn't named above.
