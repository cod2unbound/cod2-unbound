# Changelog

All notable changes to CoD2 Unbound are documented here, following
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Until 0.3.6 the app
was called CoD2 Silicon, and the entries from before then still use that name.

## [0.7.1] - 2027-01-02

Use one drive for all your CDs. On Windows and Linux, add CoD2x menus and icons from Settings.
[What was tested and what was not](docs/macos-port/release-0.7.1-verification.md)

### Added

- In Graphics, Picture effects turns glow, heat haze and soft smoke edges on or off together.
- On Windows and Linux, open Settings → Game Data to download CoD2x menus and icons or copy them from a folder.

**On Linux**

- Choose Install from Discs in Setup to use a DVD, CDs or folders copied from your discs.

### Changed

- On Mac, Windows and Linux, Setup keeps the files from each CD while you put the next one in the same drive.
- If a download stops for five seconds, you’ll see “Waiting for the server…” in place of the time left.

**In the browser**

- The game page now matches the launcher when you choose a folder, load the game or transfer files.
- When you hold your phone upright, the touch buttons have more room.

### Fixed

- Large downloads show the right percentage and time left.
- Long translated server messages end on a whole character.
- On Windows and Linux, the Setup picture fills the window behind the buttons.

**In the browser**

- At the default resolution, the picture fits the tab when you turn your phone or the browser bars move.
- Brightness follows the same steps as the desktop game.
- You can pick the same folder again after an interrupted copy.
- If a loadout fails to save, you keep your edits and can retry without losing newer changes from another tab.
- The hosting controls fold away again when you leave Manage.

**On Mac**

- Setup finds your game if you renamed its Steam folder in Wine.

**On Windows**

- Setup can read CDs that used to fail a Windows file check.
- If game files are missing, Setup links to a checklist for your game folder.

## [0.7.0] - 2026-12-31

Call of Duty 2 multiplayer comes to Linux. You can also install from disc
on Mac and Windows, and try touch controls in your browser.
[What was tested and what was not](docs/macos-port/release-0.7.0-verification.md)

### Added

- When you export recording statistics as JSON, you can include recorded chat.
- If you choose to send usage data in Setup, it includes the steps you took
  to get there.
- On Mac and Windows, Setup can copy game files from supported discs and disc
  folders without running the old installer.
- On Mac and Windows, invite friends on your network to a private match. Stop
  sharing disconnects those guests and keeps the match running.
- When hosting Original 1.3 on Mac or Windows, you can turn on voice chat.
  Pick a microphone or choose Off to listen only. Monitoring changes take
  effect while you talk.
- On Mac, try Sharper scaling and HDR in Display. Sharper scaling works below
  full size. HDR needs a compatible display.
- On PCs with two graphics chips, Display shows the Windows preference for
  each edition and opens the system setting.
- In the browser, try touch controls for this tab on phones and tablets. Move
  and resize the buttons to fit.
- In the browser, review a shared recording’s source before opening it.
  Settings lists sites you contacted in this tab.
- Linux x86-64 multiplayer builds for Original 1.3 and CoD2x, with a GTK 3
  launcher, Vulkan rendering, SDL sound and input, and optional desktop
  integration for links, configs and recordings. The [Linux build guide](docs/linux.md)
  covers the archive, AppImage, Flatpak, Ubuntu 24.04 deb and separate dedicated servers.
  [One Ubuntu laptop and three test systems](docs/macos-port/release-0.7.0-verification.md).
- The Linux launcher explains how to add each package to Steam and saves
  artwork for the shortcut. In Gaming Mode it offers keyboard help for
  text fields.
- The Linux Library can replay a match on the map, follow a player, show
  heat maps and open the recording in the game at the selected time.
  Saved problem reports can include up to five recent game diagnostics.
- Linux setup can review an existing profile and open Servers when you
  finish. Server selection now follows the visible list. Hosting can export
  a draft configuration before saving it or starting a server.
- Home can show a recent server without changing saved filters. Joining
  an Original server from Hosting with CoD2x now checks that the same
  server is still running after review.
- The Linux launcher adds more Jump actions, a screenshot viewer with
  zoom and image copying, and a local preview for written problem reports.
- In the Linux Library, Demo Preview shows a recording’s date, size, map
  and length when available. All Matches on Home opens the match history.
- On Linux, Library and Server Downloads each have a Trash list. You can
  restore files after reopening the launcher or confirm permanent deletion
  one file at a time to free space.
- In Linux Player Setups, Compare shows how a player’s settings differ from
  your active loadout. Take Theirs copies one setting at a time in Expert.

### Changed

- On Mac and Linux, Setup looks in more Steam libraries and folders used to
  run Windows games. On Mac you can also choose a bottle yourself.
- On Mac and Windows, Setup checks your computer, disk space and game files
  before saving a folder. You can check again in Settings. On Mac, Setup
  remembers finished steps and explains incomplete downloads.
- On Mac and Windows, launcher errors have numbers you can include in a
  report.
- On Mac and Linux, the game sleeps for most of the wait between frames.
- The game can reply to a server’s opening menu before drawing the first
  picture.
- Original servers can list more custom maps for download.
- In the browser, hosting controls fold into the corner after five seconds.
  Copy Link stays in reach.
- When a vote expires, Linux and Windows hosts round the abstention weight
  as their original servers did. Mac hosts keep the original Mac rounding.

### Fixed

- Going back in a recording keeps your weapon closer to the angle you saw the
  first time.
- Starting the game directly with an empty players folder creates a player.
  Test players no longer count towards a vote.
- Mac and Windows accept longer game paths and tell you when a path or launch
  option won’t fit. Windows Setup can install in deeper folders.
- On Mac, hosted server cards line up. Full screen returns after the display
  wakes and uses the selected refresh rate when available.
- On Mac, textures keep more detail below full size. In DirectX 7 mode smoke
  follows walls and slopes more closely.
- On Windows, Library search and news text stay clear at larger display sizes.
  The game waits until you host to open its default listening port.
- The browser keeps extra settings when you switch a large profile to Original
  1.3 and explains how to reopen it if needed. It ignores a single large mouse
  jump during small movements.
- On Linux, Home fits small windows and the sidebar folds away. The launcher
  returns after playing on Wayland. Launch uses the selected loadout without
  asking for a player again.
- On Linux, the game explains when a graphics chip lacks required features.
  CoD2x recognizes more system disks and explains why it cannot run on live
  media.
- On Linux, uniforms keep their colors when the model cache fills up.
- On Linux, Verify Game Files shows progress, names missing or damaged
  archives and explains how to repair them. Stopping keeps the last result.
- The Linux launcher asks before discarding edits to an advanced bind when
  you switch loadouts. Switching windows cancels key capture.
- On Linux, stopping a hosted server keeps a config you edited or replaced.
  Log cleanup leaves unrelated files alone.
- If Linux desktop registration fails while adding the launcher, it removes
  the icons and file associations it just added so you can try again.

## [0.6.3] - 2026-12-27

Your recorded matches seen from above, quick jumps back in a recording, and walls and
posters as in the original game. For Mac, Windows and the browser.
[What was tested and what was not](docs/macos-port/release-0.6.3-verification.md)

### New

- Library: a recording has a third view, Map. It shows the match from above, with
  players, their paths, grenades, kills and the bomb. You can play it at half to eight
  times the speed, go from round to round, follow a player and watch the recording
  from that moment.
- Heat maps show where a player, a team or everyone was, killed or died.
- The map says where the recording doesn't know. A hollow mark is the last place a
  player was seen.
- A saved problem report now also says what led up to the game's last five errors,
  crashes or freezes: how the connection did, map loads, slow frames and downloads,
  without names, chat or addresses.

### Changed

- Going back in a recording is quick at any point, also near the end of a long match.

### Fixed

- Walls and posters that lie on each other are drawn in the order of the Windows game.
  A dark patch on a wall in Toujane is gone, and in Downtown other posters are on top
  than in 0.6.2.
- Recordings: bullet holes stay when you jump, and players keep their shadows after a
  long jump.
- Recordings: a player who never fired is no longer given a shot when a round starts in
  a gap of the recording.
- A server you host lists players with the same score and deaths in the original
  game's order, and of two weapons at the same distance you pick up the same one as
  there.
- In a recording's kills, "Weapon not recorded" is no longer cut off.
- In the browser, Connect to Address shows a server's own time from the first answer.
- On the Mac, the game no longer pauses for a moment half a minute after it starts.
- On the Mac, the first time you play a map, the picture no longer stops for a moment at
  the first shot, scope, grenade or smoke. The map takes up to 0.4 seconds longer to
  load that first time.
- On the Mac, Original 1.3 no longer asks about safe mode when you start it from the
  launcher.
- On Windows, a second copy of Original 1.3 on the same profile ends at once. Two
  copies saved to the same settings file.
- On Windows, Original 1.3 asks about safe mode after it ended badly when you start it
  directly, as the original does.
- On Windows, the launcher fits small and strongly scaled screens.
- On Windows, Add Map opens at once when a mod brings hundreds of maps.
- On Windows, a recording's table of players keeps the names with large text.
- On Windows, a hosted server no longer says Running in the list after you stopped it.
- On Mac and Windows, the keyboard stays on a hosted server's page after Start, Stop
  and Edit, and a screen reader hears what each copy button copies.

## [0.6.2] - 2026-12-26

A join code for your friends, a look at whether your public server is seen, and every
player's numbers in a recording. For Mac, Windows and the browser.
[What was tested and what was not](docs/macos-port/release-0.6.2-verification.md)

### New

- A join code: a server's address in eight or twelve characters, to read out or
  paste. Connect to Address takes it on every system, and a mistyped code is noticed
  before anything is asked.
- Hosting on Mac and Windows says whether your public server was seen in the
  public list, what to look at when it wasn't, and shows its internet address and
  join code.
- The players of a recording have their numbers: kills, deaths, head shots, first
  kills and rounds with three kills or more. Open a player to see every round, the
  kills by weapon and the shots.
- The page of a recording says why each round ended.
- Save Statistics… writes a recording's numbers to a table or a JSON file.
  Players' names are in it, chat isn't.
- In the browser, after a match that ran slowly, Settings › Display offers a
  smaller render scale once.

### Changed

- zPAM 4.09 to 4.13 are known: the ready check and the notes in Configs go by
  their rules.

### Fixed

- A complete game that still holds the Steam download tool's folder is taken as your
  game folder on Mac and Windows. An unfinished download is still refused.
- An update that was found is offered again when you open the launcher later the
  same day, and Install says so when that version is no longer offered.
- Hosting adds a mod with tens of thousands of entries in a moment, without
  holding the window. On the Mac, Add Map scrolls when a pack has many maps.
- Report a Problem calls the size of the game's picture “Picture” instead of
  “Window”.
- On Windows, Clear Recent has a row of its own. It lay on the last server of a
  long list.
- On Windows, the server list stands still while servers answer, also with large
  text.
- On Windows, when the uninstaller couldn't move some of your files to the Recycle
  Bin, it opens their folder after its last message, not over it.
- On Windows, a file moved to the Recycle Bin stays where it is when the bin's
  size was changed while the launcher was open. Windows could ask about deleting
  it for good.
- On Windows, a server you host starts again after the launcher crashed while it was
  running.
- On Windows, the launcher also refuses an update that was changed in the empty
  bytes behind its signature. No part of the program could differ that way.
- With VoiceOver, pressing a recording in Library › Demos opens its page.
- Recordings: when the player you follow is not on the next map, you see the
  recording player until they are, and a line says so.
- Recordings: a teammate's icon no longer fills the picture when the free camera
  stands where they stand.
- Recordings: after a jump, running players are at the right point of their step.
- On the Mac, soldiers keep their colors with `r_skinCache 0` and on very full
  servers.

## [0.6.1] - 2026-12-26

A kick or ban that meets only the player you mean, a problem report without a GitHub
account, and a steadier browser version. For Mac, Windows and the browser.
[What was tested and what was not](docs/macos-port/release-0.6.1-verification.md)

### In the browser

- The original game starts with the same picture settings as in the Mac app:
  glow, distortion, the softer edges of smoke and the shadows of players are on. A
  game you have set up already keeps its settings.
- In Brave the picture fills the screen in full screen at once, also in a match
  you host.
- Of two posters that hang over each other, the same one is always on top. It
  could change from one start of a map to the next.
- The game does less work for each picture: trees, crates and the other things
  that stand in a map stay on the graphics card. The picture is the same.
- With a slow graphics card, the view follows the mouse a little sooner in
  Chrome and Brave.
- A short break in your internet connection no longer throws you out of a match.
  The game waits, connects again by itself and plays on in the same place, for
  up to about half a minute.
