<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/brand/lockup-horizontal.svg">
    <img src="docs/brand/lockup-horizontal-light.svg" width="560"
         alt="CoD2 Unbound: Call of Duty 2 multiplayer, on every platform">
  </picture>
</p>

# CoD2 Unbound

**Call of Duty 2 multiplayer, on Linux, Mac, Windows and in a browser tab. CoD2x 1.4 compatible.**

CoD2 Unbound ports the reconstructed [opencod2](https://github.com/opencod2/opencod2)
engine to native macOS arm64. It runs directly on Apple silicon, with raw mouse
input, native audio and a Metal renderer. Bring a licensed copy of Call of
Duty 2: no game content is included. Since 0.5 it also runs on x64 PCs with
Windows 10 (build 19041 or later) or Windows 11, with the same launcher and both editions.
Since 0.6 it also runs in a browser, with nothing to install. Since 0.7 it also runs on x86-64 Linux. See the
[Linux guide](scripts/linux/README.md) and
[what has been verified](docs/macos-port/release-0.7.0-verification.md).
Until 0.3.6 the app was called CoD2 Silicon.

Download CoD2 Unbound only from [cod2unbound.com](https://cod2unbound.com/download)
or [our GitHub releases](https://github.com/cod2unbound/cod2-unbound/releases).

**To play on Mac:** download the disk image, drag the app
to Applications, open it, and point it at your Call of Duty 2 folder. Setup
does the rest. A Windows 1.3 install's folder works as it is.

**To play on Windows:** download `CoD2-Unbound-0.7.0-windows-x64-setup.exe`
from the same places, run it, and point Setup at your Call of Duty 2 folder.

**To play on Linux:** take `CoD2-Unbound-0.7.0-x86_64.AppImage`, make it
executable and open it. You need a 64-bit Vulkan driver. For Ubuntu 24.04
you can also install the deb. See [choosing a package, updates and removal](scripts/linux/README.md).

**To play in a browser:** open [web.cod2unbound.com](https://web.cod2unbound.com)
in Chrome, Brave or Firefox on a computer, and choose your Call of Duty 2 folder.
[More about the browser version](#in-a-browser).

## Status

The current version is `0.7.0` on Linux, Mac, Windows and in the browser.

On one Ubuntu laptop, both editions joined public games. Both also
joined private matches in Linux test systems. CoD2x needs an
installed system with readable machine information. Testing on more
computers and Steam Deck is still ahead.

On Mac and Windows you can play on Original 1.3 and CoD2x 1.4 servers,
with a native launcher, server browser and Config Studio. Movement, firing, grenades, mounted
turrets, HTTP mod downloads and round restarts have been tested, and every
menu is opened by an automated sweep. The picture is compared with the
original Windows game frame by frame in replayed demos.
On Mac the game draws with Metal; OpenGL stays as a choice. Active Game Mode remains a goal. See the
[verified results below](#verified-results) for compatibility coverage,
rendering comparisons, fullscreen limits and measured performance.

## Mac requirements and game data

- An **Apple silicon Mac**; Intel Macs are not supported by this port.
- **macOS 26 or later**.
- Your own licensed Call of Duty 2 1.3 game data and CD key.
- No Mac copy of the game is needed: the app builds the original shaders from
  the game's own files.

Keep the game outside this repository. The data folder must contain
`main/iw_00.iwd` through `main/iw_15.iwd` and matching localized archives.
Existing Windows 1.3 data works as it is. If you own the game on Steam and
have it installed nowhere, setup can download it for you. See
[getting your game data](docs/macos-port/game-data.md).

**If Setup doesn’t accept your folder**

1. Connect the drive and check that you can open your Call of Duty 2 folder.
2. Choose the folder containing `main`. Keep it outside the CoD2 Unbound installation.
3. Check that `main` contains all 16 archives from `iw_00.iwd` to `iw_15.iwd`
   and the files for your language.
4. Let Steam finish downloading the game. If files are missing or damaged,
   verify them in Steam under **Properties → Installed Files**, then choose
   the folder again. See the [folder checklist](https://cod2unbound.com/guides#game-folder).

## Install on Mac

### Prebuilt app

1. Open [GitHub Releases](https://github.com/cod2unbound/cod2-unbound/releases).
2. Download `CoD2-Unbound-0.7.0-macos-arm64.dmg`. To check it first, download
   `SHA256SUMS` into the same folder and run:

   ```sh
   shasum -a 256 --ignore-missing -c SHA256SUMS
   ```

3. Open the disk image and drag **CoD2 Unbound** to Applications, then open
   it from there.

The app and the disk image are signed with a Developer ID and notarized by
Apple, so they open like any other download. The ZIP beside the disk image
holds the same app; it is what the app's own Install Update downloads.

**Coming from CoD2 Silicon:** 0.3.5 and earlier cannot install this update
by themselves, because it has a new name. Install CoD2 Unbound as above,
once, and delete CoD2 Silicon from Applications. Your settings, loadouts,
configs and match summaries come along the first time CoD2 Unbound opens;
your game data and CD key stay where they are.

### From source

```sh
git clone https://github.com/cod2unbound/cod2-unbound && cd cod2-unbound && ./scripts/install.sh
```

The installer needs Swift 6 (Xcode 26 or later), the Xcode Command Line Tools, CMake and Rust and explains how to
get them. It downloads and builds the pinned SDL release and the Metal library itself,
compiles the client and installs `~/Applications/CoD2 Unbound.app`. No original
game binary is needed to build. A locally built app is not quarantined, so
Gatekeeper does not block it.

## In a browser

Open [web.cod2unbound.com](https://web.cod2unbound.com). On a phone or tablet,
**Try it anyway** offers experimental touch controls for the current tab.
The tests used a simulated touch screen. For regular play, use a computer
with the following:

- **Chrome, Brave, Edge or Firefox** on a computer with a keyboard and a mouse.
  Chrome, Brave and Firefox were tested on a Mac, and Brave, Edge and Firefox on
  Windows.
- **Your own Call of Duty 2, version 1.3.** Setup copies the files it needs from
  your folder into the browser, about 3.7 GB. They are not uploaded.
- **Your CD key**, to join servers.

The launcher has the same pages as on Mac and Windows. Join Original 1.3 and
CoD2x servers from the list, by address or from a link, host a match, watch your
recordings and import your config. Settings › Advanced › **Remove Everything…**
deletes what the browser keeps; removing your CD key is a separate choice there.

What is different in a browser:

- Esc also leaves full screen in Brave and Firefox. Your next click or key in the
  game brings it back. To stay in the page, choose In This Tab in Settings ›
  Display.
- Brave blocks crash reports, even if you allowed them. The page says so when it
  happens, and how to let them through.
- A break in your connection of up to about half a minute doesn't end your game.
  When the connection of the player who hosts in a browser breaks, that match ends.
- A server you host ends when you close its tab. Others join it with a link or
  the address, from a browser or with the Mac or Windows game.
- Maps and mods that players get from your tab come as fast as your own
  connection sends them, and never at the match's expense: 20 MB take about a
  minute at 5 Mbit a second. They pass through the site's relay, which keeps
  none. A game that can't use this way, such as the original from 2005, gets
  them from the match itself, about a minute for each megabyte. With the
  original 1.3, a server can offer up to nine map or mod files, fewer with long
  names.
- On a slow computer, the first join on a zPAM server from a new browser can end
  on a black screen that asks you to download zPAM. Reconnect once.
- Servers on your own network can't be joined. Use the app for those.
- CoD2x servers know you by an ID made from your CD key. A server that isn't
  hosted in a browser can't tell a copied ID from yours, so somebody with a
  changed game could get it banned.
- On an Original 1.3 server hosted with the Mac or Windows version of CoD2
  Unbound, up to 0.5.3, a kick or ban for one browser player can keep other
  browser players out too. Other Original 1.3 servers go by each player's own
  CD key.
- After a game in the browser, your CD key can stay "in use" for the installed
  game for up to about a quarter of an hour.

What was tested, and what was not: [0.7.0](docs/macos-port/release-0.7.0-verification.md),
[0.6.3](docs/macos-port/release-0.6.3-verification.md),
[0.6.2](docs/macos-port/release-0.6.2-verification.md),
[0.6.1](docs/macos-port/release-0.6.1-verification.md)
and [0.6.0](docs/macos-port/release-0.6.0-verification.md).

## First run and playing

Open **CoD2 Unbound.app** to use Home, Servers, Library and Configs (⌘1–⌘4).
Setup walks through your game data, CD key, shaders, config, name and display
mode, then shows a Ready summary. It also asks about crash reports and usage
data when those options are available. Under
**Make it yours**, start with the game’s defaults or review a `.cfg` file or
player profile. The changes you accept go into Main when you finish setup.
Setup finds a game folder, lets you choose or drop one, or downloads your copy from Steam
with a QR code you scan in the Steam app. A CD key can be skipped; servers
need one. A verified key is stored in
`~/.cod2/preferences`. Never share that file or your key.

The app builds original shaders from your own game files. If that fails, you
can choose a Steam Mac copy or continue with approximate shaders. Configs,
logs, demos, screenshots and the shader cache live in
`~/Library/Application Support/CoD2 Unbound`.

**Launch** (⌘↩) opens the game at its multiplayer menu. Choose **Join** beside
a server or use **Rejoin Last Server** (⇧⌘↩) from the File menu or Dock. Servers
has All, Favorites and Recent views, saved filters, and **Connect to Address…**
(⌘L). A server using the other game version asks to switch for that match;
your default version stays in Settings. While playing, the launcher keeps its
Dock icon and can hide its windows. Home offers Return to Game and Quit Game.

**Servers → Hosting** runs your own server on this Mac, with CoD2x or the
original 1.3, for people on your network or listed publicly. Choose the maps
and rules, start it, and the page shows who is playing, the address to share
and the server's log. Competitive rules use zPAM, which the launcher downloads
from the zPAM project's releases when you ask for it; it is not bundled.
**Export for Another Machine** writes `server.cfg` and start commands for a
Linux or Windows server instead. See [the server guide](docs/server.md).

Three things worth knowing before friends try to join:

- **Ports.** The game's own local-server list only asks ports 28960 to 28963
  (original 1.3) or 28960 to 28991 (CoD2x). Hosting keeps to them; on any
  other port friends connect by address, and the page says so.
- **Firewall.** The first start may bring up macOS's question about incoming
  connections for the server. Deny means nobody else can see or join it.
- **Wi-Fi.** A Mac hosting over Wi-Fi can make players freeze and jump while
  AirDrop or Handoff is in use. A network cable is steadier; the guide's
  [Wi-Fi section](docs/server.md#wi-fi-players-who-freeze-and-jump) has the
  other remedies.

**Settings** is a separate window, reached from the sidebar, app menu or ⌘,.
Its seven panes cover the launcher, display, game data, privacy, updates,
advanced launch options and About. Changes save automatically. The game
draws with Metal; Display has a Graphics row to choose OpenGL instead, and a
Render scale for 4K and 5K displays. New installs start in macOS Full Screen at the display’s native size up to 3840 × 2160,
or half its width and height above that (2560 × 1440 on a 5K panel).
The resolution and vertical sync belong to each loadout: change them in
Configs or in the game’s own Graphics menu and they stay as you set them.
Configs lists the sizes your display offers; a size it can’t show is replaced
by the largest that fits, and Home tells you beforehand. Settings › Display
keeps the display and the mode: Borderless stretches the picture to the
desktop, Full Screen shows it pixel for pixel. The other defaults are a
250 fps cap, vertical sync off and raw mouse input.

**Configs** holds loadouts: frame cap, mouse, audio, graphics and binds, plus
Check-up and History. Create, duplicate, rename, export or delete an unused
loadout with Undo; **Use for Next Game** selects the one the game will read.
Home also has a loadout picker. Configs is read-only during a game.

Configs opens on its own home page: your loadouts, and **player setups** from a
[public catalogue](https://github.com/cod2unbound/cod2-configs). The catalogue
collects configs that were published on the open web, credits each to the page
it came from, and leaves out names, chat lines, passwords, server settings and
timed key macros. It does not claim a player approved a listing, and removes
one on request. You see what a setup would change and review every line before
anything is imported. **Add a Config** brings in one of your own from a file, a
link, the clipboard or a Windows install, with the same review.

**Check a Config** reads any config on this Mac, for CoD2x or the original 1.3
and optionally a set of server rules such as zPAM's. It marks, line by line,
settings that don't exist, values the game refuses, settings that only change
with cheats on, repeats and stored passwords, and offers a fix for each. Fixes
change a copy; the file you checked is never written.

**Library** keeps Matches, Demos and Screenshots. Match summaries stay on this
Mac and open Check-up for that match. Check-up shows freezes over 0.1 s,
the longest and the recorded times; older summaries still show the worst frame.
Each game session also keeps a private, filtered output log under `logs` beside
`main`: the last 10 sessions, at most 4 MiB each and 20 MiB total. Passwords and
CD keys are filtered before writing. Beside them the game keeps what led up to
its last 5 errors, crashes or freezes. **Settings → Advanced → Logs → Show in
Finder** selects the latest session. These logs are never sent automatically.
A demo opens with its rounds, kills and last scoreboard, and you watch from any
of them; in the game, a bar lets you pause, go back or forward, follow another
player or move the camera. Demos can be renamed, copied or moved to the Trash
with Undo. Screenshots support Quick Look, Copy Image and Share. **Jump to…**
(⌘K) finds servers, loadouts, Settings and actions; in Configs it finds game
settings.

A `cod2x://` join link opens Connect to Address for review before Launch;
pasted `cod2://` links work too. For example:

```sh
open -a "/Applications/CoD2 Unbound.app" 'cod2x://connect/127.0.0.1:28960'
```

Replace the address with your server. For a source install, use the app under
`~/Applications`. For direct CLI launch, run the executable with `--play`;
append `--exit-after-game` to close the launcher when the game quits, or pass
trusted engine arguments after `--`.

## Uninstalling

**On a Mac:** open Settings → Advanced and choose **Uninstall…**. The app and
its caches move to the Trash. You choose what happens to the rest:

- **Keep my files** leaves everything where it is, ready if you install again.
- **Move my files to the Trash too** also deletes the server passwords you saved
  from your keychain. You can put the files back until you empty the Trash.
- **Remove my CD key from this Mac** moves the file with your key to the Trash.
  You need the key to play online again.

A dedicated server you set up on its own isn't touched. If you drag the app from
Applications to the Trash instead, your files stay until you remove them:

- `~/Library/Application Support/CoD2 Unbound` holds your loadouts, settings,
  demos, screenshots, logs and hosted servers.
- `~/.cod2/preferences` holds your CD key.
- Server passwords you saved are in Keychain Access under
  `com.cod2unbound.app.server-password`.

**On Windows:** open Settings → Apps → Installed apps and uninstall
CoD2 Unbound. The uninstaller asks what should happen to your files:

- **Keep my files** leaves everything in `%LocalAppData%\CoD2 Unbound`, ready
  if you install again.
- **Move my files to the Recycle Bin** moves that folder and deletes the server
  passwords you saved. If the Recycle Bin can't hold it, it stays where it is
  and the uninstaller says so.
- **Remove my CD key from this PC** deletes the key CoD2 Unbound stored. You
  need it to play online again.

An installation for all users, and a silent uninstall, always keep your files.
The record CoD2x keeps of this PC in the Windows registry stays, as it does when
you uninstall CoD2x itself.

Your Call of Duty 2 game folder isn't touched on either system.

**In a browser** there is nothing to uninstall. Settings → Advanced →
**Remove Everything…** deletes what the page keeps there and asks separately
about your CD key.

## Reporting a problem

**Settings → About → Report a Problem** is a form that becomes a public issue
on GitHub, without an account. **See What's Public** shows all of it before you
send it, and you choose which details go with it: the app and game versions,
the system, the graphics and the window. If the form can't take your report,
it offers GitHub's own form with what you wrote, for people with an account.

- **Save Problem Report…** (in **Settings → About**, the **Help** menu and
  wherever a problem is already on screen) saves one ZIP where you choose:
  the logs of the game's last 10 sessions and of servers you host, what led up
  to the game's last 5 errors, crashes or freezes, crash and freeze reports,
  the launcher's settings, each loadout's config, graphics and version
  details, and which game archives are there. Attach it to the issue, or give
  it to whoever is helping you. The app sends it nowhere.
- What led up to an error is a small text file (`last-minute-1.log` to
  `last-minute-5.log`) with the game's last minute: map loads, how many
  players came and went, slow frames, downloads, and how the connection did.
  It holds fixed words and numbers only: no names, chat, servers or settings.
  The game writes one when a connection or a script ends with an error, when
  it crashes and when it hangs. Dedicated servers write none.
- The report never holds your CD key. Passwords, your name in the game, your
  account name in folder paths and the addresses in logs are blanked, and
  `about-this-report.txt` inside says how much was. The names and chat of
  other players and the names of servers stay in.
- Logs are filtered as they are written, too: lines with a password or a CD
  key are left out, and your user name is replaced in paths.
- The game's logs are under `logs` in
  `~/Library/Application Support/CoD2 Unbound` (**Settings → Advanced → Logs →
  Show in Finder**); a hosted server's are in its own folder (**Show in
  Finder** on its page).

## What the app sends

- **Online play.** As in the original game, the game sends your CD key, a hash
  of it and the anonymous-play setting to Activision’s key server when it
  checks your key. A server you join gets the key hash, your player name,
  game settings, any server password used and what you do in the match,
  including any chat you send. CoD2x also sends the server its IDs for this
  Mac. A server can point the game at another address for map and mod
  downloads or, with CoD2x, for an upload of the match recording.
- **In a browser,** the game's traffic goes through the CoD2 Unbound relay,
  because a web page can't send it by itself. The files of your own Call of
  Duty 2 are not uploaded. If you host with maps or mods you added, players who
  join can download those from you.
- **With CoD2x on,** the game's update check uses HTTPS and can fall back to
  plain UDP. It sends the CoD2x version, a hash of your CD key, CoD2x's
  hardware-derived IDs, the macOS version and build, the country from the
  language setting if available, and whether the game runs in a virtual
  machine or as administrator. zPAM files a server needs can come from the
  CoD2x project's site.
- **Original 1.3** uses the original game protocol. **Settings → General →
  Game version** sets your default. Joining a server can use the other
  version for that match.
- **The launcher** asks GitHub when you check for updates (once a day while
  it is open, unless you turn off **Settings → Updates → Check for updates
  automatically**) and fetches the news on Home. The fallback addresses are
  `https://cod2unbound.com/update/releases.json` for the check and
  `https://cod2unbound.com/update/news.json` for news. If you choose to install
  an update, its files can come from GitHub Releases or
  `https://cod2unbound.com/releases/`. The CoD2x files come from GitHub.
  The launcher asks both master servers when you refresh the server list or enable refresh on opening
  Servers, and asks a single server when you type its address in **Connect to
  Address**. While the page of a server you host for the internet is open, the
  launcher asks the CoD2x list which internet address this Mac has and looks for
  the server in the public list, again every three minutes. For a server on your
  network only, it asks neither. Passwords you choose to remember stay in your keychain on this Mac
  and are sent only to that server. **Settings → Privacy** lists these contacts.
- **Downloading the game from Steam**, only if you choose it in setup: the
  launcher fetches the download tool (DepotDownloader) from its release page
  on GitHub, and that tool then talks to Steam's servers to sign in with the
  QR code you approve on your phone and to download the game. The launcher
  never sees a Steam name or password, and the tool's stored sign-in is
  deleted when the download ends, stops or is cancelled.
- **Configs** fetches the player setups catalogue from GitHub when its home page
  opens, and a setup's config when you look at it.
- **Sharing a setup.** When you choose **Share Setup**, cod2unbound.com gets
  the cleaned config, the name you typed, the game and app versions, and the
  number of lines removed and why. The launcher filters out things like your
  player name, chat commands, passwords, server addresses and file paths.
  It posts the setup as a public request on
  GitHub. **Stop Sharing** sends the request number and a private token to
  take it back.
- **A server you host** lists itself on the master servers when set to
  **The Internet**. It sends status with server settings and the names,
  scores and pings of its players. When a player joins such a server, it asks
  Activision’s key server about them, with their network address and the hash
  of their CD key. A CoD2x server can check for updates even on **My Network**,
  sending its CoD2x version, platform and installed zPAM version if present.
  Getting zPAM downloads it from GitHub.
- **Report a Problem** asks cod2unbound.com whether it takes reports when you
  open it. When you send a report, cod2unbound.com gets what you wrote and the
  details you left ticked, with CD keys, passwords and addresses blanked, and
  posts it as a public issue on GitHub. **Look on GitHub** asks GitHub for open
  issues with a few of your words.
- **CoD2 Unbound crash reports** go to this project's Sentry service in the
  EU if you turn them on. Setup asks with neither answer chosen for you.
  A report includes the reason, game and app
  versions, macOS version and Mac model, the report number, when it was
  written and sent, and the game’s report and its filename. The launcher
  shortens home folder paths to `~`, removes command-line entries and holds
  back reports that may contain a CD key.
  It asks the service to leave out your network address. Builds with no
  Sentry receiver offer no Sentry switch.
- **CoD2x crash reports** have their own switch, read when CoD2x starts.
  Errors go to the CoD2x project with the CoD2x version, system details and
  recent CoD2x log text. A fatal error can include a stack trace. A crash or
  freeze in CoD2x’s code also includes the time, server and process details,
  command line, paths, loaded modules, and the affected thread’s stack,
  registers and memory samples. CoD2x can send pending reports on a later start.
- **Usage data** goes to PostHog in the EU only if you say yes. Recording
  starts when you agree. See What’s Sent in **Settings → Privacy** lists
  the events and fields and shows a real example. The events use an install
  number, a random event number and a time rounded down to the minute.
  A game’s end and duration are sent only if the launcher recorded its
  start under the same install number.
  Switching usage data off clears the local number and unsent events.
  [Read the full privacy notice](https://cod2unbound.com/privacy).

## Known limitations

- The CoD2x game and server run as CoD2x's latest stable release, 1.4.6.8,
  so players on that release for Windows and Linux can join a server you
  host. This was tested against the server's own version rules, not yet with
  a person on the released Windows CoD2x. A CoD2x server still hosted from
  CoD2 Unbound 0.3.0 turns 0.3.1 players away until it updates. A server on
  the original 1.3 takes any 1.3 player.
- Voice chat works with the original 1.3 only; CoD2x turns it off, as CoD2x
  does on Windows. It records from your microphone only while you hold the
  voice chat key on a server that has voice on, and follows a change of
  input device, even mid-sentence. The sound path was tested with a recording
  in place of a microphone, not yet with a real one. There is no choice of
  microphone in the launcher; the game uses the system's input. A server
  started from the launcher's Hosting page does not offer voice chat yet.
- PunkBuster is not part of the app, so a server that requires it will not
  let you stay.
- On Wi-Fi, macOS pauses the connection for a moment now and then while
  AirDrop or Handoff is in use, which shows as freezes and jumps, whether
  you host or just play. A network cable avoids it; the server guide's
  [Wi-Fi section](docs/server.md#wi-fi-players-who-freeze-and-jump) has the
  other remedies.
- Everything here was checked on one Apple silicon Mac with a 5K display.
  A MacBook's 16:10 screen, a 120 Hz display, a second display and a Mac
  with 8 GB of memory have not been tried with the Metal engine.
- The intro videos play once, the first time a new player launches to the
  game menu, as in the original; any key skips each part. `cinematic
  cod_intro` in the console plays the intro film again.
- Whether macOS Game Mode turns on for the game has not been confirmed, and
  restoring the display after it sleeps in exclusive full screen has not been
  retested.
- Some rendering and mod edge cases remain. A map change or map restart during
  an HTTP download can leave the download waiting on a server that does not run
  this project's dedicated server, and a `fast_restart` during a download from
  the game server itself (no web redirect) can do so on any server;
  reconnecting recovers.
- This engine inherits security-sensitive networking, file parsing and memory
  behavior from an old reconstruction. It is not hardened. Use trusted content
  and servers; see [SECURITY.md](SECURITY.md).

## Verified results

The following historical measurements retain their original scope; they are not
new performance claims for every release. Verified development results include:

- Online stock 1.3 (protocol 118) and CoD2x 1.4 (protocol 120) play: movement,
  firing, reloading, round restart and respawn; HTTP mod downloads also worked.
  The sessions were short and mostly on empty servers. [Online report](docs/macos-port/reports/WS14-online.md)
- The CoD2x layer follows CoD2x 1.4.6.8 for players and for hosted servers,
  including the match service, zPAM handling, script web requests and vMix.
  This is implementation coverage checked against local stand-ins, not live
  acceptance of every feature. CoD2x updates are announced, never installed,
  and certificates are always checked. An earlier inventory counted 41 of 68
  behaviors. [Earlier compatibility report](docs/macos-port/reports/WS10-cod2x-full.md)
- In 0.3.0, a demo replayed in the original Windows 1.3 game and in this port
  differs by a mean of **0.02 to 0.30 out of 255** per colour value, view by
  view on Toujane, Trainstation, Rhine and Harbor at 1920x1080 with the
  shaders built from the game's files. Thin anti-aliased edges alone account
  for 0.1 to 0.3. Every stock map was compared during the cycle, and the
  port was audited against the original: 119 of 173 findings are fixed and
  12 are still open. The original ran under Wine with DXVK, not on a Windows
  machine. [What was tested, and what still differs](docs/macos-port/release-0.3.0-verification.md)
- 0.3.1 fixed two of the differences 0.3.0 listed (menu panel edges, and fog
  in the Direct3D 7 renderer) and measured a third, the near clip plane, as
  not a difference. [What was tested for 0.3.1](docs/macos-port/release-0.3.1-verification.md)
- 0.4.1 adds sharing a setup from the launcher and fixes what going over
  0.4.0 turned up, on Metal and in the launcher.
  [What was tested for 0.4.1](docs/macos-port/release-0.4.1-verification.md)
- 0.4.2 asks whether you want to send usage data, which stays off unless you
  say yes.
  [What was tested for 0.4.2](docs/macos-port/release-0.4.2-verification.md)
- 0.4.3 gets updates and news from cod2unbound.com when GitHub cannot be
  reached.
  [What was tested for 0.4.3](docs/macos-port/release-0.4.3-verification.md)
- 0.4.4 checks game input more strictly and keeps LAN-only dedicated servers
  off public services. [What's new in 0.4.4](CHANGELOG.md#044---2026-11-29)
- 0.4.5 makes Launch open the game's own menu and lets setup bring in your
  own config. [What's new in 0.4.5](CHANGELOG.md#045---2026-12-05)
- 0.4.6 keeps a full saved server list, favorites included.
  [What's new in 0.4.6](CHANGELOG.md#046---2026-12-10)
- 0.4.7 shows when approximate shaders are in use in the game window's title.
  [What's new in 0.4.7](CHANGELOG.md#047---2026-12-10)
- 0.4.8 lets you use Join in Connect to Address while the game is open.
  [What's new in 0.4.8](CHANGELOG.md#048---2026-12-11)
- 0.5.0 brings CoD2 Unbound to Windows 10 and 11; on Mac it plays as 0.4.9 did.
  [What's new in 0.5.0](CHANGELOG.md#050---2026-12-12)
- 0.5.1 fixes crashes in the game's server menus and with damaged demos.
  [What's new in 0.5.1](CHANGELOG.md#051---2026-12-14)
- 0.5.2 adds a player for your recordings, and your own maps and mods on
  servers you host. [What was tested for 0.5.2](docs/macos-port/release-0.5.2-verification.md)
- 0.5.3 adds an uninstaller that asks about your files, and a Kick that works
  for every player. [What was tested for 0.5.3](docs/macos-port/release-0.5.3-verification.md)
- 0.6.0 brings CoD2 Unbound to the browser and changes nothing on Mac or Windows.
  [What was tested for 0.6.0](docs/macos-port/release-0.6.0-verification.md)
- 0.6.1 makes a kick or ban on an Original 1.3 server you host meet only that
  player, and takes a problem report without a GitHub account.
  [What was tested for 0.6.1](docs/macos-port/release-0.6.1-verification.md)
- 0.6.2 adds join codes, says whether a public server you host is in the public list,
  and shows the numbers of every player in a recording.
  [What was tested for 0.6.2](docs/macos-port/release-0.6.2-verification.md)
- 0.6.3 shows a recorded match from above, with heat maps, goes back in a recording
  quickly, and draws walls and posters that lie on each other as the original does.
  [What was tested for 0.6.3](docs/macos-port/release-0.6.3-verification.md)
- 0.7.0 brings both editions to Linux, disc setup on Mac and Windows, and
  touch controls to try in a browser.
  [What was tested for 0.7.0](docs/macos-port/release-0.7.0-verification.md)
- 0.4.9 finds complete game copies in the standard CrossOver and Wine folders.
  [What's new in 0.4.9](CHANGELOG.md#049---2026-12-11)
- 0.4.0 moves the game from OpenGL to Metal and adds a render scale.
  [What was tested for 0.4.0](docs/macos-port/release-0.4.0-verification.md)
- 0.3.7 gives every launcher screen one look and changes nothing in the game.
  [What was tested for 0.3.7](docs/macos-port/release-0.3.7-verification.md)
- 0.3.6 renames the app to CoD2 Unbound and changes nothing in the game.
  [What was tested for 0.3.6](docs/macos-port/release-0.3.6-verification.md)
- 0.3.5 adds the Steam download and the crash reports question to setup
  and changes nothing in the game. [What was tested for 0.3.5](docs/macos-port/release-0.3.5-verification.md)
- 0.3.4 adds the switch that sends crash reports to this project and
  changes nothing in the game. [What was tested for 0.3.4](docs/macos-port/release-0.3.4-verification.md)
- 0.3.3 moves the project to github.com/cod2unbound and changes nothing
  in the game. [What was tested for 0.3.3](docs/macos-port/release-0.3.3-verification.md)
- 0.3.2 enlarges the in-game console above 1080 lines and changes what the
  launcher shows first. [What was tested for 0.3.2](docs/macos-port/release-0.3.2-verification.md)
- Before 0.3.0, with the original Mac shaders, three matched Toujane views had
  RGB mean absolute errors of **2.0050, 1.8726 and 0.5856 out of 255** against
  Windows. [Rendering report](docs/macos-port/reports/WS15-render.md)
- Fullscreen rendering up to **6016×3384 (6K)**, with desktop-fullscreen fallback
  when an exclusive mode is unavailable. [Fullscreen report](docs/macos-port/reports/WS17-fullscreen.md)
- A ten-minute combat soak completed without a crash after fixing the first-shot
  stencil-clear fault. [Playable-app report](docs/macos-port/reports/WS18-ship.md)

See the [roadmap](docs/ROADMAP.md).

## Building for development

Read [CONTRIBUTING.md](CONTRIBUTING.md) for the complete merge gate and data
requirements. Development builds need SDL2-compatible development libraries
(the port was tested with SDL3 + sdl2-compat; `scripts/build-sdl.sh` builds the
pinned versions) and Python 3.9+. No proprietary input is needed: arm64 builds
compile the committed typed-data snapshot in `build/lp64_gen/`, described in
[typed-data generation](tools/datagen/README.md).

```sh
cmake -S . -B build-macos -DCOD2_X64=ON -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build-macos --target cod2_macos --parallel 3
cmake -S . -B build-macos-codx -DCOD2_X64=ON -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1
cmake --build build-macos-codx --target cod2_macos --parallel 3
```

`COD2_CODX=ON` is not a CMake option: use the feature flag shown above.
The original i386 Linux and Windows paths retain their build instructions in
the [upstream README](docs/upstream-opencod2-README.md); WebAssembly has its
[own build guide](src/web/README.md).

| Path | Contents |
| --- | --- |
| `src/PC`, `src/Mac` | Reconstructed engine and renderer |
| `src/platform` | Native macOS display, input, audio and system adapters |
| `cmake`, `tools`, `tests` | Build definitions, verification and test fixtures |
| `docs/macos-port` | [Development log and report index](docs/macos-port/README.md), compatibility and parity research |

## Credits and license

Built on opencod2, with behavior research from CoD2x, cod2engine,
CoD2rev_Server and KisakCOD, and native support from SDL, Apple frameworks,
libcurl and zlib. Most port code and analysis was written by OpenAI Codex and
Anthropic Claude Code agents, then verified with test suites and live server
play. [Full credits and provenance](CREDITS.md)

[MIT](LICENSE) covers this project's own changes after opencod2 `410342a`.
Upstream opencod2 declares no license and retains its authors' rights;
third-party licenses remain applicable. Read [NOTICE.md](NOTICE.md) for scope.

“Call of Duty” is a trademark of Activision. CoD2 Unbound is not affiliated
with Activision, Infinity Ward, Aspyr or the CoD2x project.
