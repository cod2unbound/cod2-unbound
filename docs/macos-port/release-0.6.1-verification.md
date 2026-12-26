# CoD2 Unbound 0.6.1 verification

Recorded on 25 and 26 December 2026. See the [release
notes](../../CHANGELOG.md#061---2026-12-26). It is one release for Mac, Windows
and the browser.

The checks ran on an Apple silicon Mac, in Chrome for Testing and Brave without a
window on the same Mac, and on a Windows 11 virtual machine that draws in
software. Unless a point says otherwise, the servers, key checks, names, keys and
recordings were made for the test and ran on the same computer. "Test" below
means an automated check without a window.

## Kick and ban

**A kick or ban meets only that player.** An Original 1.3 server hosted with the
Mac app, and one with the Windows program, asked the key check about each player
with that player's own key. Of two players with two keys at one address, the
kicked one was refused and the other got in; after the time was over the first one
got in again. 0.5.3 asks the key check without saying which key it is about.

**In the browser,** two pages with two keys had two numbers on the original 1.3
server program for Linux. The kicked one stayed out after its site data had been
cleared, and the other played on. A page that was changed to join as somebody else
was refused.

**A ban on a server you start in the game.** In both editions, on Mac and on
Windows, a banned player was refused at once, on the next map and after the game
had been started again. Others got in, and `unbanUser` let the player back in. The
same test with 0.5.3 let the banned player in.

**Not checked:** two real keys at the real key service.

## Before you join

The launchers ask before the game starts when a server needs PunkBuster, a
password or a CD key that isn't stored. The questions were seen in the Windows app,
in the Mac app and in the browser version, and no game had started yet. A server
that had switched PunkBuster on since the list was read sent the player away, and
the browser version said why.

## Joining public servers

On 26 December the Mac app joined two public servers that were empty, from its own
server list and with a real CD key. An Original 1.3 server let the player in 6
seconds after Join, and a CoD2x server, found with the search, after 11. Both games
stayed for 50 seconds, showed the server's rules and the scoreboard, and closed
without an error. Home then showed the server, the map and the ping. Nothing was
played. The list had about 470 servers after 11 seconds.

## Report a problem

The form was filled in, sent and refused in each way the service can refuse,
against a stand-in, on Windows and in the browser; the text stayed. What the page
"What becomes public" showed was what was sent. On the Mac this was checked in
tests and pictures. After the release one report went to the real service from the Mac
app: it became an issue, and the app showed its link. None went there from Windows.

## The Windows launcher

**It could close by itself just after it opened.** 8 of 189 starts did, with several
launchers side by side. Windows could not write the file for the list of the taskbar
button, and that answer was not handled. With the file held on purpose, or refused,
one launcher alone closed every time before the repair and stayed open after it. None
of 156 further starts, again side by side, closed.

**It could stay without a window after it was closed.** An object that needed the
thread of the closed window held the program for good. That was made to happen on
purpose, also in a copy without this release's other change to the close. The
program now ends itself five seconds after its window has closed. All 156 closes
ended without an error, half of them on the way an update takes, with a stand-in for
Setup.

**An update could end with the old version.** Windows can hold the launcher's file for
a moment after the launcher has ended: 41 ms in one of twelve measured closes. Setup
looked once and gave up. That was seen once, while the test itself kept the file
held longer. Setup now waits up to five seconds. The Setup of this source, started the
way the launcher starts it, then replaced a running 0.6.0 and a running 0.5.3 and
opened the new version.

**From the button to the new version.** A launcher of this source that called itself
0.5.2 was offered the released, signed Setup of 0.5.3 by a list on the same computer. It
downloaded and checked it, closed, and 0.5.3 opened, also when an object was held on
purpose while it closed. A Setup without a signature was refused, and the launcher
stayed open and said so. The signed Setup of 0.6.1 went the same way afterwards, see
[The finished packages](#the-finished-packages).

A crash at the very end, seen once in a test on 23 December, did not come back and
could not be made to happen.

**Also seen on Windows:** Join Again, the sheet that names a missing game file, the
game's own keys in Binds, a refused game folder, the notice about too many custom
files, the update window at 1280 x 800, "up to date" only after a check, and the
uninstaller, which left another copy of the game as it was, byte for byte. The
questions before a join, the report form, the update window and the uninstaller were
also looked at with Windows at 200 percent.

## The Mac launcher

A launcher that hides during a game was ended by force three times while the game
ran. The next start showed its window each time, within a second. With 0.5.3 it
could start without one.

## The game on Mac and Windows

**A slow disk.** With reads slowed down, the old program said that the game had
frozen after about 13 seconds of loading. The new one said nothing in 170 seconds
on Windows and in 119 on the Mac. A read that never ended was still reported.

**A full disk.** A mod of 4 MB with 300 KB free ended the join in less than half a
second on Windows and about one on the Mac, in both editions, from the server and
from a web address. No part of the file stayed. With room again the file came and
the match started. On Windows that last step was not run for a CoD2x server that
sends the file itself.

**A mod with too many menus** is named with the limit, at the start and when a
server sends it, in both editions on both systems.

**Recordings and your settings.** A recording in which the server changes two
settings was watched to its end on Windows. 0.5.3 left its values in the player's
config; this version gave back what was there, in both editions.

**Posters.** In Downtown the same poster was on top at each of seven starts on the
Mac, with Metal and OpenGL, and at each of eight on Windows, in both editions.

## The browser version

**The first picture.** A new player in Chrome and in Brave had glow, heat haze, soft
smoke edges and shadows on in Original 1.3. In a loadout with the four switched off,
as 0.6.0 left them, they could be turned on in Configs › Settings › Graphics ›
Expert, and the game used them.

**A break in the connection.** The line was cut, or went silent, for 3, 10 and 20
seconds, in both editions, on a server and in a hosted match. The game was back in
the same place within 3 seconds each time. A player who left the page was off the
server after about 3 seconds.

**Maps and mods from a match you host.** 20 MB took 51 seconds over a line that sends 5
Mbit a second, while the ping of a player in the match stayed at 17 ms or less. Six
matches with 11 players each and 12 such downloads at once needed 22 percent of one
processor for the relay on this Mac.

**The picture.** Trees, crates and other placed models stay on the graphics card.
On 15 maps, with DX9 and DX7, every point drawn was the same as before. The time
saved on this Mac was too small to measure.

**The mouse.** On a graphics chip slowed down for the test, the delay to the picture
went from about 45 to between 36 and 43 milliseconds in Chrome, and from about 48 to
between 39 and 42 in Brave. On a fast chip and in Firefox nothing changed.

**What the page may reach.** The game page reaches only its own site and its relays.
Joins, a hosted match with a second player and a custom map ran under that rule in
both editions.

## The finished packages

These checks ran on 26 December with the files that are published, built from the
commit of the tag.

**Mac.** The disk image and the zip hold the same app, signed and accepted by Apple.
Both servers and four games, the two editions with Metal and OpenGL, started from the
disk image. The update code of the released 0.5.3 installed the zip over 0.5.3 and
refused a damaged copy.

**Windows.** All 344 signatures were valid and time-stamped. After a fresh install both
editions loaded a map with Direct3D 9 and with DirectX 7, and the uninstaller left
nothing. Over the released 0.5.3, 16 of 16 player files and the stored key record stayed
as they were, and Setup did not ask its questions again.

**The Windows update, from the button.** A launcher of this source that called itself
0.6.0 took the signed Setup from a list on the same computer: four of four times 0.6.1
opened by itself after about half a minute, once with an object held on purpose. The
released 0.5.3 was replaced while it ran and its file was held. Its own button could not
be tried before the release.

**A changed Setup.** With the published checksums it was refused, whether a byte in the
middle or the last one was changed, and the installed version stayed open. With a
checksum list changed to match, a byte in the middle was still refused by the signature.
The last byte was not: it is filler behind the end of the signature that Windows leaves
out, and no byte of the program differs. 0.5.3 checks it the same way.

**Bans, kicks, a full disk, recordings** and the launcher's points above were seen again
in the installed Windows program. The slow disk was not: it needs a test program.

**Browser.** The finished pages ran on this Mac against stand-ins. In both editions one
page hosted a match and another joined it. Its line was cut for ten seconds, and the
same player was back in the match less than two seconds after the line was.

## After the release

On 26 December, with the public files and addresses:

- All files were downloaded from GitHub and from cod2unbound.com and had the published
  checksums.
- Three copies of the released 0.5.3 for Mac updated themselves to 0.6.1 with their own
  code: with everything reachable, with GitHub unreachable, and with only GitHub's
  files unreachable.
- At web.cod2unbound.com two browsers were set up. The list had 465 servers. In both
  editions one hosted a match and the other joined it over the public address, with a
  real CD key accepted by the game's key service, and one empty public server of each
  edition let the player in.
- The Mac app joined a match hosted in a browser and got its mod of 5 MB through the
  site, byte for byte. It was in the match 24 seconds after Join.

## Automated checks

Page tests, the tests of both source exports, the relay and policy tests, the engine
fixtures with the platform tests, the Windows core tests, the Mac launcher's tests that
open no window and the record of differences from the original passed. Three tests had
failed because they compiled parts of the engine without a switch the programs have. The
tests were corrected, the engine was right.

## Not checked

- Safari, and any phone or tablet.
- A Windows player who gets files from a match hosted in a browser, over the public
  address.
- The update button of the released 0.5.3 on Windows.
- A Windows PC with a graphics card of its own.
- How a real mouse feels in this browser version.
- A screen reader on the browser version.