- Maps and mods of a match you host in the browser reach your players many times
  faster: 20 MB in about a minute, where it took ten or more. The match comes first:
  the download slows down when your connection is full. The files pass through
  the site while a player gets them, and it keeps none.
- The page asks before you join: when a server needs PunkBuster, a password or a
  CD key that isn't stored yet. When a server sends you away, the page says why.
- When a crash report is blocked, the page says by what and how to allow it.
- The game's page can contact only its own site and its relays.
- When you leave the game's page with the Back button or another address, you
  are off the server at once. Your player used to stand there for a minute and
  more.
- Joining an Original 1.3 server is up to two seconds faster.
- Nobody can join an Original 1.3 server as another browser player with a
  changed page. A kick or ban always meets the player it was meant for.
- A server you host starts with its own files and the game's only. A map or mod
  that you downloaded elsewhere could still take the place of a file with the
  same name in its first moments.
- When a later map of your server is missing or damaged, the game and Hosting
  say which one. The match used to end, or to stand still, without a word.
- The log of a server you host is saved every two seconds, and once more when
  its page closes. Its last ten seconds could be missing.
- Home no longer says that the game stopped when only a map of your server was
  damaged.

### In the launchers for Mac and Windows

- Report a Problem is a short form now, and you need no GitHub account. You see
  everything that becomes public before it is sent. CD keys, passwords and
  addresses are blanked first.
- The launcher asks before you join, not the game after it has loaded: when a
  server needs PunkBuster, a password or a CD key that isn't stored yet. The Mac
  launcher had no such question for PunkBuster and the CD key.
- When the game closes a few seconds after a join, Join Again is one button away.
- When the game can't start because one of its files is missing, the launcher
  names the file.
- Binds shows the keys the game sets by itself, so a new loadout is no longer
  empty there.
- Hosting says before the start when an Original 1.3 server has more map and mod
  files than its players can be told about, and offers CoD2x instead.
- A game folder inside the launcher's own folder is refused, with the reason. One
  that is already in use there keeps working. Uninstalling leaves any other
  copy of the game where it is and names its folder.
- In the update window, the buttons and the notes stay in view on a small screen.
- Notices about a running game go away when the game closes.
- Beside a CD key stands what was checked: that it looks right. Whether it may
  play online is decided when you join a server.
- The note beside the CD key says that every server you join gets a hash of your
  key, as in the original game. It named only CoD2x servers, and so did Settings ›
  Privacy on Windows. What the game sends has not changed.
- When two games ran and the second one crashed, the crash is noticed as well.
- On the Mac, the launcher shows its window again after it was forced to quit
  during a game.
- On Windows, Updates says that the launcher is up to date only after a check. It
  also said so after a new start, when an update had been found before.
- On Windows, the launcher no longer closes by itself just after it opens. That
  happened when Windows could not write the list behind its taskbar button, for
  example while another program held that file.
- On Windows, the launcher always ends when you close it. It could stay behind
  unseen, and an update then waited for it and gave up.
- On Windows, an update could end with the old version open again, because Windows
  still held the launcher's file for a moment. Setup waits for it now.

### In the game for Mac and Windows

- In the CoD2x edition, a map that loads slowly from a slow disk is no longer
  taken for a freeze. The game could offer to close itself in the middle of a
  first load. A real freeze is still noticed.
- When a map or mod from a server does not fit on your disk, the join ends at once
  and the game says so. It used to fetch the file a second time, slowly, until
  the disk was full.
- When a mod has more menus than the game can load, the game says so, also when a
  server sends the mod. It used to blame the memory or to name a part of the
  program. The log keeps this line, and any other error that ends the game.
- Of two posters that hang over each other, the same one is always on top. It
  could change from one start of a map to the next.
- Watching a recording leaves your own settings alone. A server can change a
  setting of your game, and a recording made there changed it again each time
  you watched it.
- A ban holds on a server you start in the game and play on yourself. A player
  banned with `banUser` could come straight back in, and `unbanUser` did
  nothing.
- The check beside a server says that some of the settings a server changes can
  stay that way after you leave. It used to say that they apply only while you
  play there.
- A kick or ban on an Original 1.3 server you host meets only that player. Until
  now it could go by the network address, so it could also keep out others in
  the same home, or others who play in a browser.
- The log of a server you host from the launcher no longer shows needless lines
  such as `Unknown command "empty"`.
- The launcher offers an update, and lists it in What's New, only when the
  release has a file for your system.

## [0.6.0] - 2026-12-25

Call of Duty 2 multiplayer in a browser tab, with nothing to install. You need
your own copy of the game. This release is for the browser only: the Mac and
Windows programs stay at 0.5.3 and need no update.

### For players

#### New

- Play in a browser at [web.cod2unbound.com](https://web.cod2unbound.com), on a
  computer with a keyboard and a mouse. Chrome, Brave and Firefox were tested on
  a Mac, and Brave, Edge and Firefox on Windows.
- Setup copies the files it needs from the folder of your own Call of Duty 2,
  version 1.3, into the browser: about 3.7 GB. They are not uploaded. To join
  servers you need your CD key.
- Join Original 1.3 and CoD2x servers on the internet, from the list, by address
  or from a link. When a server uses its own map or mod, the game downloads it
  as you join.
- Play zPAM matches. Search and Destroy was played to the end on our own servers
  with zPAM 3.36 and 4.13.
- Host a match from the tab. Others join with a link or the address, from a
  browser or with the Mac or Windows game. You can set a password, use your own
  maps and mods or zPAM's rules, change to the next map and kick players.
- Watch recordings. Library shows the rounds and kills of a recording; play it
  in the game and jump forward or back.
- Use your config. Import a config file and look at every line before anything
  changes. Check-up and History are there too.
- Remove everything again. Settings › Advanced lists what this browser keeps,
  with its size, and deletes it. Removing your CD key is a separate choice.

#### Fixed

The page was online before this release. These faults were in it and are gone:

- The mouse felt heavy on slow graphics chips, because too many finished frames
  waited there.
- A new player's first download from a server could be refused.
- Browsers asked to save the password of a match.
- The game waited for the Full Screen button. Now your first click or key in the
  game fills the screen, unless you chose In This Tab.
- On Windows, scroll bars showed around the bar over a match you host.

### Known limitations

- In Brave and Firefox, Esc also leaves full screen. Your next click or key in
  the game brings it back.
- In Brave, a match you host keeps the picture size it started with in full
  screen until it ends, because Brave doesn't tell the page the real size of the
  screen.
- Brave blocks crash reports, even if you allowed them.
- A server you host ends when you close its tab.
- Maps and mods that players get from your tab are slow: about a minute for each
  megabyte.
- With Original 1.3, a server you host can offer up to nine map or mod files,
  fewer with long names.
- On a slow computer, the first join on a zPAM server from a new browser can end
  on a black screen that asks you to download zPAM. Reconnect once.
- You can't join servers on your own network from a browser. Use the app for Mac
  or Windows for those.
- CoD2x servers know a browser player by an ID made from the CD key. A server
  that isn't hosted in a browser can't tell a copied ID from yours, so somebody
  with a changed game could get it banned.
- On an Original 1.3 server hosted with the Mac or Windows version of CoD2
  Unbound, up to 0.5.3, a kick or ban for one browser player can keep other
  browser players out too. On other Original 1.3 servers it goes by each
  player's own CD key. (Corrected after the release: this entry first said it
  of every Original 1.3 server.)
- After a game in the browser, your CD key can stay "in use" for the installed
  game for up to about a quarter of an hour.

### Technical

- Game traffic goes through the CoD2 Unbound relay, because a web page can't
  send it by itself.

## [0.5.3] - 2026-12-24

Uninstall with a choice for your files, a Kick that works for every player, and
fixes for Mac and Windows.

### For players

#### New

- Uninstall CoD2 Unbound properly. You choose what happens to your loadouts,
  demos, screenshots and hosted servers: they stay, or they go to the Trash or
  the Recycle Bin. Removing your CD key is a separate choice, and your Call of
  Duty 2 game folder isn't touched. On the Mac: Settings › Advanced. On Windows:
  Settings › Apps › Installed apps.

#### Fixed

- Team mates' flags, objective letters, glow and blur show at every screen size.
  With Direct3D 9 they were missing at some, for example on a 16-inch MacBook
  Pro. A light line at the bottom of the picture is gone there too.
- Kick on a server you host works for every player. The list of players also
  says when they can join again: after 5 minutes, or at once in Original 1.3 on
  your own network.
- Check-up judges your loadout again after you have played, and so does the
  check before you join a server. Before, one of the game's own keys made both
  give up.
- A damaged map or mod archive, or a menu file with mistakes, no longer freezes
  or closes the game.
- Watching a recording from a round or a kill no longer closes the game when a
  new weapon came in during the match.

#### Also fixed

- When the game can't start or join, for example because no CD key is stored, a
  message says why. Before, the Windows game closed without a word, and the Mac
  game showed only an error code.
- When an update is offered, What's New lists what it brings. Before, the button
  was missing.
- After the first game with a loadout, History no longer lists settings and keys
  the game only wrote down unchanged.

**On Mac**

- Kick and Next Map keep working on a server you host when you change its admin
  password while it runs. The change applies the next time the server starts.
- The check before you join judges your loadout for CoD2x servers with zPAM
  4.08. Before, it never gave an answer there.
- The launcher always returns to the recording's page after you watch it.
  Before, it sometimes stayed on Home.
- A recording with a space in its name plays without being renamed first.
- In Settings › Advanced, the Tab key moves on from the extra launch options to
  the buttons below.

**On Windows**

- Watching a recording with a space in its name no longer leaves a second one in
  Library.
- A file too big for the Recycle Bin stays where it is, and the launcher says
  so. Before, Windows offered to delete it for good.
- "Launching Call of Duty 2…" goes away when the game has closed. Before, the
  line could stay on the Hosting and Servers pages.
- The check before you join a server no longer counts settings that the server
  sets itself.

### Known limitations

- On the Mac, the launcher can start without a window if it was forced to quit
  during a game. Click its icon in the Dock to bring the window back.
- If CoD2 Unbound was installed for all users of a Windows PC, uninstalling
  always keeps your files.
- An Original 1.3 server can offer about seven custom map or mod files, fewer
  with long names. With more, players who don't have them can't join. CoD2x
  servers can offer many more.

### Technical

- The game checks the size of its tables when a mod brings unusually many
  entries.
- Mac and Windows packages are built from the same release commit.

## [0.5.2] - 2026-12-23

A player for your recordings, custom maps and mods, downloads that resume, and
fixes for Mac and Windows.

### For players

**A player for your recordings**

- Library › Demos opens a recording. You see its rounds, every kill with the
  time, the weapon and the players, and the last scoreboard. Choose a round or
  a kill to watch from there. When you leave the game, the launcher is back
  where you were.
- Move the mouse while a recording plays, and a bar shows its time line with
  the rounds, kills and bombs. Pause, go back or forward, go to the next
  round, or play from a tenth of the speed to four times as fast.
- Watch as the player who recorded it, follow another player, or move the
  camera freely. Other players can be missing: a recording holds only what
  the server sent to its player.
- If you leave the mouse alone, a recording plays as before.

**Custom maps and mods**

- Add your own maps and a mod to a server you host, from the launcher. They
  stay in that server's own folder, and its maps and game types appear in the
  usual menus.
- Players who don't have them download them when they join, from your server
  or from a web address you give.
- Server details say when a server runs a mod or a custom map, before you
  join.
- Settings › Game Data › Server downloads lists what the game downloads from
  this version on, and moves any of it to the Trash or the Recycle Bin. Files
  you added by hand are never listed.
- A download from a web address resumes after a broken connection, tries
  again after a short failure, and falls back to the game server. If it still
  fails, the game says why.
- A map or mod that changes on the web server while you download it is
  fetched again whole, and files from web servers that compress them now
  download.
- Maps and mods over 64 MB now finish when the game server sends them.
- In the CoD2x edition, a custom map from a server that doesn't check files
  (`sv_pure 0`) loads instead of downloading again and again.
- A map or mod that cannot be saved in the game folder now ends the download
  with a message. Before, the game fetched it again and again.
- Your Allow Downloading setting stays as you set it.
- Hosting says about how long players wait when your maps and mods come from
  the game server, and what a web address changes.
- A faulty or damaged custom map, model, effect or image no longer crashes or
  freezes the game or a server. The game leaves the faulty part out, or
  returns to the menu and says what is wrong.

**Game files and setups**

- Setup checks that your Call of Duty 2 folder is complete. If a file is
  missing or damaged, it names the file and says what to do.
- Settings › Game Data › Verify Game Files reads every file in full, and Home
  tells you when one is damaged. Your game folder is only read, never changed.
