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

## The browser version

After a slow match in a running game, in view, the hint for a smaller render scale came
once; after one in a hidden tab it did not come.

## Automated checks

The results are recorded here when the packages are finished.

## Not checked

- Safari, and any phone or tablet.
- A Windows PC with a graphics card of its own.
- A recording played in the browser with the changes to the camera.
- Everything the 0.6.1 page lists as not checked, as far as it isn't named above.
