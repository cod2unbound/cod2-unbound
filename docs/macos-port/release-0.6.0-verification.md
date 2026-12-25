# CoD2 Unbound 0.6.0 verification

Recorded from 23 to 25 December 2026. See the [release
notes](../../CHANGELOG.md#060---2026-12-25). This is a release for the browser only:
it has no Mac or Windows program, and 0.5.3 stays the current version there.

Most checks ran in browsers without a window on one Apple silicon Mac: Chrome
for Testing, Brave 159 and Firefox 161, each with a profile made for the test.
Unless a point says otherwise, the games joined our own servers on the same Mac,
through a relay on the same Mac, with made-up names and keys and a stand-in for
the key server. So these checks don't say how the game plays over a long line,
or what a loudspeaker, a real keyboard and mouse or a real screen would show.
They ran while faults were being fixed, on several builds. What was tried at the
public address and on a Windows laptop has parts of its own.

## What you need

**Chrome, Brave, Edge and Firefox.** Chrome played every game below that names no
other browser. In Brave a match was played in each edition, and a map was
downloaded from a match hosted in Chrome. In Firefox both editions were joined
and played, with sound, mouse and keys, and a CoD2x match was hosted, though
nobody joined that one. Edge was used on the Windows laptop only.

**Setup copies about 3.7 GB.** In Brave, 28 files with 3,685,129,248 bytes were
copied from a game folder and Home said that everything was ready. Firefox kept
the whole game over a restart. A folder of an older version is refused with the
reason.

**The original game's files are not uploaded.** In Chrome everything that left the browser was
counted while the whole game was set up: 51 requests, none with a body, about 48
KB in all. The same counters saw a test upload of 5,000,000 bytes. A match
hosted afterwards sent about 32 KB of game packets and three questions of 18
bytes to the relay. Maps and mods that a host adds are different: players who
join download them from the host's tab, on purpose.

**You need your CD key to join.** Without one, a join stopped with "No CD key.
The game needs one to join servers." After the key was typed in, the next join
played.

## At the public address

These runs used [web.cod2unbound.com](https://web.cod2unbound.com) itself, with
its relay and the real server lists. 18001a45 is the build that is live. The runs
in this part used the builds before it. Points that name bf9e746e ran on the
afternoon of 25 December. The others name their day: 24 December stands for
917e0c0a, and the morning of 25 December for bfaf5a4d. Brave and Chrome ran
without a window on the same Mac, each with a new profile. These runs used a
real CD key.

**Setup.** With bf9e746e the game was set up from its folder, and the step
said that the files were ready when they had been copied.

**The server list.** With bf9e746e it had 563 servers, and 458 of them
answered. The first rows were there after 0.8 seconds and all of them after
12.6. On the morning of 25 December, somebody who opened the list right after
another person had it in 1.1 seconds. The build of 24 December had read only the
first part of each list, 298 of about 560 servers.

**Joining.** With bf9e746e two empty servers that are not ours were
joined, one with Original 1.3 after 7.3 seconds and one with CoD2x after 12.1.
The CoD2x game asked the browser for raw mouse movement; how a real mouse feels
was not checked.

**Hosting.** With bf9e746e a match was hosted in Brave in each edition,
and the CoD2x one ran after 2.6 seconds. A guest in Chrome who had not set up
the game opened its link, went through setup and pressed Join Server at the end:
19.0 seconds from opening the link to being in the match. The same guest was in
the Original 1.3 match 8.9 seconds after opening its link. On 24 December host
and guest stayed together for 25 seconds in each edition, and the guest was told
when the match ended.

**The public list.** On 24 December a public match answered a game program from
outside, and Activision's list had it after 4 seconds. On the morning of 25
December a public match was in the page's own list after 7 seconds.

## On a Windows laptop

On 25 December, on a Windows 10 laptop with two processor cores and Intel HD
Graphics 5500. The way back to full screen in Brave and Firefox came with test
builds newer than bf9e746e; in Firefox it was 7a4bb5f6. The last runs used
af540807. The pages of the live build differ from that one in two things only:
no scroll bars around the bar over a hosted match on Windows, and a new
background on the old start page.

**Setup.** Brave, Edge and Firefox were set up from the folder of a retail copy,
3.72 GB. The copy took about a minute in Brave and in Edge, and two in Firefox.

**Joining.** Public servers of both editions were joined, with maps and mods of
their own, up to 178 MB for one file. Firefox joined a public Original 1.3
server.

**A Windows game in a hosted match.** The installed Windows game 0.5.2 joined a
match hosted in Brave, in both editions, over the public address. Both ran on
the same laptop, and no shots were fired. A match hosted in Firefox had its
public address after 12 seconds. The Windows game was in that match's player
list, still connecting, when the run was ended.

**CoD2x's menus and icons.** Firefox downloaded and installed them in 11 seconds.

**Full screen.** With a real Esc key, Edge keeps full screen. In Brave, Esc
leaves it, and the next click or movement key brings it back. In Firefox, with
real mouse clicks too, the first click filled the screen and took the mouse. Esc
opened the game's menu and left full screen. After a second Esc, the next click
brought both back, and so did the W key.

**The mouse.** It felt heavy, because too many finished frames waited at the
graphics chip. With fewer waiting, the delay on this laptop went from 77 to
about 50 milliseconds at the same frame rate. This was measured in Brave with
af540807, in two rounds.

**The last runs, with af540807.** In Brave both editions started a map,
Leningrad and Brecourt, and a match was hosted at the public address in both
editions.

**Usage data.** In Brave, at the public address with af540807, nothing left for
the usage service before the yes. Five events left after it, and all five were
stored after about two minutes. They held only the country, the browser, the
system and the page that was opened.

## New

**Join Original 1.3 and CoD2x servers on the internet.** In Brave, three servers
that are not ours were joined: the Original game on an Original 1.3 server, and
the CoD2x game on an Original 1.3 and on a CoD2x server. The player was in after
6.6 to 8.8 seconds, spawned and fired, and stayed between one and three and a
half minutes without being removed. This run used a real CD key. All three were
empty, without a mod and without a password. Whether the key server had answered
yes could not be seen.

**From the list, by address or from a link.** All three ways were used to join
our own servers and play. In the launcher alone, a link opened in a new profile
went on to the game ten times out of ten.

**The game downloads a server's own map or mod.** On our own servers, a mod and
a custom map that the player lacked were downloaded and played. With 1 packet in
20 thrown away on purpose, a mod of 1 MB still arrived whole in both editions.

**zPAM.** On our own CoD2x servers in a Linux container, a Search and Destroy
match was played to its end with zPAM 3.36 and with 4.13: ready-up, timeout,
half time, overtime and scores were compared with what zPAM's scripts say. The
other players were bots. The end of the overtime and a few texts were not seen.

**zPAM hosted in a tab.** In a container, a CoD2x match with zPAM 4.13 was
hosted from the page. A guest in a second browser got both files, both players
readied up, and one whole round was played with shots from both. A kill, a
planted bomb and half time were not shown.

**Host a match from the tab.** A second browser joined a hosted match by link
and by address. A wrong password was refused and the right one accepted; a mod
and a custom map came from the host's tab; Next Map kept the guests, and a
kicked player was refused and let in again after five minutes. In CoD2x two
guests came in at the same second and played a kill and the next round. The Mac
game joined a hosted match in both editions: each player saw the other, a hit
counted on both sides, and the guest stayed over a new map. That Mac game was
built from this version's source. The published 0.5.3 for Mac then joined in
both editions too, was listed in the match and stayed over a new map. In
Original 1.3 each player saw the other and a hit counted on both sides; in CoD2x
no shots were fired with it. Its game was started directly, not from the app,
and everything ran on one Mac.

**Recordings.** Eleven recordings gave the same rounds and kills as the
desktop's own reader. Twelve of twelve openings with jumps went on, in both
editions, with a weapon that came in during the match among them. In Firefox a
recording was jumped forward and back, also over a change of map.

**Your config.** A loadout made in the page was what the game loaded, and
changes made in the game came back into the loadout and History. Check-up judged
it. The import and its review were looked at in the page, without a game.

**Remove everything.** Looked at in the page, without a game: with the CD key
kept and with it removed.

**The maps.** All 15 maps of the game were loaded one after the other in
Original 1.3 and looked at in two or three places each.

## Known limitations

**Esc leaves full screen in Brave and Firefox.** The next click or key in the
game brings it back. This was seen in both on the Windows laptop, with a real
Esc key. The page's Full Screen button now appears only when the browser has
refused. On 24 December that button was still the way back: in both
browsers, without a window, in the game's menu and in a match, Esc left full
screen and the button gave it again without restarting the picture.

**The picture of a match hosted in Brave.** Brave tells a page a made-up screen
size. In the menu and in a match on somebody else's server, the game took the
true size once full screen was on. It can't do that while it runs a server. A
match hosted in Original 1.3, with full screen switched on during it, kept its
picture of 1366 x 768 on a screen of 1728 x 1117, with bars above and below, and
took the true size when the match ended. With full screen on in the game's menu
first, the hosted match had the true size from the start.

**Brave blocks crash reports.** At the public address on 24 December, with crash
reports allowed, Brave stopped the report before it left the browser, and the
page said "Report not sent". From Chrome the same report arrived. Usage data does
arrive from Brave, as said above.

**A server ends with its tab.** The guests read "The host is gone" 0.2 to 0.3
seconds after the page was left.

**Downloads from a tab are slow.** 18 KB a second from a host's tab. An ordinary
server sent 1 MB in 51 seconds over the game's own connection; that is the
game's own limit.

**Up to nine map or mod files with Original 1.3.** With names of 14 letters, a
guest downloaded 3, 6, 8 and 9 files and stayed over a new map. With 10 the
match does not open.

**A black screen on the first zPAM join.** zPAM opens a menu when a player comes
in and gives the player's game three seconds to answer. In the container, where
the picture is drawn in software, a new browser was too late two times out of
two, although it had the files; the same browser was in time five times out of
five later. Reconnecting was tried once and helped. With a small mod of our own
that opens a menu the same way, Chrome on this Mac answered after 0.3 to 0.35
seconds in a new browser and 0.05 seconds in a used one. The black screen was
seen only with software drawing. Windows was not measured.

**Servers on your own network.** A private address was refused with a message
that says so, ten times out of ten.

**A copied ID on CoD2x servers.** An ordinary CoD2x server lets in, and bans,
whoever sends the ID. A match hosted in a browser refused a player who sent
somebody else's ID through the relay.

**A ban on somebody else's Original 1.3 server.** Corrected on 25 December 2026,
after the release. The notes said that such a ban can meet other browser players
too, from reading the code of our own server. Measured since then: the key server
goes by the address and the hash of the key together, and the original 1.3 server
passes that hash on. With two made-up keys behind one address and a key server
that answers the same way, the original 1.3 Linux server kicked one player for its
time, and the other stayed and could come back. Our own Original 1.3 server on Mac
and Windows left the hash out, up to 0.5.3, so there the notes were right. In
matches hosted in a browser, a kicked player stayed out for five minutes and
another browser player still got in.

**A CD key that stays in use.** After a game in the browser, the same key can
stay "in use" for the installed game. Measured once: 14 minutes. The other way
round was not measured.

## Not tested

- At the public address: a Mac game joining a match hosted in a tab, and shots
  between a Windows game and a browser player.
- The ordinary Chrome; the checks used Google's build of it for testing.
- Safari, Edge on a Mac, and any browser on a Linux computer.
- On servers on the internet: other people, passwords and a whole match. A
  server with PunkBuster can't be joined, as on Mac and Windows; the game says
  at once that the server needs it.
- A Linux game joining a match hosted in a tab.
- Whether the real key server keeps two keys of one address side by side, or
  only the last one.
- The sound from a loudspeaker, a microphone and a screen reader.
- Korean, Chinese and Japanese text typed into the game.