- When you share or import a setup, a key that does several things keeps its
  main one, such as moving or firing. Before, the whole key was left out.
- Loadout folders you copied over before the first start are used, or offered
  when there are several. Before, the launcher stopped with "Refresh before
  saving".

**Joining and playing**

- Joining an Original 1.3 server from CoD2x no longer switches your edition.
- When a server wants to open a web page, the game asks you first and shows
  the address. The page opens only if you choose Yes, and the game keeps
  running.
- If the next map never arrives after a match, the game joins the server
  again by itself.
- If a server restarts the round while you download, you still get into the
  match.
- If a mod or a server's archive carries its own `config_mp.cfg`, your name,
  controls and other saved settings are kept.
- If a mod's menus don't load, the game shows the error and returns to the
  main menu instead of a black screen.
- In Original 1.3, some players could not be heard in voice chat, depending
  on their connection. That is fixed.
- The launcher's server list opens with your saved servers and refreshes much
  sooner. You can stop a refresh or quit during one, and what already
  answered is kept.
- A favorite or recent server that doesn't answer stays in your list, says
  so, and can be refreshed on its own.
- In the game's own server list, a server you just added to Favorites is
  asked for its details even when empty servers are hidden.
- The game's local server list asks on every network your computer is on, not
  on one of them only, and lists a server that runs 0.5.2 once.
- A new or imported loadout no longer makes Original 1.3 ask to set optimal
  settings.
- An update no longer sends you back to Setup when your game folder still
  holds the download tool's leftovers.
- In Original 1.3, long chat lines fade at the right edge again.
- A player moving under a mounted machine gun no longer leaves the gunner
  above the ground.
- From the next update on, Home says which of your hosted servers the update
  stopped, and can start them again.

**On Mac**

- Fixed short sound dropouts during play.
- New installations open the game in macOS Full Screen. If you already have
  CoD2 Unbound, your choice stays.
- In macOS Full Screen, the game takes the mouse back after Mission Control.
- Switching to another app from Fullscreen no longer leaves the game's window
  on top of it.
- If you quit the game from the launcher or the Dock during a match, you leave
  the server at once. Before, your player stayed there for up to four minutes,
  and Original 1.3 asked about safe mode at the next start.
- In the smallest launcher window, the server count and Refresh stay in sight.
- If a server on your local network doesn't answer, its details name the
  macOS switch that may be off.
- In the CoD2x edition, you can keep turning while a quick message menu is
  open.
- A server you join by starting the game appears in Recent only once the game
  has taken the link.
- Each screen choice has one name and one description everywhere.
- Startup questions show readable text, and a server link you opened
  meanwhile connects after you answer.
- With Metal, a blurred screen and the glow at small resolutions are no
  longer upside down.
- With Metal, player shadows fall where they do in the original game.
- The launcher does much less work while it is open and nothing changes.

**On Windows**

- The launcher opens again right after you close it, even while the servers
  you host are still stopping.
- If the game can't start its graphics, Home says why and offers the next
  step.
- After an update, Home says that it went in. From the next update on, the
  launcher asks before an update stops a server you host.
- Setup and Hosting explain what the Windows firewall question is for.
- Player Setups has a second address for when the first doesn't answer.
- In the CoD2x edition, the film colour settings work with Direct3D 9.
- With Direct3D 9, player shadows fall where they do in the original game.
- With anti-aliasing, the world no longer disappears on graphics drivers that
  offer several quality levels.

**Getting help**

- Save Problem Report… puts your logs, settings and version details in one
  file for whoever helps you, with your CD key, passwords and name taken out
  and the addresses in the logs blanked. The app sends it nowhere.

### Known limitations

- Recordings have no sound below half and above twice the speed.
- A recording may lack kills that happened while its player watched a kill
  cam.
- After you go to another moment, bullet marks and smoke older than five
  seconds are missing. If you pause right there, a muzzle flash can still be
  lit.
- On an older PC, going back near the end of a recording takes up to a second,
  and about three seconds in a recording of an hour.
- On Windows, a server you join with the game closed appears in Recent as
  soon as the game starts, even if the join doesn't go through.
- On a Windows laptop with two graphics chips, a new loadout may still raise
  "Set Optimal Settings?" once in Original 1.3. This was not tested.
- In the game's local server list, a server that shares two networks with you
  and runs an older version is still listed once per network.
- The anti-aliasing fix on Windows was seen only with the condition forced,
  because our test drivers offer one quality level.
- Not tested, for lack of the hardware: a second display, a Windows 11 PC
  with its own graphics card, NVIDIA cards, and a Mac with a notch.

### Technical

- `demo <name> <milliseconds>` starts a recording at that time. While one
  plays, `demo_seek`, `demo_round`, `demo_pause`, `demo_step`, `demo_speed`
  and `demo_camera` do what the bar does.
- Downloads follow only http and https addresses, never write through a link,
  and never grow past the size the server announced.
- The game checks the numbers a server sends, and a server those its players
  send, before it uses them.
- Raising `sv_maxclients` during a match takes effect with the next map.
  Before, it could crash the server.
- A resolution typed in the console that your display doesn't offer is
  refused, as in the original.
- Two edge settings of bloom and fog no longer spoil the picture.
- A mod's own `server.cfg` no longer replaces the settings of a server you
  host. The launcher's file is now `unbound_server.cfg`.
- The game reads and writes `config_mp.cfg`, and a dedicated server
  `config_mp_server.cfg`, in `main` only. Copies inside a mod's folder are no
  longer used.
- A dedicated server also lets a player in when the round restarts while the
  game server is sending them a file.
- A kicked test client frees its slot, and running out of effects memory no
  longer crashes the game.
- CoD2x recordings find custom maps kept in the `movie` folder.
- The CoD2x update message says which servers you can still join.
- On Windows, the CoD2x crash report no longer carries console text, and time
  the computer spent asleep no longer counts as a freeze.
- Game logs kept by the launcher hide server and network addresses, and leave
  out later lines that repeat a password typed in the console.
- On Windows, script numbers print their exponents as the original does, and
  absolute mouse reports are ignored.
- On Mac with OpenGL, decals such as the grime on window glass are drawn at
  the same depth as on Windows.
- The Metal library is updated.
- Mac and Windows packages are built from the same release commit.

## [0.5.1] - 2026-12-14

Fixes for Windows and Mac.

### For players

- On Windows, the game's resolution list now comes from your display, as in
  the original game.
- On Windows, keypad Page Up and Page Down scroll the scoreboard.
- On Windows, the `r_gpuSync` setting works, as in the original game.
- On Windows, Ctrl+Enter and Ctrl+Shift+Enter work right after Settings
  closes.
- On Windows, Setup and Settings refuse a game folder whose path is too long
  for the game to open, and say what to do. The Mac already did.
- On Windows, Setup's Continue becomes available as soon as the config step
  shows Ready.
- Join Server: a saved Game Type filter outside the list no longer crashes
  the game.
- Join Server: servers on your local network appear on the first refresh.
- Create Server: a saved map choice outside the list no longer crashes the
  game, and after switching to a mod with fewer game types, the game type and
  map stay within their lists.
- A damaged recording is refused instead of crashing the game.

### Known limitations

- This is the first update the Windows launcher installs by itself. Before
  release it could only be tried with test builds. If the update does not
  start, download Setup and run it over your copy.
- On Windows, anti-aliasing now uses the highest quality level the graphics
  driver offers for both the picture and its depth buffer, and a window
  opens on the display at its saved position. These were only tried with
  drivers that offer one quality level and with one display, where nothing
  changes.

### Technical

- On Windows, the game log names the graphics card, and a dedicated server
  says it has no display.
- On Windows, models skinned outside the skin cache keep their vertex
  colours, and static-model buffers are locked as the original locks them.
- On Windows, a 1 ms wait in the game lasts about 1 ms instead of a whole
  system clock tick.
- Reading a file: a negative byte count reads nothing, and weapon, sound and
  damage tables shorter than their header are refused.
- The Windows server download's README shows how to check the download.
- Mac and Windows packages are built from the same release commit.

## [0.5.0] - 2026-12-12

CoD2 Unbound comes to Windows.

### For players

- **CoD2 Unbound now runs on Windows 10 (22H2) and Windows 11, on x64 PCs.**
  One signed installer sets up the launcher with both editions, Original 1.3
  and CoD2x 1.4.6.8.
- On Windows, Setup asks for your copy of the game and can bring in the
  config from a player profile it finds. Like on Mac, it asks whether to send
  crash reports and usage data, and Settings › Privacy can change either
  answer.
- On Windows, Launch opens the game at its own menu and Join connects to a
  server, in both editions. Ctrl+Enter launches the game and
  Ctrl+Shift+Enter rejoins the last server.
- On Windows, the game draws with Direct3D 9. DirectX 7 stays as a choice in
  Settings › Display.
- On Windows, host a server from the launcher, or run the dedicated server
  from its own download.
- On Mac, this release plays exactly as 0.4.9 did; only the version and
  What's New change.

### Known limitations

- This first Windows release is installed with Setup. Updates from inside
  the Windows launcher start with the next release.

### Technical

- On Windows, Setup, the launcher, the game and server programs and the
  server download's catalogue are signed by the project and time-stamped.
- The Windows launcher is self-contained: it needs no separate .NET or
  Windows App SDK install.
- On Windows, the game builds SDL2 and curl into its own programs. Direct3D 9
  and its shader compiler come with Windows.
- The Mac package is built, signed and notarized from the same release
  commit as the Windows one.

## [0.4.9] - 2026-12-11

Setup finds more existing game copies on Mac.

### For players

- **Setup can find a complete game copy in the standard CrossOver and Wine folders.**
- Setup asks you to move or copy the game folder to a shorter path when its path is too long for the game.
- Player Setups can load its signed catalogue from cod2unbound.com when the
  primary host is unavailable.
- When you install an update while hosting, the launcher names the servers
  it will stop and shows how many players will be disconnected when it has
  a count. You can cancel and keep hosting.
- On the next public refresh, servers that stayed silent last time are
  checked after the rest.

### Known limitations

- For Whisky bottles and bottles in a custom location, choose the game
  folder yourself. Setup does not bring in a profile or CD key from a
  bottle it finds automatically.

### Technical

- Both catalogue hosts use the same signature and revision checks.
- After you confirm, the launcher waits for the hosted servers to stop
  before requesting the update files.
- The refresh order changes without changing the number of queries.

## [0.4.8] - 2026-12-11

Server links can join while the game is open on Mac.

### For players

- **Connect to Address works with the game open.** Use Join after opening a
  server link or typing an address to connect in the game you already have open.
- The Original 1.3 game window is now titled CoD2 Unbound when using Metal.

### Technical

- Connect to Address uses the same handoff to a running game as Join on Home.
- The CoD2x source export uses the engine’s server-link parser.

## [0.4.7] - 2026-12-10

Join now connects in Original 1.3 on Mac.

### For players

- **Join now connects in Original 1.3.** Join used to open the game and leave
  it at the menu. Join in Servers and on Home now starts the game and
  connects, and Join on Home also works with the game already open. A server
  link opened with the game closed can also start the game and connect.
- If you choose approximate shaders, the game window now says so in its title.

### Technical

- The Mac OpenGL client stops before opening a window if no shader cache is
  named and approximate shaders have not been chosen. The startup message
  explains how to set either option.
- Opening the packaged game helper by itself now shows an alert to open
  CoD2 Unbound when the shader check refuses the start.
- Mac test tools use a shared helper that selects prepared shaders by default,
  checks the game log and records the shader choice alongside the results.
- Four Windows declarations now use the Boolean return type their functions
  define.

## [0.4.6] - 2026-12-10

A full saved server list comes back.

### For players

- **A full server list is kept.** When the game's saved list of servers was
  full (128 favorites, or 20,000 servers from the internet list), the next
  start threw the whole list away, favorites included, and it began empty.
  It now comes back as it was saved. A list saved by an earlier version loads
  as before, and a list file that was cut short still starts an empty list.

### Technical

- A material that hands the colour-mixer shader its weights as a constant is
  read correctly: the constant's name was compared after the next word of the
  file had taken its place. No stock material is affected, and the picture is
  the same in every compared view; only custom materials can differ.
- The spectator "following" banner checks that the next game update has
  arrived before reading it. The game never draws the banner without one, so
  nothing changes on screen.
- Script functions and effect bone lookups are declared as they are defined.
  Nothing changes in play: a recorded match replays the same.

## [0.4.5] - 2026-12-05

Launch opens the game's menu, and setup asks for your config.

### For players

