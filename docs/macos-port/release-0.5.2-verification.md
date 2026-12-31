# CoD2 Unbound 0.5.2 verification

Recorded on 18 to 23 December 2026. See the
[release notes](../../CHANGELOG.md#052---2026-12-23). The changes were seen
on an Apple silicon Mac (Metal and OpenGL builds of both editions), on a
Windows 11 x64 virtual machine that draws in software, and on a Windows 10
22H2 PC. Each check used made-up game folders, profiles, names and servers
on loopback; nothing joined an internet server. Mac game windows drew with
the original shaders. "Test" below means an automated check built from the
app's or the game's own code, with no window.

## For players

### A player for your recordings

**Library › Demos opens a recording with its rounds, kills and last
scoreboard, and you watch from any of them.** The rounds, kills and players of
ten recordings made for this test, in both editions, are read the same on the
Mac and on Windows; damaged copies are refused or listed up to the damage,
under a memory checker. On the Mac, eight starts from the launcher (a kill, a
round, Watch, and Watch in the list, in both editions) began at the right
moment, and the page was back with the same round and kill. In the virtual
machine the same was seen for a kill in both editions and for a round and
Watch in Original 1.3. The page was pictured on both systems in dark and
light, in the smallest window, and on Windows with text at 200 percent.
VoiceOver and Narrator were not listened to.

**A bar with the time line, pause, steps, speeds, rounds and cameras.** On the
Mac, a scripted player went through 117 steps with the keys and the mouse in
each edition, with Metal and with OpenGL. The same 117 steps passed on Windows
11 in the virtual machine, in both editions with Direct3D 9. On the PC the bar
drew in full screen with its own graphics card, in both editions, with Direct3D
9 and with DirectX 7. It was pictured from 640 x 480 to 5120 x 2880. In a live
match it never appears. All of this was scripted. Nobody has judged by hand how it feels.

**Going to another moment.** In both editions, players, scores, clock and
messages after a jump are those of the recording played straight to that
moment, for eight recordings; only when a message or a fade began can differ,
by less than 0.2 seconds. In the picture, bullet marks and smoke older than
five seconds are missing, and a muzzle flash or a running player's step can be
at another point for a moment. 200 jumps to random moments, and jumps in 60
damaged files, ran under a memory checker. In a recording of an hour with 36
test players, a jump to minute 59 takes about half a second on the Mac used. On
an older Windows PC the same jump takes 2.9 to 3.4 seconds, and the bar shows
where it is going. In a match of 16 minutes with 10 players, a jump to its last
minute, or 5 seconds back from there, takes up to one second on that PC.

**Leaving, and the end.** On the Mac and in the virtual machine, Leave closed a
game that was started for a recording, with its normal shutdown, and otherwise
went to the main menu without an error box, in both editions. A recording that
stopped while the next map loaded ends on the last picture before it.

**If you leave the mouse alone, a recording plays as before.** Every camera
position of an untouched recording is the same as without the player, 1,269 in
Original 1.3 and 459 in CoD2x.

### Custom maps and mods

**Add your own maps and a mod to a server you host, from the launcher.** On
the Mac, the launcher's own hosting code started live servers of both
editions with a mod and a map pack, on the mod's game type and the pack's
map. In the virtual machine every state of the Windows form was pictured in
light and dark, and one hosted server was started from the Hosting page.
Tests in both launchers cover adding, replacing and removing files and show
that nothing is written outside the server's own folder.

**Players who don't have them download them when they join, from your server
or from a web address you give.** On the Mac, clients of both editions with
neither file joined a server started through the launcher's hosting code,
fetched both from it and entered the custom map. A client also fetched both
from a loopback web address and played.

**Server details say when a server runs a mod or a custom map.** Pictured in
both launchers; the wording is tested in both.

**Settings › Game Data › Server downloads lists what the game downloads from
this version on.** On the Mac the list showed the two files a real client had
downloaded, and removing one left the other; pictured on Windows. The list
comes from a record the game writes, so files downloaded by earlier versions
and files added by hand do not appear. Tests in both launchers cover a
hand-installed file beside downloaded ones. In these checks the move to the
Trash or Recycle Bin went to a private folder instead.

**A download from a web address resumes, tries again and falls back to the
game server; if it still fails, the game says why.** On the Windows 10 PC, in
both editions, a cut download resumed from the byte where it stopped and a
refused one came from the game server; every file matched the server's. On
the Mac, both editions ended an unanswered request with a message after
about 31 seconds. The download test passes 158 cases in Original 1.3 and 162
in CoD2x; the code before the last fixes passed 84 and 88.

**A map or mod that changes while you download it is fetched again whole, and
compressed files download.** Both seen on the PC in both editions, and on the
Mac.

**Maps and mods over 64 MB now finish when the game server sends them.** On
the Mac, 69 MB and 136 MB archives arrived whole in both editions and the
client reached the match. The test ran the game clock faster than normal, so
it says nothing about how long such a transfer takes.

**In the CoD2x edition, a custom map from a server with `sv_pure 0` loads.**
On the Mac the earlier client asked for the same map again and again; the
fixed one downloaded it once, played, and played again on rejoining.

**Your Allow Downloading setting stays as you set it.** On the Mac, in both
editions, a server script that tried to switch it on left it off.

**Hosting says about how long players wait when your maps and mods come from
the game server.** Tests hold both launchers to the same times and sentences,
and the page was pictured in both. No transfer between two computers was
timed.

**A faulty or damaged custom map, model, effect or image no longer crashes or
freezes the game or a server.** In the virtual machine, both editions loaded
five maps made by players, a damaged map and an effect that names itself with
Direct3D 9: every game ended normally and the server stayed up. On the Mac, a
map whose tree loops hung a dedicated server before and is refused now, and
the next map loads. Tests feed damaged maps, models, animations, effects and
images to the game's own loaders under a memory checker, in both editions.
All 4,899 images of the game and 1,901 from maps made by players reach the
graphics library as before, byte for byte. No game window was opened with a
damaged model or image.

### Game files and setups

**Setup checks that your Call of Duty 2 folder is complete, and Settings ›
Game Data › Verify Game Files reads every file in full.** In the virtual
machine a real copy of the game, 28 files and 3.7 GB, was found undamaged:
the quick look took up to 0.2 seconds and the full check 19. Missing and
damaged files were pictured in both launchers with made-up archives. None of
75 archives made by players was called damaged. A check that stops because a
file cannot be read was seen in tests and preview pictures only.

**When you share or import a setup, a key that does several things keeps its
main one.** Tests in both launchers; the sentence in Share Your Setup was
pictured on the Mac.

**Loadout folders you copied over before the first start are used, or
offered.** Tests in both launchers.

### Joining and playing

**Joining an Original 1.3 server from CoD2x no longer switches your
edition.** In the virtual machine, from the server list, Connect to Address
and links, the launcher started CoD2x each time; an Original 1.3 player
joining a CoD2x server was still asked. Tests cover the Mac.

**If the next map never arrives after a match, the game joins the server
again by itself.** On the Mac, with the server's message held back, the game
reconnected after about 15 seconds and was back in the match. The PC did the
same in both editions.

**If a server restarts the round while you download, you still get into the
match.** On the Mac and the PC, in both editions, the earlier build kept
waiting and the fixed one was in the match.

**If a mod or a server's archive carries its own `config_mp.cfg`, your name,
controls and other saved settings are kept.** On the Mac and the PC, in both
editions, a planted file replaced them in the earlier build and not in the
fixed one, on the join and on the next one. As in the original game, a
server can still set individual settings by other means.

**If a mod's menus don't load, the game shows the error and returns to the
main menu.** Both editions on the Mac and the PC; the earlier build stayed
black or stuck.

**In Original 1.3, some players could not be heard in voice chat.** On the
Mac, with made-up voice data from a client on connection number 45000, the
earlier server passed on none of 60 frames and the fixed one all 60, with
mute and unmute working.

**When a server wants to open a web page, the game asks you first.** On the
Mac, both editions in a window and in full screen, 14 of 14 steps each: nothing
opened by itself, Enter and Escape meant No, Yes opened the address shown, the
game kept running, and an address with a name before the host or one that is no
web address brought no question. The page went to a stand-in program, not to a
browser. On the Windows PC, in both editions, in a window and in full screen,
No was chosen at first, and Escape and No went back to the menu without a
browser; Yes was not pressed there. A test shows that a click counts where the
pointer is, also when it comes together with the move from Yes to No.

**The launcher's server list opens with your saved servers and refreshes much
sooner; you can stop a refresh or quit during one.** With 250 stand-in
servers, 50 of them silent, a refresh finished in 4.8 seconds on the Mac and
in the Windows core, against 44 and 41 before. Tests show that a stopped
refresh, and quitting during one, keep what answered. Real master servers
were not asked.

**A favorite or recent server that doesn't answer stays in your list, says
so, and can be refreshed on its own.** Seen in the Windows launcher in the
virtual machine, in dark and light. Tests cover both launchers.

**A server you just added to Favorites is asked for its details.** On the
Mac, in both editions, a new favorite with players appeared; the earlier game
showed an empty list.

**The game's local server list asks on every network your computer is on.** A
test of the game's own code shows the question going to each network's
broadcast address, in both editions; the code before it fails 8 checks. A
second test shows a server that answers on two networks listed once. A
refresh between two computers, or on two real networks, was not run.

**A new or imported loadout no longer makes Original 1.3 ask to set optimal
settings.** A test compares the three values the launcher writes with what
the game's own code reads on the same Mac; they are identical. Tests cover
the Windows launcher's side.

**An update no longer sends you back to Setup when your game folder still
holds the download tool's leftovers.** In the virtual machine, a complete
folder with the leftovers opened Home. Tests cover the Mac.

**In Original 1.3, long chat lines fade at the right edge again.** Seen on
the Mac with both renderers and on the PC beside 0.5.1's hard edge.

**A player moving under a mounted machine gun no longer leaves the gunner
above the ground.** On the Mac, in both editions, with two clients on a
dedicated server: the gunner rose by 60 units and stayed there before, and
kept its place with the fix.

**From the next update on, Home says which of your hosted servers the update
stopped, and can start them again.** Pictured in both launchers and covered
by tests. The version that installs an update writes the note, so 0.5.1
cannot write it for this one.

### On Mac

**Fixed short sound dropouts during play.** Four matches of about four
minutes with 12 bots: 185 silent gaps before, none after, in both editions.

**New installations open the game in macOS Full Screen; an existing choice
stays.** 30 of 30 starts through the launcher reached their own Space with
the mouse captured. Tests cover a new setup and each saved choice.

**In macOS Full Screen, the game takes the mouse back after Mission
Control.** Failed before and passed after, in both editions.

**Switching to another app from Fullscreen no longer leaves the game's window
on top of it.** Seen in Original 1.3 with Metal at 1920 x 1080, three times
in a row, with a small stand-in program. Before, the game's window lay over
it.

**Quitting the game from the launcher or the Dock closes it down properly.**
On a local server, the player was gone after 0.1 to 0.3 seconds in Original
1.3 with Metal and OpenGL and in CoD2x with Metal; before, the server kept
the player for 240 seconds. Quitting while a map loads ends the game once,
after the load. In CoD2x, a recording that was being sent still went through
first. After a forced end, Original 1.3 still asks about safe mode.

**In the smallest launcher window, the server count and Refresh stay in
sight.** Pictured with a list of 1,200 made-up servers.

**If a server on your local network doesn't answer, its details name the
macOS switch that may be off.** A test of when the sentence is shown. The
switch itself was not turned off.

**In the CoD2x edition, you can keep turning while a quick message menu is
open.** Seen in a window with injected mouse movement; the pause menu still
frees the pointer.

**A server you join by starting the game appears in Recent only once the game
has taken the link.** Tested in both editions with the game's own link code.

**Each screen choice has one name and one description everywhere.** Tests
cover setup, Home and Settings.

**Startup questions show readable text, and a server link you opened
meanwhile connects after you answer.** Seen in Original 1.3, where the
earlier game lost the link.

**With Metal, a blurred screen and the glow at small resolutions are no
longer upside down.** Seen in both editions. At 640×480 the picture's average
difference from the original's fell from 21.1 to 0.8 of 255.

**With Metal, player shadows fall where they do in the original game.** On
Toujane the shadow's centre was 4 to 15 pixels from the original's and is now
0.2 to 5, in both editions.

**The launcher does much less work while it is open and nothing changes.**
Over a minute on Home with no game running, its processor time fell from
3.98 to 0.22 seconds in front, and from 6.22 to 0.21 behind another app.

### On Windows

**The launcher opens again right after you close it.** In the virtual
machine, seven of seven: closed and started again 0.1, 0.4 and 0.8 seconds
later, and closed 0.3, 1, 3 and 5 seconds after its window appeared and
started again 0.7 seconds later. A second start still brings the open window
forward, and a server link still reaches it. A start that arrives while the
close is already going through opens the launcher once it is done; that was
seen with a stand-in for servers that stop slowly, not with real ones.

**If the game can't start its graphics, Home says why and offers the next
step.** Every message was pictured in the virtual machine, in light and dark,
with the failures simulated.

**After an update, Home says that it went in; from the next update on, the
launcher asks before an update stops a server you host.** In the virtual
machine the question came up with a real dedicated server running, and
confirming it stopped that server.

**Setup and Hosting explain what the Windows firewall question is for.** The
text is tested, and was seen in the virtual machine in light and dark at
1440x900 and 1100x700, on Setup's last step and on a stopped server's page,
and at 1100x700 in the form for a new server.

**Player Setups has a second address for when the first doesn't answer.**
Tests with a local web server cover connection failures, refusals, bad
signatures and older copies.

**In the CoD2x edition, the film colour settings work with Direct3D 9.** On
the PC the world turned grey with saturation at 0 while the sky and HUD kept
their colour, and switching off restored the picture.

**With Direct3D 9, player shadows fall where they do in the original game.**
On the PC the shadow's match with the original's rose from 0.50 to 0.97 in
third person and from 0.18 to 0.97 beside a player.

**With anti-aliasing, the world no longer disappears on graphics drivers that
offer several quality levels.** On the PC, with that condition forced in a
test build, the world vanished without the fix and was whole with it.

### Getting help

**Save Problem Report… puts your logs, settings and version details in one
file.** In the virtual machine the report was saved through Windows' own Save
As, unpacked and searched for 21 made-up secrets: none was found, and the
same search finds all 21 in the profile it was made from. On the Mac the
saved file passed the same kind of search in 79 checks, and the whole flow
was clicked through. Other players' names, the names of servers you joined
and an address you typed into a setting yourself stay in; the dialog lists
what is in the file.

## Known limitations

The Recent and local server list lines describe how the code works. The
two-chip line and the hardware line name what was not tried.

## Technical

- **Core tests on Windows.** All 1,460 passed in the virtual machine on the
  last run. One of them limits the total time of a refresh of 24 servers to
  2.5 seconds and can miss that there: a 15 ms wait takes about 82 ms in that
  machine, so 24 spaced questions need about 2 seconds before the launcher's
  own work. The same test takes about 1 second on the Mac.
- **The full list of fixtures.** The checks that used to run on GitHub ran on
  the Mac, 105 commands for both editions: rendering, sound, camera, events,
  the platform tests and the layout of the game's data.
- **Settings catalogue.** It knows the eight new commands for recordings; no
  other entry changed.
- **Downloads follow only http and https, never write through a link, never
  grow past the announced size.** Download tests in both editions; a Windows
  build ran them under Wine.
- **Numbers from a server and from its players.** Tests in both editions; the
  earlier code fails them. On the Mac a real client stayed in the match
  through port changes, 40 % packet loss and a map change.
- **`sv_maxclients` raised during a match.** On the Mac a dedicated server of
  either edition crashed before and stays up now.
- **A typed resolution the display doesn't offer.** Test in both editions.
- **Edge settings of bloom and fog.** Test of the game's own code; on the PC
  both editions kept a whole picture at these settings with Direct3D 9.
- **Passwords typed in the console.** Tests in both launchers.
- **`unbound_server.cfg`.** Live servers of both editions kept the host's
  password and download settings with a mod's `server.cfg` in place, on the
  Mac and the PC.
- **Saved settings in `main` only.** Test in both editions and on dedicated
  servers.
- **Round restart on the server's side.** On the Mac, clients without this
  release's fix reached the match, in both editions.
- **Kicked test client and effects memory.** The slot was free within 7
  seconds on a live Mac server, and on the PC; a test covers effects memory.
- **CoD2x recordings and the `movie` folder.** On the Mac a recording on a
  custom map kept only there failed before and plays now.
- **CoD2x update message.** Seen on the Mac; Windows compiles the same words.
- **CoD2x crash report and the freeze question.** A test and a report made on
  the PC carry no console text. A real stall on the PC still brought up the
  question. The time asleep was tested with a stand-in clock; no computer was
  put to sleep.
- **Addresses in the launcher's game logs.** Tests in both launchers; seen on
  Windows with a stand-in game.
- **Script numbers and absolute mouse reports.** On the PC both editions
  wrote the original's numbers. Mouse reports were fed to the game's own code
  under Wine.
- **Decals with OpenGL on the Mac.** Carentan's window grime went from 210
  pixels outside the original's tolerance to none, and the original draws
  the same grime on Railyard's windows on the PC.
- **Metal library.** Its own tests passed, and 70 of 70 replayed pictures
  matched the earlier library exactly.
- **Mac and Windows packages are built from the same release commit.**
