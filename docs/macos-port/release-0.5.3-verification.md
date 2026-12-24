# CoD2 Unbound 0.5.3 verification

Recorded on 23 and 24 December 2026. See the
[release notes](../../CHANGELOG.md#053---2026-12-24). The changes were seen
on an Apple silicon Mac and on a Windows 11 x64 virtual machine that draws in
software; no Windows PC with its own graphics card was used. Each check used
made-up profiles, names, servers and recordings on the same computer; nothing
joined an internet server. Mac game windows drew with the original shaders.
"Test" below means an automated check built from the app's or the game's own
code, with no window.

The checks ran while faults were being fixed. A first pair of signed packages
was set aside on 24 December, because jumping in some recordings still closed
the game. The released packages differ from it only in how a recording jumps and
in the last step of the Mac's uninstaller. Below, "the first package" means that
earlier pair, and "the signed Setup" the released one.

## The signed packages

**Mac.** Signature, Apple's ticket and contents were checked. From the disk
image both games started and played with Metal and with OpenGL, eight of eight
starts, and both servers answered. A recording that gained a weapon was opened
at a later moment eight times, with further jumps in four of them, and went on
every time. The app removed itself five times without leaving a folder behind,
and an app of version 0.5.2 updated to this one. One test crash report arrived
with the version, the commit and readable function names, and with no name,
address or key.

**Windows, in the virtual machine.** All 344 signatures are valid. A fresh
install, four starts (both editions, with Direct3D 9 and with DirectX 7), the
uninstall and an update from 0.5.2 passed; the player's files and key stayed as
they were. A longer run with the signed programs followed: four maps in a window
with both renderers, twelve full-screen matches, borderless mode, sound, both
dedicated servers, three downloads and twelve custom mod checks, in both
editions. In the first pass the Windows shell stood in front of Original 1.3 in
six steps that need the window in front. On a fresh desktop the same steps got
it; what stood in front was not found out. Four comparisons with saved pictures
ask for 640 x 480, which this virtual screen doesn't have, so they can't pass
there; the same views were compared by eye. Steps that need Setups made for
testing were left out this time. A crash of the installed game was caught, its
window opened, and the launcher wrote one report without a path, a name or a
key. Sending it from Windows was not tried: the code for it is the one of 0.5.2,
and the virtual machine did not start with a network.

**Not tried.** An internet server, a second computer, a whole match with other
people, a PC with its own graphics card, a screen reader, and on the Mac the
installation after a real download from the web.

## For players

### New

**Uninstall CoD2 Unbound properly, with a choice for your files and one for
your CD key.** On the Mac, a copy of the app with its own identifier removed
itself in a private home with "Keep my files": the app went to the Trash, and
the loadout, the recording, the server list, the key and the game folder were
still there. With "Move my files to the Trash too" and the key's own switch,
such copies removed themselves to the end on a test disk: the app, its files,
its caches and the key were in that disk's Trash, and the game folder and other
files in the home were as before. No server password was saved in those homes,
so clearing them has only its test. In the virtual machine the
finished Setup went through 20 checks with 31 uninstalls: files kept, files in
the Recycle Bin, the key kept and removed, a game folder inside the launcher's
own folder left alone, and a bin that is too small or switched off. The
question was looked at from 100 to 200 percent. A screen reader was not
listened to.

### Fixed

**Team mates' flags, objective letters, glow and blur show at every screen
size.** On the Mac, in both editions, a made-up recording on Toujane was looked
at in 1280 x 657 and 1728 x 1117, sizes a test copy of the game offers. With
Metal the icons, glow and blur were missing before and are there after; with
Metal and with OpenGL the light line at the bottom is gone. At 1280 x 720 the
picture in Original 1.3 is the same as before, byte for byte. It was not run on
a 16-inch MacBook Pro. In the virtual machine a recorded team game was looked at
in a window of 1496 x 967, with Direct3D 9 and with DirectX 7, in the first
package: the flags, the skulls and the objective's letter are there, and the
last row is clean. 0.5.2 shows none of the marks there with Direct3D 9.

**A damaged map or mod archive no longer freezes or closes the game.** A test
runs the game's own archive code, in both editions and under a memory checker,
on made archives and on 206,150 changed copies of a good one. It failed before
and passes now. The archives of an installed game give the same names, lengths,
checksums and contents as before. The test ran on the Mac. In the virtual
machine four damaged archives were put into the game folder: 0.5.2 stopped
answering on three of them, and the first package started and took commands on
all four, in both editions. A damaged download did no harm while joining either.

**Watching a recording from a round or a kill no longer closes the game when a
new weapon came in during the match.** Two recordings, one from each edition,
were made on a private server that adds a weapon in its second round, and opened
at moments after it, on the Mac with Metal and with OpenGL. Before the change
the game closed in 12 of 16 openings; after it in none of 16, also when jumping
back and forward from there. The same match without the added weapon went on in
all of six openings. In the virtual machine the first package closed at the
first opening in both editions. The game installed by the signed Setup was
opened at three moments with seven jumps each, in both editions, and went on
every time.

**When an update is offered, What's New lists what it brings.** Tests in both
launchers read the notes of 0.4.9 to 0.5.2. In the virtual machine 0.5.3 was
offered by a stand-in: the groups were named and the Mac's lines left out.

**Kick works for every player, and the list says when they can join again.**
On the Mac, a server of each edition was started from the launcher's window
with thirteen stand-in players, and Kick was clicked beside one whose name has
colours: that player was gone from the server and from the list, the other
twelve stayed. For the CoD2x server the list says "after 5 minutes", for the
Original 1.3 server on the same network it does not.
Ten names with colours, spaces, quotes, brackets, digits only and two players
of the same name were kicked correctly from a real dedicated server by the
Mac launcher's own code, with no window. In the virtual machine Kick was
pressed three times, and the player's game said "Server Disconnected - Player
kicked." On two dedicated servers on the Mac with the default setting, the same
stand-in player came back: Original 1.3 let them in at once, and CoD2x refused
them after 1.5 and 290 seconds and let them in after 305. That an Original 1.3
server on the internet also holds a player out for 5 minutes was read in the
game's code, not tried.

**Check-up judges your loadout again after you have played, and so does the
check before you join a server.** On the Mac, the CoD2x game was started from
the launcher and quit at its menu; it wrote its Pause key into the loadout, and
Check-up then offered three suggestions. Tests in both launchers give up on
such a loadout before the change and judge it after, in both places. In the
virtual machine Check-up was looked at in the first package's window and judged
the loadout.

**After the first game with a loadout, History no longer lists settings and keys
the game only wrote down unchanged.** A loadout the game had written was
compared by the launchers' own code: 253 rows before, 229 of them the same on
both sides, and 24 real ones after. On the Mac, after one real CoD2x game quit
at its menu, History listed 11 changes in the launcher's window, none of them
the same on both sides. Tests cover both launchers, and the Windows page was
looked at in the first package.

**The check before you join a server no longer counts settings that the server
sets itself.** The Windows launcher's code was given the answer of a dedicated
CoD2x server that names zPAM 4.08: it asked for four changes before and calls
the loadout ready now. In the virtual machine the first package's page said "is
ready" for one loadout and named one change for another. The Mac already did it
this way.

**A menu file with mistakes no longer crashes the game.** A test with 30
broken files crashed or failed in 21 of them before, and passes in both
editions on the Mac. 360,000 random files did no harm, and the game's own 139
menu files are read exactly as before. In the virtual machine the
first package loaded and answered with six kinds of damaged menu files. A file
with 700 menus still ends the game at the start without a word, as in 0.5.2.

**When the game can't start or join, a message says why.** In the virtual
machine, with no CD key stored, a join from Hosting and one from Servers
brought up the game's own sentence, in a window and in full screen. In
borderless mode the message is on top but must be clicked first. If the
English language archive `localized_english_iw09.iwd` is missing, the message
is still only a short code.
On the Mac, both editions were started without a key and told to join a
made-up address: the box shows the same sentence, and the game closes after
OK.

### On Mac

**Kick and Next Map keep working on a server you host when you change its admin
password while it runs.** A test of the launcher's code. In the launcher's
window the password of a running CoD2x server was changed on its Edit page, and
its address, player list, Kick and Next Map went on working.

**The check before you join judges your loadout for CoD2x servers with zPAM
4.08.** The launcher's code asked seven dedicated servers on the same Mac. The
three that named zPAM 4.08 got no answer before and one now; the others are
judged as before, and a CoD2x server that doesn't say whether competitive rules
apply still gets none. The servers only carried zPAM's name or version, the mod
itself was not loaded. It was not seen in the window.

**The launcher always returns to the recording's page after you watch it.** A
recording was played in the real game and both quit and ended by force; the
page was back each time. A test covers 400 orders in which the game can end.

**A recording with a space in its name plays without being renamed first.**
Seen with "harbor night" in the real game with the original shaders. Library
listed it once, and the file was unchanged.

**Tab moves on from the extra launch options.** Seen in the app's window, and
covered by a test.

### On Windows

**Watching a recording with a space in its name no longer leaves a second one
in Library.** In the virtual machine, in both editions, with the game quit,
ended by force and with the launcher closed while it ran.

**A file too big for the Recycle Bin stays where it is, and the launcher says
so.** In the virtual machine, with a recording and with a hosted server, a bin
that was too small and one made larger while the launcher was open. Bins
switched off, set to delete at once and just big enough were tried with the
uninstaller, which uses the same rule.

**"Launching Call of Duty 2…" goes away when the game has closed.** In the
virtual machine, on Hosting and on Servers: 0.8 and 0.03 seconds after a join
that failed, and 0.3 seconds after the game was quit.

## Known limitations

**On the Mac, the launcher can start without a window if it was forced to quit
during a game.** Seen with 0.5.2 and 0.5.3, when the launcher was ended 20
seconds after the game had started. One click on the Dock icon brought the
window back.

**Installed for all users, uninstalling always keeps your files.** Seen in the
virtual machine, with windows and silent.

**An Original 1.3 server can offer about seven custom map or mod files.**
Servers hosted from the Mac launcher on the same Mac, with archives made for
this whose names have 14 letters: with up to 7 of them a game without them
downloaded all and joined, from 8 on it couldn't. A CoD2x server was joined with
32.

## Technical

- **The size of the game's tables.** Small runs of the game's own code under a
  memory checker, before and after, for four tables: the largest number each
  allows works as before, and one more ended outside the table before and is
  left out or refused now. The game's own maps load and draw on the Mac, in both
  editions with Metal and with OpenGL, and so does a custom map made for this.
- **Core tests.** The Windows launcher's 1,584 tests passed on the Mac at this
  version; 1,568 passed in the virtual machine on the last build there.
- **Mac and Windows packages are built from the same release commit.**