- **Launch opens the game at its own menu.** The Launch button on Home, ⌘↩,
  File › Launch and the Dock menu no longer rejoin the last server. Joining a
  named server is called **Join** everywhere, and **Rejoin Last Server**
  (⇧⌘↩) takes the place of Open Game Menu.
- **Setup asks for your config.** "Make it yours" offers the game's defaults
  or your own config: a `.cfg` file or a player profile, including one found
  in the game folder you chose. You review it before anything is used, and
  your name is filled in from it.
- Configs shows when a loadout you shared is listed in Player Setups and opens
  it there. Player Setups show the same mouse distance on cards, in a setup's
  details, in comparisons and in the import review.
- The server list keeps its rows on screen while it refreshes.
- Original 1.3 keeps the graphics choices from setup on a new profile's first
  start, instead of replacing them with its recommended settings.
- A CoD2x window as large as the display turns borderless on Retina displays.
- The game holds long text and file names from servers, players, menus, sounds
  and maps inside their limits, and a script fix stops a canceled wait from
  reusing old local variables.
- macOS says why the app asks for Local Network access. Settings › Privacy
  explains when setup contacts Steam and how its sign-in works. The room a
  Steam download needs is shown as a rounded estimate.
- Keyboard focus rings follow the shape of their buttons, and the usage
  question starts on its main button.
- Usage data, if you send it: Launch no longer counts as joining a server.
  "See what's sent" says a join comes from a list or recent history, a
  favorite, a link or a typed address.

### For hosts

- With `sv_wwwDownload` on and `sv_wwwDlDisconnected 0`, a player who is
  downloading when the map changes or restarts finishes joining instead of
  waiting on the connecting screen.
- The scoreboard a server sends carries whole player rows only, as many as
  fit in one message.

### For releases

- The shipped launcher no longer contains the sample screens used for its
  design captures.
- The release check reports package components it does not expect.

## [0.4.4] - 2026-11-29

Stricter game input checks and more private LAN hosting.

### For players

- The game checks what it receives from servers, players and map files more
  strictly. A settings update during play also leaves the next chat message
  alone.
- The launcher explains what is sent when you share a setup, send usage data
  or report a crash, and where it goes. Usage recording starts when you say
  yes. Long sheets scroll while their buttons stay in view.
- The Favorites caption is easier to read. Setup and Settings explain when a
  server checks your CD key.
- The config check preview hides passwords. **Fix All** leaves your custom
  variables alone, and saving a private config keeps its password lines.
- Setup and Launch use the same game-file check, so an unfinished Steam
  download will not be offered as a ready install.
- Setup finds a Steam copy of the game whatever its folder is called, in
  any Steam library.
- Switching between CoD2x and Original can reuse the saved hardware settings
  without an unnecessary setup prompt. A script fix lets Burgundy load with
  server logging on after a map change.

### For hosts

- A LAN-only dedicated server (`dedicated 1`) stays off public services. A
  listed server (`dedicated 2`) still sends its heartbeat.
- While a player is still connecting, a second connection attempt from the
  same internet address receives a refusal and can try again shortly.
  Connections downloading game files are exempt.
- Reserved slots stay empty when you set `sv_privateClients` without setting
  `sv_privatePassword`.
- The `printentities` command requires cheats to be enabled.

### For releases

- The Mac release build checks the contents for licensed game files and private
  data before signing and checks the release archives again.
- The programs no longer carry the folder names of the Mac they were built on.

## [0.4.3] - 2026-11-22

A second place to get updates.

### Changed

- **Updates no longer depend on one host.** The launcher asks GitHub which
  release is newest, as before. When GitHub does not answer, it now asks
  cod2unbound.com, which keeps a copy of the release list, of each release's
  files and of the news shown on Home. An update is checked exactly as before
  whichever place it came from: its size, its checksum, that it is this app,
  and that it is signed by the same developer.
- Settings › Privacy lists what cod2unbound.com is asked for.

### Fixed

- An address in the release list that tries to step outside the releases
  folder is refused.

## [0.4.2] - 2026-11-22

One question, asked once.

### Added

- **Usage data, only if you say yes.** The launcher asks once whether you want
  to send usage data to CoD2 Unbound: as a step in setup, after the question
  about crash reports, or in a sheet the first time 0.4.2 opens if you were
  already set up. Neither answer is chosen for you, and nothing is sent unless
  you press **Send Usage Data**. **See What's Sent…** lists what is recorded
  and shows one example as it would leave your Mac. What is recorded is which
  screens and features you use, with your Mac's model, versions and country.
  Never your name, your CD key, server names and addresses, chat, what is in
  your configs, file paths or anything you type. Settings › Privacy has the
  switch, and **Reset Number** there starts a new install number; turning
  usage data off forgets it.
- **Order on Player Setups.** Featured First, Most Imported or Most Viewed.
  The menu is not there yet: it appears once there are figures to order by.
- Links of the form `cod2unbound://setup/…` open that setup's page in the
  launcher.

### Fixed

- Sheets use the system's own sheet background, as Apple's apps do, and the
  faint text on them is readable in Dark.

## [0.4.1] - 2026-11-21

Fixes found by going over 0.4.0 after it shipped, on Metal and in the
launcher, and one new thing: sharing your setup with other players.

### Added

- **Share your setup.** Send one of your loadouts to Player Setups from
  Configs: choose **Share with Other Players…** in the loadout's menu, or
  **Share Your Setup…** on Player Setups, type the name players know you by
  and press **Share Setup**. No account and no browser. Before anything is
  sent, the launcher leaves out your name in the game, chat lines, passwords,
  server addresses and file paths, and says how many lines that was; **See
  What's Sent…** shows the exact text. A person looks at every setup before
  it is listed, and **Stop Sharing** in the loadout's menu takes it back.
- Three settings from CoD2x 1.4.6.8 that the Mac game did not know:
  `con_printDoubleColors 0` shows killfeed names without colours,
  `r_autopriority 1` lowers the game's priority while it is in the
  background, and `com_affinity` is accepted (it does nothing on a Mac).

### Fixed

- **Thick smoke could let a wall behind it show through.** With Metal at
  high resolutions, when the game drew smoke at half size, a step that skips
  smoke already hidden by nearer smoke could go on skipping it after the
  smoke had moved, so a wall's texture showed through smoke that hides it at
  full size. This was in 0.4.0, whose notes said smoke on Metal hides
  everything the original hides; at that smoke size it did not.
- Roof and wall edges seen through thick smoke stay smooth at every smoke
  size, and the weapon in your hands is veiled by smoke as the original
  veils it. Both were listed as known differences in 0.4.0. Drawing smoke at
  quarter size takes a little longer for it.
- With Metal, the first time you visit a map, walls, players and smoke no
  longer go missing for a few frames while the game prepares them.
- With Metal and anti-aliasing on, the sun dazzles you as it does without
  anti-aliasing; before, the glare stayed off.
- With Metal, the game was told every display is 1920 × 1080 at 60 Hz. In
  borderless and full screen it now takes the picture's shape from the real
  display, so a display that is not 16:9, such as a MacBook's, should no
  longer be stretched, and the refresh rates offered are the display's own.
  This was checked on a 16:9 display only.
- With Metal, `r_gpuSync` did nothing. Turned on, it now keeps fewer finished
  frames waiting to be shown.
- With Metal, changing CoD2x's film colour settings no longer stalls the
  game while it rebuilds the effect.
- With Metal at very large sizes with anti-aliasing, the game steps down to
  less anti-aliasing when it has to, instead of stopping with an error, and
  it uses less memory.
- With Metal, the blurred screen after a grenade kills you was drawn upside
  down.
- If the game folder holds more than one profile, the game no longer asks
  you to pick one when the launcher has already chosen your loadout.
- Voice chat (original 1.3) no longer makes the game stutter the first time
  you press the talk key, and it keeps working when you switch microphones
  or unplug a headset while talking. `winvoice_mic_mute 0` now lets you hear
  your own microphone, as on Windows. Still untried with a real microphone.
- Installing an update waits until the servers you host have stopped, and
  the launcher no longer gets stuck on "Restarting…" if you cancel quitting.
- A server fix you confirmed with **Fix for This Server Only** no longer
  stops Launch when you press it more than a minute later.
- Recordings with spaces or brackets in their names play when you open
  them, and **Try Again** after a failed recording plays the recording
  instead of starting the game.
- After the launcher reconnects to a running game, a normal quit no longer
  reports that the game closed unexpectedly.
- If the game folder is on a drive that is not connected, the launcher says
  so and offers **Choose Folder…** instead of starting setup again.
- **Reset Settings** no longer replays the intro films or asks about crash
  reports again.
- Extra launch options are checked, when you save them, against everything
  the game starts with and each game version's limits, so a set that would
  stop the game from starting is caught there.
- **Connect to Address** no longer says nothing answered when a server's
  name is slow to look up, and servers that answer only part of the query
  show their real ping.
- Player setups stay available from the saved copy when the catalogue
  refuses a refresh, and a damaged saved copy no longer blocks them.
- **Quit Game** on Home stops a game that does not quit within ten seconds,
  and cancelling a quit means the next one asks again.

### Changed

- Settings › Display no longer says macOS Full Screen turns on Game Mode;
  that has not been confirmed. What's New no longer says Metal is coming.
  Config Studio says the `cinematic` commands play films, as they do.

## [0.4.0] - 2026-11-20

The game draws with Metal. Until now it drew through OpenGL, which macOS
still carries but no longer develops. OpenGL stays in the app as a choice,
in case something looks wrong.

### Added

- **The game draws with Metal.** Both game versions, CoD2x and the original
  1.3, now draw through Metal, the graphics system macOS uses today. The app
  carries each game twice, once for each, and Settings › Display has a
  Graphics row to choose: Metal, or OpenGL if something looks wrong. Metal is
  the choice a new setup starts with, and an existing setup moves to it.
  Both of the game's renderers work on it: DirectX 9, and DirectX 7 for the
  players who prefer its plainer picture.
- **Render scale**, in Settings › Display. With Metal, the game can draw the
  3D picture with fewer pixels and scale it up to fit: Full, 85%, 75%, 67% or
  50%. The HUD, text and menus are still drawn at the display's full size. It
  is meant for 4K and 5K displays. OpenGL always draws at full size.
- About says which of the two the next game draws with, and credits mtld3d,
  the library the Metal engines draw through. Its licence and the licences
  of what it is built from are in Acknowledgements and inside the app.
- The local match record now also notes whether the game's window was on
  screen and had the keyboard, and how much memory the game held at the start,
  at the end and at its highest, so a freeze or a match whose frames were
  never shown can be explained afterwards. Like the rest of the record it
  stays on this Mac.

### Changed

- **Smoke costs less to draw.** With Metal, thick smoke is drawn into a
  layer of its own, at full, half or quarter size as the moment needs, and
  laid over the scene. Several smoke grenades on top of each other no longer
  bring the game down with them. Smoke is as thick as it was: nothing can be
  seen through it that could not be seen before. `r_fxLayer 0` draws it the
  old way.
- The first time a map is visited, Metal compiles the game's shaders for it.
  That takes a fraction of a second and happens while the map loads; the
  result is kept, so later starts skip it.
- The engine's source builds for Windows and Linux again, and the repository
  has their build files. There is no Windows or Linux app yet.

### Fixed

- Started from Finder, the game and a hosted server could open only 256
  files at once, a limit a large mod folder can reach. They now ask for 1024.
- The game's Select Profile list showed a folder the launcher keeps for itself
  beside your loadouts, and because of it the game could ask which profile to
  use at every start even when there was only one. That folder is no longer
  listed.

### Know before you install

- If the picture looks wrong with Metal, choose OpenGL in Settings › Display
  and please report what you saw.
- Two small differences from OpenGL are known, both inside thick smoke: at
  the quarter-size layer the edge of a building behind the smoke can lose its
  smoothing, and the weapon in your hands can be a shade clearer than it
  would be. [What was tested and what was not](docs/macos-port/release-0.4.0-verification.md)
  has the rest.

## [0.3.7] - 2026-11-20

A launcher release. Every screen was gone over against one set of design
rules, so the same thing looks and reads the same wherever it appears.
Nothing in the game changed, and nothing new was added.

### Changed

- **One look for the same thing everywhere.** Page titles are in the same
  plain type on every page; the stencil lettering is kept for the app's name,
  a map or player name over a picture, and large numbers. Labels above groups
  and at the top of columns are in ordinary sentence case, not capitals.
  Player counts, pings and other small numbers are easier to read.
- **Gold means the main thing to do.** A view has one gold button. The
  selected half of a two-way or three-way switch is now neutral, so it no
  longer competes with it.
