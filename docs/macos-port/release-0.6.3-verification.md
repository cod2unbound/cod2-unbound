# CoD2 Unbound 0.6.3 verification

Recorded on 27 December 2026. See the [release
notes](../../CHANGELOG.md#063---2026-12-27). It is one release for Mac, Windows
and the browser.

The checks ran on an Apple silicon Mac, in Chrome for Testing without a window on the
same Mac, and on a Windows 11 virtual machine that draws in software and has no
network. Unless a point says otherwise, the servers, names and recordings were made
for the test and ran on the same computer. "Test" below means an automated check
without a window.

## The match from above

The three launchers work out the places from the same recording in the same way; one list
of cases holds them together. The view was looked at with four recordings, one of them an
hour long with 37 players: on the Mac, in the browser, and in the running launcher on the
Windows machine, there in dark, light and high contrast, with text at 175 percent and in
windows from 1086 to 1760 wide. Keys, wheel, dragging, the upper floor, heat maps and
Watch From Here were used. The drawing of a map is made on your computer from your own
game files; 4,000 damaged maps and 4,000 damaged recordings ended without a crash.

**Not checked:** a recording of real people (these have bots, which mostly look one way),
a custom map from a player, and VoiceOver or Narrator by ear.

## Jumping in a recording

Jumps back were compared with playing straight to the same moment, in both editions. At
80 moments 353 players and 222 bodies all stood in the same place. Of 13,481 bullet holes
and other marks at 157 moments, 24 were missing, where the game has no room for more, and
53 differed. The weapon in hand can be up to 1.9 degrees off until the recording runs on.

**Not checked:** how long a jump takes on an older laptop, and the bullet holes in the
browser and on Windows, where this part is built from the same source and was not played.

## Walls and posters

Forty views of four maps were compared with pictures of the original Windows game, in
both looks. In the south of Toujane 10,165 points of a picture differed clearly before
and 1,848 do now; with DirectX 7 it was 9,874 and is 1,383. No view got worse by more
than three points. Downtown and Carentan were loaded 21 times each in different ways,
and the order was the same each time.

**Not checked:** Downtown against a picture of the original. The order there rests on the
sort of the Windows game, which was read from the program. A match that you host has the
order of one that you join; in the original the two differ.

## Problem reports

Matches with telling names, chat, passwords, addresses and keys ended with a kick, a
closed server, a silent server, a failed download, a crash and a freeze, on the Mac and in
the browser. None of those words was in the new record. The game's own log, which was in
the report before too, still holds the chat, as the page says before you save.

**Not checked:** a record from a crash or a freeze on Windows.

## The game

**The pause after half a minute on the Mac.** macOS saved the state of the game's window
then. One frame took 9 to 22 ms; it is gone.

**Safe mode on the Mac.** Original 1.3 with an unclean end behind it asked when it was
started directly and did not with what the launcher passes on.

**A second copy on Windows.** In the running game the second copy of Original 1.3 ended at
once, a copy with a folder of its own still ran beside the first, and after a forced end
the game asked about safe mode. CoD2x leaves both out itself.

**Equal players.** Checked with a running server on the Mac, and with the sort of the
Windows game in the test.

## The first visit to a map, on the Mac

Eight first visits to four maps in both looks, and two in CoD2x, were compared with 0.6.2,
each as if the Mac had never seen the map. In 0.6.2, 6 to 19 pictures of a visit waited for
the graphics card's programs, together 78 to 732 ms. Now at most one did, for under 1 ms.
Loading took 0.03 to 0.35 seconds longer on that first visit. 61 recorded pictures in each
look are the same byte for byte. A damaged or older store of these programs did no harm in
ten cases.

**Not checked:** a custom map or a mod, a whole match, full screen, and another Mac than the
one used, which has 12 cores.

## The Windows launcher

It was looked at on the virtual machine at 200 percent on 1920 by 1080 and at 150 percent
on 1280 by 800, page by page. With a mod of 400 maps, Add Map held the window for 0.3
seconds, 8.2 before. The launcher was closed 300 times from every page; it ended cleanly
each time.

**Not checked:** a screen of 1366 by 768, two screens, and a real PC.

## The browser version

A match hosted in a browser answered the first question in 148 ms in the test, 694 before,
with a made-up delay on the way.

## The finished packages

All three are built from commit `1e7947bd9`, which carries the tag `v0.6.3`.

**Mac.** The app and the disk image are signed and accepted by Apple. The zip and the disk
image hold the same app, and no file in it names a personal path. The update code built
from the source of 0.6.2 took it from a list on this Mac, and refused a file with one
changed byte. From the disk image both dedicated servers answered, and all four games (both
editions, OpenGL and Metal) loaded mp_toujane with the original shaders and quit cleanly.
From the finished launcher a local server was joined in both editions, and a recording's
map and heat map were opened.

**Browser.** The final package was set up in two browsers from a game folder. In both
editions one hosted a match and the other joined it, and both were still connected after
the line had been cut for ten seconds. A recording's map was looked at in dark and light.

**Windows.** All 345 signatures in the package are valid and time-stamped. A fresh install
said 0.6.3, both editions reached the menu with Direct3D 9 and loaded mp_toujane, and
uninstalling left no program folder and no entry. Over the released 0.6.2 all 16 files of
a made-up player and the stored key stayed unchanged, and setup was not asked again. From
the button, a launcher made from the source of 0.6.2 installed the signed 0.6.3 and it
opened again by itself after 32 seconds. A 0.6.3 Setup with one changed byte, in the
middle or at the very end, was refused by the launcher's update code, although its
checksum was in the list.

In the installed Original 1.3 the wall in the south of mp_toujane and the posters in
mp_downtown were looked at with Direct3D 9 and with DirectX 7. A server that went silent
and a made-up crash each left their record in a saved problem report, without names, chat,
addresses, the key or folders. A recording's map was drawn in about a second, played, and
opened the game at the chosen moment. A second copy on the same profile ended by itself.
At 200 percent on 1920x1080 the window and its pages fit. All of this ran on a virtual
machine with Windows 11, without a graphics card.

## Automated checks

All of these ran on 27 December on the release's source, without a failure:

- 278 engine test commands for both editions, memory and address checks among them.
- The platform tests that open windows, 38 with memory checks and 40 without.
- Menus, sound, water, 62 model and 128 image files, damaged ones included, in both
  editions.
- 1,708 tests of the browser version's pages, its 79 small C tests, and 15 test pages that
  draw on the graphics chip.
- 1,872 tests of the Windows core. The shared cases hold it and the browser version to
  the Mac's answers.
- All of the Mac launcher's tests that need no window, and 384 pictures of its
  Library, Servers and Settings pages, light and dark, each at full and at the smallest
  size.
- 156 tests of the build tools.

## Not checked

- Safari, and any phone or tablet.
- A Windows PC with a graphics card of its own.
- Everything the 0.6.2 page lists as not checked, as far as it isn't named above.