- **Buttons are worded and sized the same way.** Title case throughout
  ("Take Theirs", "Edit as Text", "Not Now"), one size in bars, cards and
  sheets and a smaller one inside rows, and one main button per card with the
  others beside it instead of a stack.
- **Asking for a name looks the same every time.** Renaming a loadout, making
  a new one and the password in Connect to Address use one field across the
  sheet, as renaming a recording already did.
- **Configs.** A loadout's page has a plain title, with whether it is in use
  stated on every tab. In Expert, a yes/no setting is a switch on its own and
  numbers have one kind of field. Binds, Check-up, History and the import
  review were rebuilt on the same rows, banners and buttons as the rest of
  the app. In Check a Config the line being flagged is always shown whole.
- **Hosting.** A server's settings are rows with the help under each one at
  full width; before, the help was squeezed into a narrow column.
- **Setup.** The heading stays at one height from step to step, and progress
  is shown once.
- **Home and Library.** Last match shows ping and connection as rows. Demos
  has column headings. The note that match summaries are kept on this Mac is
  no longer green, which is for good news.
- **Sidebar.** The shortcut hints beside Home, Servers, Library, Configs and
  Settings are gone; the shortcuts still work and are listed in the View menu
  and in Keyboard Shortcuts.
- **Coloured server and player names** use colours that stay readable in both
  the light and the dark appearance.

### Fixed

- In Check-up, a dial's status ("Could be better") no longer runs into its
  title, and the last line of the page is no longer cut off.
- In the import review, long explanations are no longer cut through the
  middle.
- In the server details panel, the button that fixes a setting for one server
  was cut short in a narrow panel.
- On Discover in the light appearance, the arrows on the featured banner
  could not be seen.

## [0.3.6] - 2026-11-18

### Changed

- **CoD2 Silicon is now CoD2 Unbound.** The project is heading for Windows,
  Linux and the browser, and "Silicon" only ever meant the Mac. The app has
  its new name everywhere, a new icon (a gold star with a 2 cut out of it, on
  an olive plate) and the same mark and lettering inside the launcher.
  Nothing in the game changed.
- **Your settings come along.** The first time CoD2 Unbound opens, the folder
  the app keeps its files in, `~/Library/Application Support/CoD2 Silicon`,
  is renamed to `CoD2 Unbound` in one step: settings, loadouts, configs,
  match summaries, hosted servers and the shader files built from your game.
  Your game data and your CD key are not touched.
- **The download is a disk image.** `CoD2-Unbound-0.3.6-macos-arm64.dmg`:
  open it and drag the app to Applications. It is signed and notarized like
  the app. The ZIP is still attached to every release, because the app's own
  Install Update downloads that.
- The dedicated server's helper script is `scripts/server/cod2-unbound-server`,
  and its launchd jobs are `com.cod2unbound.server` and
  `com.cod2unbound.daemon`. A service installed under the old names keeps
  running until you remove it with the old script.

### Fixed

- On Home, the chips under the buttons no longer slide up over Launch and
  Find a Server in a small window. It happened when the chips needed a
  second row, for example with the note that the display can't show a
  loadout's resolution. Home now scrolls a little instead.

### Know before you install

- **Update by hand, once.** 0.3.5 and earlier look for updates under the old
  name. They tell you 0.3.6 exists and open its release page instead of
  installing it. Download the disk image, drag CoD2 Unbound to Applications,
  and delete CoD2 Silicon. Later updates install from inside the app again.
- **macOS treats it as a new app.** It asks again for the microphone the
  first time you use voice chat, and for notifications. Server passwords you
  chose to remember are stored in your keychain under the old app, so each
  is asked for once more.

## [0.3.5] - 2026-11-18

### Added

- **Setup can download your copy from Steam.** If you own Call of Duty 2 on
  Steam and have it installed nowhere, the Game data step has a new button,
  **Download from Steam…**. You pick a language and a place (about 3.7 GB),
  scan a QR code with the Steam app on your phone, and the game's files come
  straight from Steam to your Mac. No Steam name or password is typed
  anywhere. The download is done by
  [DepotDownloader](https://github.com/SteamRE/DepotDownloader), a free and
  open-source tool that is not part of this app: setup fetches version 3.4.0
  from the tool's own release page, checks it against a known checksum
  before running it, and removes it afterwards together with the sign-in it
  stored, whether the download finished, stopped or was cancelled. A download
  that stops keeps its files, and the next try checks them and fetches only
  what is missing. If the launcher is closed before the download is done, the
  Game data step remembers it the next time and offers **Finish the
  Download…** with the same folder and language; you scan a new code, because
  the sign-in is never kept. Steam only lets an account download games it
  owns.
- **Setup asks about crash reports.** A new step, "Send crash reports?",
  comes before the Ready summary, with what a report holds, what it never
  holds and where it goes. Neither answer is preselected. People who set the
  app up before this version are asked the same question once, in a sheet,
  the next time the launcher opens; anyone who already turned the switch on
  in Settings → Privacy is not asked. Either answer can be changed there at
  any time.

### Changed

- Setup's two skip buttons read the same, **Skip for Now**.
- Folder paths in Setup are shown in the same colour as the other row titles,
  and a folder in your home is always shortened to `~/…`.

## [0.3.4] - 2026-11-18

### Added

- **Crash reports can go to this project, if you turn them on.** Settings →
  Privacy has a new switch, "Send crash reports to CoD2 Silicon". It is off
  until you turn it on. With it on, when the game crashes or stops
  responding the launcher sends the report the game wrote, once, to the
  project's own report service (Sentry, hosted in the EU). A report holds
  what failed, the app's version, your macOS version, your Mac's model and
  the game's report with your Mac's user name replaced by `~` and every
  command line removed. No account or name goes with it, the service is
  told not to record the address it came from, and a report that seems to
  hold a CD key stays on your Mac. **See What's Sent…** beside the switch
  shows the fields with your Mac's values. Earlier versions were built
  without a report service, so they never offered the switch.

## [0.3.3] - 2026-11-17

### Changed

- **The project lives at github.com/cod2unbound.** The app's repository is
  now `cod2unbound/cod2-unbound` and the config catalogue is
  `cod2unbound/cod2-configs`; both moved from a personal account. The app's
  update check, What's New, links and the catalogue use the new addresses.
  The app keeps its name, CoD2 Silicon, until 0.4.
- **Updating from 0.3.2 or earlier is by hand, once.** Those versions only
  install updates served from the old address, so they show that 0.3.3
  exists and open its release page. Download the ZIP and replace the app.
  From 0.3.3 on, Install Update works again, also across the repository's
  earlier addresses.

## [0.3.2] - 2026-11-17

### Fixed

- **The in-game console is readable on a 4K, 5K or 6K screen.** The console
  was drawn 16 pixels to a row whatever the resolution, so above 1080 lines
  its text shrank to a few millimetres. It is now enlarged above 1080 lines
  and takes the same share of the screen at every resolution. At 1080 lines
  and below nothing changes.

### Changed

- The launcher no longer leads with frame rate. Home's chip and the sidebar
  show the loadout for your next game, Last match and Library › Matches show
  ping and connection, player setups show sensitivity and resolution, and
  Check-up's Movement dial says how steady the match ran in words. The frame
  rate cap is still a setting: it is an ordinary row under Performance, which
  now sits after Graphics, and server rules still check it.

## [0.3.1] - 2026-11-16

### Added

- **Friends on Windows and Linux can join your CoD2x server.** The CoD2x game
  and server now run as CoD2x's latest stable release, 1.4.6.8, where 0.3.0
  ran as CoD2x's unreleased source and turned players on the release away.
  There is nothing to set. Three things only CoD2x's unreleased source has
  (coloured text codes, x-ray outlines with health and head labels, killfeed
  icons) are off until a CoD2x release carries them. That includes x-ray in
  demos, which 0.3.0 showed around every player. A 0.3.1 player cannot join
  a CoD2x server still hosted from 0.3.0; that host needs to update.
- The Hosting page says when this Mac is on Wi-Fi, where AirDrop and Handoff
  can make players freeze for a moment, and the server guide explains what to
  do about it.
- Each start of a hosted server writes its own log, with both passwords kept
  out of it. Report a Problem can copy the last one for you to paste.

### Changed

- **Configs opens on Discover, and looks the same on every page.** The column
  with Discover and your loadouts now stays in place on Player Setups, Saved,
  Check a Config and a player's page, with Discover at the top. The toolbar
  no longer swaps its buttons from page to page: search sits in the same
  corner throughout.
- **Player Setups is a front page.** A banner pages through the featured
  setups, then one row for each style (Classic era, CoD2x era, Modern, High
  frame rate) with See All, the teams that have more than one setup, and
  two cards for adding a config of your own and checking one. Each setup
  shows a map's loading screen from your own copy of the game.
- **Hosting shows a picture of each map.** The maps in a server's rotation are
  tiles with their loading screen and their place in the order, and Add Map
  opens a grid of the maps not in the rotation yet, with pictures, so a map
  is not picked by name alone.

### Fixed

- Hosting picks ports the game's own local-server list looks at (28960 to
  28963 for the original 1.3, 28960 to 28991 for CoD2x). Before, a busy port
  could move a server to one where friends' games never looked. On any other
  port the page now says friends connect by address.
- A server's reply to the server list now ends with the PunkBuster field, as
  every original server's does. It says 0: there is no PunkBuster for this
  port.
- Chat flood protection is off on a server you host from inside the game, as
  in the original. A wrong field was being read, so it was on.
- On a dedicated server, a script wait of exactly half a tick rounds up, as on
  original dedicated servers.
- Options > Sound > Sound Provider lists only the provider that exists. The
  three EAX choices could be picked and jumped back after Apply.
- Export for Another Machine no longer says a Linux server stays unlisted
  with "dedicated 1". The original Linux server lists itself whatever it is
  told; the exported read-me now says so and how to prevent it.
- The PunkBuster settings are shown as unavailable in the original 1.3 game
  too, not only in CoD2x.
- Settings names the CoD2x version the built-in game runs as (1.4.6.8).
- Menu panel borders that fall exactly on a pixel row are drawn on the row
  Windows draws them on. At resolutions such as 1080p and 4K a panel's top
  border lost a row and its bottom border gained one (with anti-aliasing,
  half a row each).
- In the Direct3D 7 renderer (`r_rendererPreference dx7`), fog is worked out
  at each corner of a surface and blended across it, as Windows does. On large
  surfaces the amount of fog was off: Harbor's water was too dark near you
  and too pale in the distance.
- Library's Demos and Screenshots each come back at the place you had
  scrolled to. On some displays switching between them went back to the top.

### For contributors

- The launcher's capture script reports every failing phase in one run and
  can capture one page's screens (`COD2_LAUNCHER_SNAPSHOT_GROUP`).
- Every test script that starts a CoD2x engine points CoD2x's services at a
  local stand-in, and `tools/check_cod2x_standin.py` keeps it so.
- `tests/packaging/release_smoke.py` starts all four engines of a packaged
  app.
- The CoD2x build of the connectionless-packet fuzz target links again.
- A new fuzz target, `client`, runs connect requests and connected players'
  messages through the server's real code.

## [0.3.0] - 2026-11-14

The port was audited against the original Windows 1.3 game, and its picture
was compared with it on every stock map in replayed demos. The differences
that remain are listed in the verification record. The original shaders are
built from your own game files.
[What was tested and what was not](docs/macos-port/release-0.3.0-verification.md).

### Fixed

- Recoil, spread, tracers, item drops and randomized sound/effects now use the
  original Windows random stream. CoD2x keeps its separate shotgun and server
  challenge stream, and renderer clouds and water retain their own stream.
- Dropped weapons now tumble along the same axes as Windows for each random draw.
- Bullet and rocket spread now preserve the original degree conversion and
  trigonometric rounding.
- Dense effects now share the original fixed block arena and its allocation
  limits, including delayed effects and reuse across effect types.
- CoD2x recognizes stock pack names with Windows filename case and separator rules.
- CoD2x finds required and latest zPAM packs even after large lists of ignored packs.
- Demo playback uses upstream's base movie directory without an extra home override.
- CoD2x preserves the upstream 8192-character info-string boundary without
  overflowing callers' buffers.
- Fresh CoD2x profiles now remember shadows, soft smoke, effect sorting,
  dynamic-light limits and model depth-prepass choices after restarting.
- Team text colors now use Windows nearest-even byte conversion.
- Sound pitch, playback positions and durations now preserve Windows arithmetic
  and rounding, including the distinct order used when starting a sound.
- Shellshock duration, logo timing and fog colors retain Windows precision
  when converting parsed decimal values.
- CoD2x spectator labels no longer leave later HUD drawing clipped when a
  crowded frame runs out of render commands.

- CoD2x now honors competitive settings requested by stock 1.3 servers, including
  frame-rate and network limits, shadows, and the restriction on `wait`. Turning
  the rules off restores the same setting limits as upstream.
- CoD2x's nine film-color controls now adjust the 3D scene, including separate
  sky saturation, while leaving the HUD and the default picture unchanged.
- Older servers retain their literal text and player names; CoD2x's extended
  formatting is enabled only where upstream enables it.
- Radar firing flashes keep their captured position when the radar moves or
  zooms. Radar calibration starts at the correct origin and handles each mouse
  update. Long vMix overlay names no longer lose characters prematurely.
- CoD2x update notices explain how to update this native app and open its release
  page. They no longer prevent joining servers that still accept this version.
- Explicit `writeconfig` works with automatic saving disabled. Passwordless
  connect links preserve the existing password, and engine archive setup no
  longer deletes CoD2x files from the game-data folder.
- Mod WebSockets deliver messages received with the connection reply and accept
  long upgrade requests. Server shutdown cancels pending mod HTTP work without
  waiting for a stalled DNS resolver.
- CoD2x diagnostic reports preserve complete log lines and legacy text, distinguish
  long messages, retry failed delivery and send the oldest queued reports first.
- Original 1.3 no longer starts CoD2x's freeze watcher or handles CoD2x links.
  Native CoD2x keeps PunkBuster off and explains that its provider is unavailable.

- CoD2x now announces revision 7 and implements its extra player information,
  spectator and demo x-ray, occluded outlines and glow, health fills, head names
  and weapon icons, with the upstream controls. Revision checks accept this
  client on both current revision-7 and released revision-6 servers. The native
  client has joined our servers at both revisions; revision-7 spectator health
  and recorded-demo playback have been captured.
- Automatic demo recording follows name changes, playback and disconnects at
  the right time. Upload markers, retry and quit behavior, filenames and the
  displayed transfer speed now follow upstream. vMix keeps long camera/API
  names and cancels pending requests when disconnecting.
- CoD2x stance transitions retain their state and use the correct changing
  blend duration. Movement on older servers and third-person camera arithmetic
  follow upstream; competitive requests apply at the correct lifecycle points.
- Asian console text wraps at the same boundary as upstream. Chat uses its
  intended fading background, and hidden-IP text uses the upstream length limit.
- CoD2x file selection handles quoted required files and active-profile configs.
  Original 1.3 ignores shared CoD2x menu archives without deleting them.
- Mod HTTP and WebSocket receive limits, response parsing and shutdown callbacks
  follow upstream more closely. zPAM manifests and download history retain long
  lists, and downloads enforce the expected status, length and transfer format.
- CoD2x reports retain console text, apply the upstream retry and retention rules,
  and limit freeze reports to three per run. Loading refreshes the freeze
  heartbeat, and fatal reporting uses a real three-second wait deadline.
- Decals no longer show through surfaces a few units in front of them. Grime,
  marks and posters were pushed forward in depth twice as far as on Windows;
  on Railyard the dirt on the brick wall drew over the factory windows.
- A script that hits a runtime error no longer leaves its failed values on the
  script stack. A loop of such errors used to grow the stack until the server
  stopped; it now recovers as Windows does.
- The CoD2x console types 8 and 2 from the keypad instead of walking the
  command history, the mouse-rate meter counts a late update as upstream does,
  and a CoD2x window saved on a display that is no longer connected opens on
  the main display.

### Known CoD2x limitations

- Revision-7 spectator/demo, automatic recording/upload, film controls and
  Original isolation have running-game evidence. Main-menu/update-button
  readbacks remain black and need physical inspection; this is not a claim
  that the on-screen menu is black. Original baseline and film-control replays
  are unchanged across all five views. The
  [compatibility matrix](docs/macos-port/cod2x-compat.md) records exact proof
  and remaining platform/service limits.
- The experimental native Metal renderer lacks the CoD2x film and x-ray passes;
  the shipped OpenGL renderer implements them. The CoD2x filesystem still caps
  directory lists at 1024 archives before filtering. Input, focus and audio
  hardware checks remain with their platform owners. PunkBuster protection is
  unavailable in both engines.

### Added

- **Servers → Hosting** runs your own server on this Mac, with CoD2x or the
  original 1.3: name, who can join, players, passwords, game type and maps,
  then Start Server. The page shows who is playing, the address to share, an
  invite link and the server's log, with Next Map, Kick and Join; a full server
  lists the players that fit and opens the rest with All Players. A CoD2x
  server hosted here takes CoD2 Silicon players only for now: it follows
  CoD2x's current source (1.4.7.1-test.1), and the released CoD2x 1.4.6.8
  for Windows is turned away until CoD2x's next release. Competitive
  rules use zPAM, downloaded on request from the zPAM project's releases and
  checked against the checksum they publish; it is not bundled. Export for
  Another Machine writes `server.cfg` and start commands for Linux and Windows,
  without passwords unless you include them. Each server keeps its files in its
  own folder; the game folder is only read.
- Configs opens on a home page with your loadouts and **player setups** from a
  public catalogue of configs published on the open web. Each setup says where
  it was published and by whom, shows what it would change, and is reviewed
  line by line before anything is imported. Names, chat lines, passwords,
  server settings and timed macros are left out of the catalogue.
- **Check a Config** reads a config without adding it and marks, line by line,
  settings that don't exist or belong to the other game version, values the
  game refuses, settings that only change with cheats on, repeats, stored
  passwords, and lines a set of server rules such as zPAM's would change. Each
  has a fix; the file you checked is never written.
- Each loadout has its own resolution and vertical sync. The launcher no longer
  sets them on every launch; it sets only the display mode it needs to manage
  the window.
- What's New on Home is filled from the project's GitHub releases and a news
  file, fetched with the update check. The card shows what fits; See All opens
  every line in full. Home fits its window at every size: at a narrow window
  What's New is a button beside the frame cap.
- Private logs for each game session, available from Settings → Advanced → Logs
  and failed-start or crash details. The last ten sessions stay on this Mac within
  a 20 MiB total limit, with passwords and CD keys filtered before writing.
- Check-up reports freezes longer than 0.1 s, their longest duration and recorded
  match times. Older match summaries still show the longest frozen frame.

- Play with CoD2x or with the original 1.3. **Settings → General → Game
  version** chooses which game starts; CoD2x is the default. Launching on a
  server that runs the other version starts that version for the match, after
  asking (“Don’t ask again” always uses the server’s version), and goes back
  to your choice afterwards. Config Studio, Check-up and the ready check follow
  the version you play, and the few settings one version cannot hold are kept
  for the other.
- Additional CoD2x compatibility features. As a player: demo
  upload, CoD2x's text colours and killfeed icons, hidden server addresses on
  streamed matches, the 32-port LAN search, zPAM downloads from CoD2x's site,
  the update notice, and vMix control for broadcasts. As a host: your server
  is a real CoD2x server, with its bans and hardware IDs, wallbang settings,
  zPAM selection and updates, the match service, and web requests and
  WebSocket connections for mods. Certificates are checked on every request,
  which CoD2x itself does not do. Upstream executable updates are announced;
  their Windows/Linux binaries are not installed by this native engine.
- CoD2x's update check, done the way CoD2x does it. With CoD2x on, the game
  asks the CoD2x project's update server for the current CoD2x version each
  time the main menu opens, and shows the game's Auto-Update notice. As in
  CoD2x on Windows, the request carries your CoD2x version, an MD5 hash of
  your CD key, an install ID, your CoD2x hardware IDs and a short description
  of your Mac. It goes over HTTPS, and over plain UDP when that fails. If
  CoD2x marks an update as required, the notice directs you to this app’s
  releases; servers still enforce their own version requirements. The original
  1.3 sends none of this.
  [What the app sends](README.md#what-the-app-sends) lists everything.
- CoD2x's own menus and icons. **Settings → Game Data → CoD2x menus and
  icons** downloads
  the official CoD2x 1.4.6.8 release from the CoD2x project's GitHub page,
  checks it, and keeps only those files on this Mac; or copies them from a
  Windows game folder that has CoD2x installed. The launcher manages them for
  CoD2x games; Original 1.3 ignores matching archives in a shared game folder.
  Your game folder is never changed by engine archive setup.
- Install updates from the launcher. When a newer release is found, **Install
  and Relaunch** downloads it, checks it against the release's checksum and
  signature, replaces the app and restarts it. Nothing installs without that
  click, and Cancel stops it until the new app takes the old one's place.
- A Settings window with seven panes: General, Display, Game Data, Privacy,
  Updates, Advanced and About. It can hide the launcher while you play, follow
  or override the system's appearance, check for updates once a day while the
  launcher is open (on unless you turn it off), name the display and the
  resolutions the game can use, rebuild your shaders, replace your CD key,
  delete match summaries, reset launcher settings, copy the last game log,
  list everything the app contacts, and show every bundled component's
  licence in full. **Report a Problem** opens a prefilled GitHub issue in your
  browser; the app sends nothing itself.
- Crash reports you can choose to send. Two switches in **Settings →
  Privacy**, both off unless you turn them on: one sends CoD2x's reports for
  faults in CoD2x's own code to the CoD2x project, as CoD2x itself does; the
  other, in builds that have a report address, sends everything else to this
  project, with your home folder's name left out and never your CD key.
- Voice chat sends your microphone when you play the original 1.3. Hold the
  voice chat key on a server with voice on and macOS asks once for microphone
  access; the microphone is open
  only while you are sending and for two seconds after, so the system's
  microphone indicator shows exactly when the game listens. The original
  games kept the microphone open the whole time. Tested with a recording in
  place of a microphone between two clients, not yet with a real one.

### Changed

- The Original 1.3 engine reports its platform as `macOS-arm64` in the
  `version` text that servers and status queries see, instead of the Intel
  Mac release's `MacOSXS-i386`.
- Shadow-cookie clears preserve scene depth near the bottom-left corner.
  Character shadows also remain visible when soft smoke edges are enabled.
- Glow samples the correct sky direction on widescreen displays; glow and menu
  blur align to pixel centers and cover the right edge.
- Heat distortion samples the correct scene pixels.
- Smoke fades where it meets walls, ground and characters when Soften Smoke
  Edges is enabled.
- Crowded custom menus retain the original drawing limit instead of dropping
  elements early.
- The renderer logging option writes its requested graphics-call trace.
- Changing specular power preserves the original lighting response instead of
  making world surfaces excessively shiny.
- Colored impact marks preserve red and blue; cylinder effects retain their tint
  and transparency.
- Impact marks use the original clipping arithmetic at surface edges.
- Sun glare fades with the visible area of the sun, using GPU occlusion queries.
- Sun glare stays visible after loading or changing maps.
- DirectX 7 water keeps its blue-gray color instead of turning purple or yellow
  with the viewing angle.
- Water wave patterns follow the original renderer's random sequence.
- Snow cloud positions follow the original renderer and remain consistent
  across repeated demos and both game versions.
- Unsupported 3× antialiasing falls back to 2×, as in the original game.
- Custom models accept Windows path separators.
- Menus with a blurred game background avoid an unnecessary full-screen
  copy when anti-aliasing is enabled.
- Local match summaries retain slow-frame timings and renderer activity to
  help diagnose freezes during play.
- Graphics resolutions are listed once, in ascending order, up to the selected
  display’s native pixel size. An old oversized setting falls back to a size
  the display supports; a 5K panel is no longer offered a scaled 6K backing.
- Turning Shadows on draws soft character shadows in both game versions,
  as in Windows 1.3. Sunlit walls and ground keep their lighting. In the original
  multiplayer game, your own body casts a shadow in third person, not in
  the normal first-person view.
- Resolution choices follow the selected display’s native pixels, including notebook
  sizes, in ascending order without duplicates. Unsupported saved sizes move down
  to a fitting size and Settings explains the change. New installs start at native
  size through 4K or half the panel’s dimensions above it. Display explains the cost
  of larger sizes, anti-aliasing and fullscreen modes.
- Home’s recent-server rows keep the map, game mode and version readable, including
  at the minimum window size. About indicates when its credits and footer continue
  below the window.

- Setup has six steps: welcome, game data, CD key, shaders, your name and
  display, and a summary. A wrong folder says which archives are missing, the
  CD key is checked as you type and can be skipped, a stored key is never asked
  for again, and running setup again from Settings can be cancelled at any step
  without losing your place in the launcher; only confirmed choices are kept.
- The sidebar's player card edits your in-game name in place, showing its
  colours, and saves it as you type. Jump to… (⌘K) finds servers, loadouts,
  settings and menu actions. The menu bar has Server and Loadout menus, and the
  Dock menu lists recent servers.
- A `cod2x://` or `cod2://` link opens Connect to Address with the address filled
  in, preserving a supplied password in memory, instead of starting the game. Opening a demo plays it; opening a config
  shows the import review.
- While you play, the launcher keeps its Dock icon and hides its window when
  **Settings → General → Hide CoD2 Silicon while the game is running** is on.
  Quitting it with the game open asks whether to quit the game too.
- Launcher settings save automatically. Invalid advanced options stay editable
  with an explanation, while your last valid options remain in use. Extra
  launch options are kept as you typed them and accept lines copied from a
  shortcut or the console, such as `+set com_hunkMegs 512`.
- The server browser shows how old its results are, explains empty lists, and
  offers search (⌘F), reversible sorting and server context menus. All,
  Favorites and Recent switch between every server, your starred ones and the
  ones you played; Filters (game version, mode, ping, empty, full, locked) are
  kept between launches. Refresh shows how many servers have answered and can
  be stopped, keeping what arrived; when the master servers don’t answer, the
  last list stays with its time. **Connect to Address…** (⌘L) replaces the
  direct-connect bar: it takes an address, a host name or a `cod2x://` link,
  asks that server and shows what answered. A locked server asks for its
  password, which can be remembered in your keychain on this Mac. The ready
  check offers another loadout that already suits the server. Copy Join Link
  copies a `cod2x://` link CoD2x on Windows also opens.
- Library has three tabs. Matches lists how each recent match ran (typical
  frame rate, ping and the connection in a word) from the summaries kept on
  this Mac, with Check-up one click away. Demos and Screenshots list the newest
  first and refresh when you come back to the launcher. Recordings play, can be
  renamed, copied or moved to the Trash (with Undo); screenshots open with a
  double-click and offer Quick Look, Copy Image and Share.
- Home shows the server you last played with Launch to rejoin it, the three
  servers you joined most recently, how your last match ran, this release's
  notes, and the loadout and frame cap your next game uses, with a menu to
  switch. Game data not found, a missing CD key or approximate shaders each get
  a chip that goes straight to the fix. While the game runs, Home offers
  Return to Game and Quit Game; when an update is ready it offers What's New
  and Install Update.
- Config Studio can create, duplicate, rename and export loadouts, or move an
  unused loadout to the Trash with Undo. The Loadout menu and row menus use
  the same actions. Check-up opens a selected match from Home or Library and
  explains frame rate and connection quality in words, with figures behind
  Show Details. Configs stays read-only while the game runs.
- With CoD2x on, voice chat is off, as in CoD2x. It works with the original
  1.3.
- With CoD2x on, the game no longer writes its recommended graphics settings
  into a new profile, as in CoD2x. The launcher supplies the first-run
  picture, the 250 fps cap and raw mouse input unless your loadout sets them.
- A new profile starts with glow, heat distortion, soft smoke and shadows on
  in both engines, as the game recommends for its best graphics cards. The
  game's own table does not know Apple graphics and used to turn them off.
  Existing profiles keep their settings.
- Crash reports from a CoD2x game are named `cod2x_crash.<date>_<time>.<pid>.log`
  and follow CoD2x's form; the original 1.3 keeps `cod2_crash_<pid>.txt`.
  Nothing is sent unless you turn a report switch on in Settings.
- The game's videos play. The `cinematic` console command and the intro
  (publisher and studio logos, then the game's intro film) were switched off
  because they showed a black screen. Started without the launcher, the game
  plays the intro once on its first run, as on Windows; any key skips each
  part. The launcher does the same for a new player: the first launch to the
  game menu plays the films, and later launches, server links and demos go
  straight in. Players who have launched before are not shown them again.
- A dedicated server build keeps its settings in `config_mp_server.cfg` and
  its log in `console_mp_server.log`, like the original Linux server, and no
  longer needs a player profile to load a map.
- Bushes, grass and trees have the right colour. The colours baked into
  static models had red and blue swapped on the default render path, so
  foliage came out slightly blue-green where the original is yellow-green.
- Tinted map surfaces have the right colour. The colours a map paints onto
  its walls and ground had red and blue swapped, so warm tints came out
  cool: the sandy foot of the walls on Toujane was blue-grey. Maps that only
  use grey shading there, such as Carentan and Burgundy, look the same.
- The HUD and menus line up with Windows 1.3. Everything 2D sat half a pixel
  right of and below where Windows draws it, and text was drawn twice a
  quarter pixel apart, which made it bolder and blurred its shadow. In a
  replayed demo the ammo counter, grenade icons, compass and match timer now
  match the Windows game pixel for pixel. The 3D view is unchanged.
- Text and script HUD elements (timers, scores, objective text) that fall
  exactly between two pixels go to the same pixel as on Windows 1.3. Mac 1.3
  put them one pixel lower or further right. At 1920x1080 this moved the
  match timer and some lines of menu and hint text up one pixel.
- The Direct3D 7 renderer (`r_rendererPreference dx7`) draws correctly. With
  the game's shaders installed the world came out pink and teal, because its
  lightmaps were built for the shader path; trees and bushes also had red and
  blue swapped. Replayed demos now match the Windows game on that path about
  as closely as the default renderer does.
- Automatic texture detail follows Windows 1.3's memory tiers. On the Direct3D
  7 path this means full-resolution textures, where Mac 1.3 halved them. The
  default renderer already used full resolution on Apple silicon and looks
  the same.
- The original shaders no longer need a Mac copy of the game. Setup builds
  them in a few seconds from the shader sources in your own game files, the
  way the Windows game does when it starts. They follow Windows: flags and
  other animated surfaces move as they do there, where the Mac 1.3 shaders
  used an approximation. An existing shader cache is rebuilt once on the next
  launch. A Mac copy still works as a fallback.
- The CoD2x machine ID (`cl_hwid2`) is now computed the way CoD2x computes it:
  the same list of hardware details, hashed the same way. Only the hash is
  sent. This changes the ID once for existing Mac players, so a CoD2x server
  sees them as a new machine one time.
- Anti-aliasing works. Edges are smoothed at the `r_aaSamples` setting, 2x
  by default as on Windows; before, the setting did nothing and wires and
  rooflines were jagged. `r_aaSamples 1` turns it off and looks exactly as
  before. It cost no measurable frame rate in testing.
- Release packaging can sign with a real identity (`COD2_SIGN_IDENTITY`), which
  adds the hardened runtime and a secure timestamp, and can notarize and staple
  the app (`COD2_NOTARY_PROFILE`, a `notarytool` keychain profile). Without
  them, packages stay ad hoc signed as before.
- Anisotropic filtering works, as on Windows 1.3: samplers that ask for it get
  `r_anisotropy` (default 8). Mac 1.3 passed the setting's raw bits as a float,
  so it never took effect. Default settings look the same; with
  `r_textureMode anisotropic`, distant ground textures are sharper.
- Distant and angled textures are filtered as on Windows 1.3. Mac 1.3 mixed up
  two OpenGL filter modes, so the default bilinear setting picked the nearest
  texel on minified textures. Walls and grass in the distance looked grainy,
  shimmered as you moved, and grass looked slightly blue-green. Replayed demos
  now match the Windows game much more closely.
- Require macOS 26 or later on Apple silicon for new builds, with Xcode 26+
  and the macOS 26+ SDK for source builds. Align the launcher, engine, bundled
  SDL libraries, icons, bundle metadata and verification with that minimum.
- Build and audit the complete release package on macOS 26 for pull requests,
  including launcher core and isolated first-run checks before release tagging.
- Commit IDs from 0.2.1 onward changed on 2026-11-11, when a personal email
  address was removed from the commit history. The files in every commit are
  the same, and the `v0.2.1` tag moved to the matching commit. An existing
  clone needs a fresh clone or a hard reset to `origin/main`.

### Fixed

- Remove the spurious fall-damage camera kick and restore Windows 1.3 landing
  slowdown and view dips, small-step footsteps, acceleration rounding, aiming
  sway and stance-transition timing.
  Moving objects, collision contacts and explosion damage also follow the
  original arithmetic at threshold boundaries.
- Attach weapon effects to the gun and restore the original cylinder-smoke
  random draw order, tracer lifetime, equal-distance effect ordering and HUD
  layer ordering. Turret prompts show the matching weapon icon, telefrags use
  the generic death icon, and locally hosted item pickups retain their sounds.
- Match Windows screen scaling, HUD rounding, script waits, slow-motion timing
  and color conversion. Control rebinding keeps the pulsing key name; visible
  menus receive hover updates, loading images retry correctly, and deleting a
  favorite no longer uses a selection made stale by a server-list refresh.
- Original 1.3’s startup banner correctly identifies macOS on Apple silicon.
- Brief movement-key presses queued during a slow frame retain their held
  duration, as in Windows 1.3.
- The physical console key works across keyboard layouts, and the original
  extended Latin key bindings are available.
- Console and chat support Ctrl+V paste, Ctrl+C clear and Ctrl+H backspace.
  Typed and pasted text is converted to the game's language encoding so
  accented letters and punctuation no longer turn into unrelated characters.
- Scrolling outside a focused menu list moves focus to the next or previous
  control, as in Windows 1.3.
- Keypad navigation now works in menu lists, edit fields, focus movement and
  console history, matching the original keyboard alternatives.
- Mono output and the 11 kHz and 22 kHz sound settings now use the original
  channel routing, mixing rate and downsampling behavior. Positional sound
  uses the original gain steps.
- Ambient tracks and music decode in the background with bounded buffers,
  avoiding the full-track decode pause and the decoded-size limit on long music.
  A bounded read cache also prevents repeated archive decompression while
  opening tracks stored in IWD files.
- Game files load consistently on case-sensitive disks, including paths whose
  directory or filename casing differs. Listings, writes, renames and deletes
  follow the same rule; the default case-insensitive disk keeps its OS behavior.
- Room and shellshock reverberation now reproduce the original software mixer’s
  room presets, reflections, decay, damping and stereo spread.
- Consecutive screenshot commands retain every image, and `cl_avidemo` saves
  frames continuously instead of continually postponing the capture.
- `viewlog` opens a native scrolling console with a command field; it can be
  hidden, restored and minimized as in the original game.
- Fatal engine errors show their explanation before the game exits and return
  a failure status.
- Minimized games pause for five milliseconds between frames, as in Windows 1.3.
- Original 1.3 restores the saved window position after restarting video.
- HTTP downloads fail after 30 seconds without receiving data, instead of
  waiting indefinitely for a stalled server.
- After an abnormal exit, Original 1.3 offers its safe-mode recovery choice
  on the next launch. A normal exit clears the recovery marker.
- File loading follows Windows archive/search-path priority. Pure servers
  reject loose string tables and RoQ files outside localized search paths.
- Archive discovery accepts dot-prefixed `.iwd` files and rejects filenames
  that only end in `iwd` without the extension separator.
- Wheel messages change weapons once each, including high-resolution scrolling,
  as in Windows 1.3.
- Opening chat in a window keeps mouse-look active. Original 1.3 windowed
  menus use the original cursor speed and can reach every edge.
- Sounds in the world are placed as in Windows 1.3. A sound straight ahead
  was 3 dB louder than in the original and one behind you 5.5 dB louder,
  because sounds were panned on a different curve and front and back were
  treated alike. Now a sound behind you is quieter than the same sound in
  front, as in the original, which makes direction easier to judge. Measured
  against the original game's output, every direction is within about 0.1 dB.
- Sounds keep their treble. The game mixed everything at 48 kHz, which put
  every sound through a simple resampler and cost about 1 dB at 8 to 12 kHz
  and 4 dB above 16 kHz against the original. It now mixes at the game's own
  44.1 kHz, as the original does.
- Two small differences from Mac 1.3, found by compiling every source file
  with the original compiler and comparing each function with the original
  game: a failed language load no longer reports a warning when
  `fs_ignoreLocalized` is set (it checked `developer`), and the errors for a
  damaged map file show their text as written. A second pass matched four
  more error texts, the rate message now printed for `sv_debugRate`, a host
  no longer applying its own server's settings twice, and the script calls
  `deactivateReverb` and `deactivateChannelVolumes`, which do nothing in 1.3
  multiplayer because of a mistake in the original and now do nothing here.
- Whole-number arithmetic wraps around as it did in the original game.
  The game was written for processors where a number past its largest value
  wraps to the smallest; the Mac build left that case undefined, so the
  compiler was free to assume it never happens. A network message parser test
  found one such sum (a server time at its maximum plus a small step).
- Icons stored without smaller copies (mipmaps) draw again. They showed as
  black squares, or white with approximate shaders: the melee, artillery and
  crush kill-feed icons, the scoreboard's dead icon, and many mod icons. The
  game asked OpenGL for mipmap levels these images don't have. It now uses
  the levels each image has, as on Windows.
- Setup now takes the original shaders from the Universal (PowerPC and Intel)
  Mac 1.3 game as well as from an Intel-only copy. Before, setup reported a
  Universal copy as not found and the game fell back to approximate shaders,
  which lose clouds and most lighting detail. The setup text now says so
  plainly.
- CoD2x builds start with the stock packet and snapshot rates
  (`cl_maxpackets 30`, `snaps 20`), as CoD2x does. They started at 125 and 40,
  and some 1.3 servers then showed "Connection Interrupted" and a ping of 999.
  You can still raise both to CoD2x's maximums of 125 and 40, and competitive
  CoD2x servers still set them. Your saved config keeps its value: if you
  played an earlier build, enter `/cl_maxpackets 30` once in the console.
- Script HUD text for the map name and game type showed each other's value.
- After damage, the health bar's red section now waits its full delay before
  shrinking, as in Mac 1.3.
- `com_statmon 1` no longer crashes the client on the first frame after a file
  read, and it shows the file-access and slow-frame warning icons instead of
  trying to load their text as images.
- A sound restart no longer drops streamed sounds that come after a free
  stream channel.
- Release and launcher builds take the macOS SDK from the selected Xcode, so
  packaging works on Xcode 27 when the Command Line Tools SDK is also present.
  The layered app icon is now compiled the same way; on such a Mac the package
  got the flat fallback icon.
- A script call on something that is not an object no longer crashes the
  server. This happened with the stock test-client script once a map rotation
  left the server full. The call is skipped and the script carries on, as on
  the Linux 1.3 server.
- Builds without CoD2x now search `fs_homepath/main` when it is not the game
  folder, as Mac and Windows 1.3 do. Before, the game wrote profiles to
  `fs_homepath/main/players` but did not find them there on the next launch,
  so maps would not load. Release builds already searched it.
- Indexed draws give OpenGL the vertex range their indices actually use. The
  range was off by the base vertex, as in Mac 1.3, which Apple's GL tolerated
  but Mesa read past the vertex buffer on. Apple client storage is set only on
  GLs that have it. The picture on macOS is unchanged.

### Known limitations

- Voice chat has not been tested with a real microphone, only with a
  recording in its place.
- CoD2x's services (the update check, zPAM updates, the match service, script
  web requests, vMix, and crash and error reports) were tested against
  stand-ins on a Mac, not against the CoD2x project's own servers.
- The new Settings rows (CoD2x files, the report switches, Install and Relaunch)
  were tested through the launcher's tests, and nobody has installed an update
  from a real release yet: 0.3.0 is the first version that can.
- Third-person player models sit about half a pixel off the original in
  replayed demos.
- OpenGL remains the renderer, and frame-pacing hitches remain.
- The player directory is still unavailable.

## [0.2.1] - 2026-10-13

[Verification scope and remaining release gates](docs/macos-port/release-0.2.1-verification.md).

### Added

- Config Studio: named loadouts, guided and expert settings, keyboard and mouse
  binds, multi-command and cycling binds, reviewed imports and change history.
  Ordinary edits save to the selected loadout; imports, suggested changes and
  restores require an explicit action. Settings for this Mac remain separate
  from each loadout.
- Ruleset-aware Check-up and a server ready check before joining. Unknown rules
  remain unknown, and suggested changes require an explicit action.
- Local match summaries for frame timing and connection measurements, with
  bounded storage and a privacy switch. These measurements stay on this Mac.

### Fixed

- Server metadata stays readable at the minimum window size, with connection
  actions kept visible. Config Studio uses native group selection and keyboard
  focus, responsive Expert controls and system popover materials.
- Native voice playback initialization, the original 8192 Hz playback rate,
  server relay packet handling and spectator routing. Microphone capture is
  still unavailable.
- CoD2x profile configuration paths and launcher profile startup ordering.
- Command-chain validation now uses the native engine's actual value limits
  and quoted-command behavior.
- Native rendering, animation, audio and network layout errors found by the
  composed fidelity checks. Evidence and remaining qualifications are recorded
  in the workstream reports.

### Known limitations

- The player directory remains unavailable until redistribution permissions
  and a signed publication are in place.
- OpenGL remains the renderer. Metal and further frame-pacing work remain on
  the roadmap.
- Original 32-bit Linux binary comparison still requires a working multilib
  host; native-off source preservation is a separate check.

## [0.2.0] - 2026-10-05

### Added

- Native SwiftUI launcher with Liquid Glass styling on macOS 26+ (material
  fallback on macOS 13–25): server browser, library, settings, first-run
  setup and `cod2x://` links. The game helper gets keyboard and mouse focus
  on launch.
- Layered Icon Composer app icon with light, dark, clear and tinted variants.
- Native arm64 dedicated server (`cod2_macos_ded`) for hosting on Mac
  hardware, with a launchd service, example config and operator guide in
  [docs/server.md](docs/server.md).

### Changed

- Fullscreen now defaults to desktop (borderless) fullscreen at the chosen
  render resolution. Exclusive fullscreen remains selectable.
- `com_maxfps` defaults to 250 and accepts 0 (no cap) through 1000.

### Fixed

- Opening Start New Server crashed the game. The UI read the game-type,
  map, mod and movie lists through 32-bit offsets on the 64-bit build.
- Smoke, explosions, muzzle flashes and other effects never advanced: the
  effects clock misread `fx_freeze` on the 64-bit build.
- Join Server: localized placeholders such as "Source: &&1Internet", the
  empty Game Type, the empty server list and the cyan column tint.
- Menu items flickered on hover; the pulse now follows the original timing.
- Portal visibility overran its pool and clipped projections incorrectly,
  a likely cause of the world briefly disappearing while looking around
  (that symptom has not been reproduced in automated sweeps).
- Black screens after Cmd-Tab, Mission Control or a hot corner: desktop
  fullscreen avoids display mode switches, and exclusive fullscreen now
  steps aside while the game is hidden. Exclusive fullscreen can still fail
  to restore after display sleep.
- A second (system) cursor in fullscreen menus.
- Players could not use stock mounted turrets. The use check read the
  wrong field, and the server marked every living player active each frame,
  which skipped the turret query.
- Temporary collision models dropped their content mask and broadphase
  links used the wrong entity numbering, so they were unlinked from the
  world.
- Thrown grenades fell through the world: movement checked the wrong
  bounce flag, so frags exploded far below the map and smoke never formed
  a cloud.
- Effect colour curves and scales were not parsed, so smoke and explosion
  particles drew tiny and black.
- The world turned black for several seconds after a nearby explosion: the
  OpenGL backbuffer copy behind the screen-feedback effect never copied.
- Ordinary projectile impacts were skipped, and splash damage swapped its
  inner damage with its radius.
- The Controls pages showed no key names next to their actions.
- After a game started from a server link or `--play` with engine options,
  the launcher came back without a window.
- A source-wide audit fixed more fields that the 64-bit build read at
  their 32-bit positions:
  - key binding records (the Controls menu);
  - 13 sound-setting reads (enable, pause and volume);
  - swapped network-channel sequence and dropped-packet fields;
  - player, corpse, obituary, scoreboard, pickup-sound and turret-event
    records;
  - renderer world, sun, sky and occluder objects;
  - collision-map allocation sizes.

  A gate now rejects new raw offsets, and a test opens every menu and runs
  every safe menu script.
- Five network-parser memory-safety bugs found by fuzzing, including an
  out-of-bounds decompression read and an `Info_SetValueForKey` overflow
  reachable through `getinfo`.

### Known limitations

- OpenGL remains the renderer. The native Metal renderer is in progress for
  0.3, and so is presentation through Metal for smoother frame pacing.
- Exclusive fullscreen can fail to restore after the display sleeps. The
  default desktop fullscreen is not affected.
- The byte-for-byte comparison of the original 32-bit Linux build needs an
  x86_64 Linux host and runs in CI only.

## [0.1.0] - 2026-10-04

### Added

- Native Apple silicon multiplayer client, SDK type guards and typed LP64
  data generation, retaining the original i386 build path.
- Native SDL/OpenGL display, raw mouse input, AudioUnit output, UDP networking,
  writable user paths, crash reports and a freeze watchdog.
- CoD2x 1.4 client compatibility: protocol negotiation, native identity,
  competitive policy, demo recording/upload and `cod2x://` links.
- Original Mac shader extraction from player-owned data, validated local
  cache reuse and approximate rendering fallback.
- Fullscreen render sizes through 6K with exact backing dimensions and
  desktop-fullscreen fallback.
- Self-contained `CoD2 Silicon.app` for Apple silicon on macOS 13 or later,
  with pinned SDL3/sdl2-compat built from checksum-verified source and
  bundled; ad-hoc signed release zip and a from-source `scripts/install.sh`.
- First-run setup: game-folder discovery or picker, validated CD-key prompt
  with owner-only storage, native (Python-free) shader extraction and one-time
  migration from earlier `CoD2x Native` installs.
- Committed typed-data snapshot (`build/lp64_gen/`) so clean checkouts and CI
  build without any original game binary; local regeneration verifies it.
- Opt-in client-frame observer, `r_presentMode 1` fence presentation
  experiment, Spaces fullscreen selection and the `validate-333.sh` /
  `check-gamemode.sh` acceptance tools.
- ABI, ILP32 preservation, script, game, renderer, platform, network,
  packaging and performance fixtures; public documentation and contribution
  policies.

### Fixed

- Pointer-width layouts, calling contracts, data/import indirection and
  misaligned script values across the native engine.
- Stock and CoD2x internet authentication, reliable commands, pure checksums,
  server-browser parsing and HTTP mod downloads.
- Script shutdown/timeout errors, lighting and sky reconstruction, HUD
  matrices, texture completeness, FX dispatch and impact-mark storage.
- First-shot stencil-clear argument order, verified by a ten-minute combat
  soak with firing, reloading and grenades.

### Known limitations

- Smooth frame pacing at high caps and active macOS Game Mode remain unverified. WS18's capped
  1080p capture averaged 331.2 fps with a 205.2 fps 1% low; most slow frames
  wait inside the OpenGL swap (WS19).
- No microphone capture, intro cinematics or standalone native server link.
- Rendering comparisons cover three matched views, not complete graphics
  parity. Memory-safety and mod edge cases remain.

Evidence and historical qualifications are preserved in the
[workstream reports](docs/macos-port/README.md).

[Unreleased]: https://github.com/cod2unbound/cod2-unbound/compare/v0.4.9...HEAD
[0.4.9]: https://github.com/cod2unbound/cod2-unbound/compare/v0.4.8...v0.4.9
[0.4.8]: https://github.com/cod2unbound/cod2-unbound/compare/v0.4.7...v0.4.8
[0.4.7]: https://github.com/cod2unbound/cod2-unbound/compare/v0.4.6...v0.4.7
[0.4.6]: https://github.com/cod2unbound/cod2-unbound/compare/v0.4.5...v0.4.6
[0.4.5]: https://github.com/cod2unbound/cod2-unbound/compare/v0.4.4...v0.4.5
[0.4.4]: https://github.com/cod2unbound/cod2-unbound/compare/v0.4.3...v0.4.4
[0.4.3]: https://github.com/cod2unbound/cod2-unbound/compare/v0.4.2...v0.4.3
[0.4.1]: https://github.com/cod2unbound/cod2-unbound/compare/v0.4.0...v0.4.1
[0.4.0]: https://github.com/cod2unbound/cod2-unbound/compare/v0.3.7...v0.4.0
[0.3.7]: https://github.com/cod2unbound/cod2-unbound/compare/v0.3.6...v0.3.7
[0.3.6]: https://github.com/cod2unbound/cod2-unbound/compare/v0.3.5...v0.3.6
[0.3.5]: https://github.com/cod2unbound/cod2-unbound/compare/v0.3.4...v0.3.5
[0.3.4]: https://github.com/cod2unbound/cod2-unbound/compare/v0.3.3...v0.3.4
[0.3.3]: https://github.com/cod2unbound/cod2-unbound/compare/v0.3.2...v0.3.3
[0.3.2]: https://github.com/cod2unbound/cod2-unbound/compare/v0.3.1...v0.3.2
[0.3.1]: https://github.com/cod2unbound/cod2-unbound/compare/v0.3.0...v0.3.1
[0.3.0]: https://github.com/cod2unbound/cod2-unbound/compare/v0.2.1...v0.3.0
[0.2.1]: https://github.com/cod2unbound/cod2-unbound/releases/tag/v0.2.1
[0.2.0]: https://github.com/cod2unbound/cod2-unbound/releases/tag/v0.2.0
[0.1.0]: https://github.com/cod2unbound/cod2-unbound/releases/tag/v0.1.0
