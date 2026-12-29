# CoD2 Unbound dedicated server

`cod2_macos_ded` is the native arm64 dedicated server. Built as shown below it
is the stock CoD2 1.3 server; built with the CoD2x flag it is a CoD2x 1.4.6.8
server (see [CoD2x servers](#cod2x-servers)). It uses no SDL,
OpenGL, renderer, window or audio device. A locked user session can run it.
See [WS26 validation](macos-port/reports/WS26-dedicated.md) for current gameplay
limits and the checks still required before release.

## From the launcher

Servers › Hosting in CoD2 Unbound runs this server for you. New Server asks for
a name, the game version (CoD2x or the original 1.3), who can join, the rules
and the maps; Start Server runs it, and the page then shows who is on it, the
address to share, and its log. Next Map and Kick go through the server's own
admin channel on this Mac. Quitting CoD2 Unbound asks first, then stops the
servers it started.

- The app carries both servers, `cod2_macos_ded` (CoD2x) and
  `cod2_macos_ded_stock` (original 1.3), inside its game app.
- Each server has its own folder, `hosting/servers/<id>` in CoD2 Unbound's
  Application Support folder: `main/unbound_server.cfg`, which the launcher
  writes on every start (a name of its own: many mods carry a sample
  `server.cfg`, and the game looks in the mod's folder first), the maps and mods you added to it (see
  [Custom maps and mods](#custom-maps-and-mods)), the game's own logs, and one
  log per start,
  `logs/server-<time>-<id>.log`. The newest ten are kept, 4 MB each at most,
  and lines that hold either password are left out. Save Problem Report… can
  put them in one file with passwords and players' addresses blanked. The game
  folder is only read.
- **Who can join a CoD2x server.** A CoD2x server takes players on its own
  version or a newer one, never an older one. This app's CoD2x game and
  server run as CoD2x's latest stable release, 1.4.6.8, so players on that
  release for Windows and Linux can join, and so can CoD2 Unbound players.
  There is nothing to set. (0.3.0 ran as CoD2x's unreleased source instead,
  which turned those players away; a 0.3.1 player cannot join a server still
  hosted from 0.3.0.) A server on the original 1.3 takes any 1.3 player. This
  applies to competitive zPAM servers too: zPAM 4 needs CoD2x.
- **The game's own local list.** In the game, the list of servers on your
  network only asks a few ports: 28960 to 28963 on the original 1.3, and
  28960 to 28991 on CoD2x. Hosting keeps to those when it picks a port. On
  any other port the server works, but friends join it by its address.
- "My Network" is `dedicated 1`: nothing is announced. "The Internet" is
  `dedicated 2`: the server lists itself on the public master servers. See
  [Network and configuration](#network-and-configuration) before choosing it.
- Export for Another Machine writes `unbound_server.cfg`, start commands for Linux and
  Windows and a read-me into a folder. Passwords are left out unless you turn
  them on. Game files, zPAM's files and your custom files are never copied;
  the read-me names the custom files and where each goes, and the start
  commands carry the mod.

### Competitive rules: zPAM

zPAM is the match mod competitive CoD2 servers run, by the author of CoD2x. It
is not part of CoD2 Unbound and is not bundled. Choosing Competitive · zPAM
offers to download it from the
[zPAM project's releases](https://github.com/eyza-cod2/zpam3/releases): zPAM 4
for a CoD2x server, zPAM 3.36 for the original 1.3. The download is checked
against the size and SHA-256 its release publishes, and only its `.iwd` archives
and its `server.cfg` are kept, in `hosting/zpam`. A match server's `server.cfg`
is zPAM's own, with your name, passwords, match mode and maps put on its lines.

Players' games fetch zPAM and its maps from `http://cod2x.me/zpam`, zPAM's
default. A CoD2x server also asks CoD2x's update service about newer versions;
see [CoD2x servers](#cod2x-servers).

### Custom maps and mods

A server can play custom maps and run a mod. In the server's settings,
**Custom files › Add…** takes `.iwd` map archives, or a mod folder with `.iwd`
files at its top. They are copied into that server's own folder; your game
folder is never changed, and the files you chose stay where they were.

```text
hosting/servers/<id>/
  main/unbound_server.cfg      written by the launcher at every start
  main/old_mill.iwd            a map archive you added
  northwind/z_northwind.iwd    a mod you added: its folder, beside main
  custom-files.json            what the launcher copied, and so may remove
```

- **Maps.** The launcher reads the maps inside each archive
  (`maps/mp/<name>.d3dbsp`) and lists them under "From this server's custom
  files" in Add Map. They join the rotation like the stock maps.
- **Mod.** Choose it under **Mod**. The server starts with
  `+set fs_game <folder>` on its command line, because the game reads its game
  folder only when it starts; the exported start scripts carry it too. A mod's
  own game types (`maps/mp/gametypes/<name>.gsc`, not the helper scripts whose
  names start with an underscore) join the Game type menu. The game only loads
  a mod folder that holds at least one `.iwd` file. Under Competitive · zPAM
  the rules decide the mod, so the Mod choice is off; custom maps still work.
- **Remove** in the same list takes away the server's copy and only what the
  launcher copied: a log the server wrote inside a mod's folder stays. An
  archive you put into the server's `main` folder by hand is kept and shown in
  the list.
- If a mod you chose is no longer in the server's folder, Start Server waits
  until you add it again or choose None.

**Player downloads.** Players who lack the server's custom files download them
when they join, if their game's own Allow Downloading setting is on, as in the
original game. With custom files, the server sets `sv_allowDownload 1`; the
switch "Let players download these files" turns it off, and then players need
the files already. Only archives the server has loaded and lists are ever
sent, never the game's own `iw_` archives, never its config. The switch's line
says how many files and how much players download at most.

**Custom maps in CoD2x.** A dedicated server can serve a custom map archive
from `main/` or the active mod folder. Hosting uses `sv_pure 1` for Public
rules. When a non-pure server lists a map archive among its referenced files,
CoD2 Unbound loads the matching archive in the listed folder. CoD2x's in-game
Create Server menu still leaves ordinary custom archives in `main/` out of
its map list. Use Servers › Hosting to start a dedicated server with those maps.

**A web address for faster downloads.** The game server sends files slowly, in
small pieces. With a web address, players' games fetch the files from a web
server instead (`sv_wwwDownload 1`, `sv_wwwBaseURL`), and fall back to the game
server if that fails. The address must start with `http://` or `https://`; the
launcher writes it without a slash at the end. Put the same files there, in the
same folders, so that the address followed by the file's game folder and name
finds it:

```text
https://maps.example.net/cod2/main/old_mill.iwd
https://maps.example.net/cod2/northwind/z_northwind.iwd
```

The game asks for exactly these names; a missing file makes that player's game
fall back to the game server. Leave the field empty
to have the game server send everything. Under Competitive · zPAM the address
is zPAM's own, `http://cod2x.me/zpam`: zPAM's files come from there, and a
player's game that doesn't find your custom files there gets them from the
game server.

**On a player's Mac.** What the game downloads from servers lands in CoD2
Unbound's own folder, in the server's game folder (`main`, or the mod's), never
in the game folder. The game notes each file it installs from a download, with
its size, in `server-downloads.txt` in that folder. Settings › Game Data ›
Server downloads lists only the files on that note that still have the noted
size, and Remove moves one to the Trash; the game downloads it again when a
server needs it. A map or mod you installed yourself, or one downloaded before
the game kept the note, is never listed. Nothing can be removed while the game
is running.

### Wi-Fi: players who freeze and jump

If players on your server stand still for a moment and then jump forward,
about twice a second, the usual cause on a Mac is its own Wi-Fi. AirDrop,
Handoff, Sidecar and AirPlay share the Wi-Fi radio with your network, and
macOS takes the radio off your network's channel for a moment to listen for
them. Every packet in that moment waits, however strong the signal, and an
ordinary once-a-second ping does not show it. The
[OpenIW2](https://github.com/skowronmateusz/OpenIW2) project measured it on
one Mac: pings to the router every 20 ms peaked at 96 ms with those features
on and at 14 ms with them off. It has not been measured for CoD2 Unbound.

The Hosting page says when this Mac is on Wi-Fi. In order of effect:

1. Run the server on a network cable.
2. Turn off AirDrop and Handoff while you host (System Settings › General ›
   AirDrop & Handoff).
3. Set your router's 5 GHz network to channel 149, the channel those features
   use, so the radio has nowhere to switch to.

The same pauses reach a player who is on Wi-Fi on their own Mac, on any
server.

### Playing with friends on your network

**Copy Link** and the join code give friends the server address. Anyone who
knows it can still try to join under your usual server settings.

For a group you can disconnect together, choose **Create invitation** and
then **Copy invitation**. Send it to friends on your network. They can open
it in CoD2 Unbound on Mac or Windows, check the address and game version,
and choose **Join**. Close a running game first. Give friends any server
password separately.

**Stop sharing** disconnects only the players who joined with that invitation.
The server keeps running. The old invitation stops working, even after you
create a new one. To restrict direct access too, use a server password.

### Voice chat on Original 1.3

Turn on **Voice chat** before starting the server. Players need Original 1.3
to talk. CoD2x keeps voice chat off.

Choose a microphone in **Settings › General** before starting the game.
**System default** follows changes to your computer’s input. If you choose a
specific microphone and unplug it, the game waits for it to return. **Off**
lets you listen without using a microphone.

### Letting players in from the internet

People on your network join with the address the Hosting page shows. For
anyone else, your router has to pass the server's UDP port (28960 unless you
changed it) to this Mac:

1. In your router's settings, add a port forward (sometimes "virtual server")
   for UDP 28960 to this Mac's address on your network, the one the Hosting
   page shows under "On your network".
2. When macOS asks whether CoD2 Unbound's server may accept incoming
   connections, allow it.
3. Choose "The Internet" under "Who can join". While the server's page is open,
   CoD2 Unbound looks for it in the public list and says when it was seen
   there. That proves that the list reached your server, not that every friend
   can: ask one to try.
4. Give players the join code or the address that the page shows under "Over
   the internet". A join code is the address in a short form.

Keep the Mac awake while the server runs. The admin password travels
unencrypted, as it always has in this game: use one you use nowhere else.

## Build and data layout

Build on Apple Silicon with the project's existing development dependencies:

```sh
cmake -S . -B build-macos -DCOD2_X64=ON -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build-macos --target cod2_macos_ded --parallel 3
```

Use your own licensed PC game data, patched to 1.3. The repository and server
package contain no game data. Keep the data separate from writable server files:

```text
/Users/you/Games/CoD2/main/iw_00.iwd ... iw_15.iwd   owned data, read-only
~/Library/Application Support/CoD2 Unbound Server/
  main/server.cfg                                 private configuration
  main/games_mp.log                               game log
  logs/console.log                                launchd stdout/stderr
  user/                                          private preference home
```

A foreground example, with quoted path values retained for the engine parser:

```sh
build-macos/cod2_macos_ded \
  +set fs_basepath '"/Users/you/Games/CoD2"' \
  +set fs_homepath '"/Users/you/Library/Application Support/CoD2 Unbound Server"' \
  +set net_ip 127.0.0.1 +set net_port 28960 +set dedicated 1 \
  +exec server.cfg +map mp_toujane
```

Copy `scripts/server/server.cfg` into the writable `main/` first. Enter `quit`
for a normal exit. SIGTERM and SIGINT request the same shutdown on the engine
thread. Launch without a display service; the dedicated executable has no GPU
or sound initialization. Physical display removal has not been tested here.

### Linux x86-64 server check

Use GCC and G++ 14, CMake, Python 3 and the zlib development files.
From the repository root, set `GAME` to your own 1.3 game folder containing
`main/`. Choose a new output directory for each run.

```sh
CC=gcc-14 CXX=g++-14 cmake -S . -B build-linux -DCOD2_X64=ON
cmake --build build-linux --target cod2_lnxded --parallel 3
python3 -B tests/linux/server.py build-linux/cod2_lnxded \
  --data "$GAME" --output output/linux-server-check
```

For CoD2x, install the libcurl development files, use a separate build
directory and add `-DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1` when configuring.

The test starts the server with a private home on 127.0.0.1, port 29707
by default. It checks the server's reply on Toujane, switches to Carentan
through the console, checks the reply again and requests a normal shutdown.
It keeps the console log in the output directory. Missing game data gives
exit code 77.

## User launchd service

Keep the checkout/helper at a stable absolute path. Install as the account that
will own the server; the default is a user agent and requires that user's login
session to exist. Locking the screen is supported. Logging out ends that agent's
session. Installation writes definitions but does not start the server.

```sh
scripts/server/cod2-unbound-server install \
  --binary "$PWD/build-macos/cod2_macos_ded" \
  --data "$HOME/Games/CoD2" --bind 0.0.0.0 --port 28960
# Edit ~/Library/Application Support/CoD2 Unbound Server/main/server.cfg
scripts/server/cod2-unbound-server start
scripts/server/cod2-unbound-server status
scripts/server/cod2-unbound-server logs
scripts/server/cod2-unbound-server stop
```

The helper creates private files (`umask 077`), preserves an existing config,
and stores the service in `~/Library/LaunchAgents/`. `uninstall` stops its own
jobs and removes their definitions; it keeps configuration and logs. For several
servers, set distinct `COD2_SERVER_HOME` and `COD2_SERVER_LABEL`, with distinct
UDP ports. `COD2_SERVER_AGENT_DIR` is useful for testing definitions in isolation.
Use the same overrides for every helper command.

A nonzero exit or crash restarts after launchd's ten-second throttle. `quit`
exits successfully and stays stopped until `start` or the next login. `stop`
unloads the job. Resource limits are 2,048 soft / 4,096 hard open files and no
core dumps; these are not a memory quota. An hourly companion job rotates console
and game logs at 10 MiB, keeping five copies. Rotation copies then truncates the
existing inode, so open engine/launchd descriptors continue writing. A write
concurrent with copy/truncate can be lost, and logs can exceed the threshold
between hourly runs. `rotate` performs the same check immediately.

For a Mac cloud host or startup without user login, the separate
`scripts/server/com.cod2unbound.daemon.plist` is an administrator
edited template. Substitute every placeholder, create owned writable directories,
set `UserName` to a dedicated non-root account, retain literal quotes around
engine path values containing spaces, and install a root-owned,
non-writable-by-others plist in `/Library/LaunchDaemons/`. Bootstrap into `system`
and use that domain for status/bootout. The user helper deliberately operates
only in `gui/<uid>`. Arrange an equivalent log-rotation job for the daemon.
The daemon template has not been exercised on this host.

Apple documents the job model in [Creating launchd jobs](https://developer.apple.com/library/archive/documentation/MacOSX/Conceptual/BPSystemStartup/Chapters/CreatingLaunchdJobs.html)
and the keys in [launchd.plist(5)](https://github.com/apple-oss-distributions/launchd/blob/main/man/launchd.plist.5).

## Network and configuration

Use `net_ip 127.0.0.1` for loopback tests or an interface address for a specific
LAN. `0.0.0.0` binds all IPv4 interfaces. The game/query/rcon socket uses UDP
28960 by default; each instance needs its own port. Check the address with
`lsof -nP -a -p <server-pid> -iUDP`. Clients connect with
`connect <server-address>:28960`. The listen address is a startup setting.

On macOS, allow incoming connections for the actual dedicated executable when
the application firewall prompts. In System Settings → Network → Firewall →
Options, add/allow the executable as needed; do not disable the whole firewall.
Apple describes the controls in [Allow incoming connections](https://support.apple.com/en-gb/guide/mac-help/mh34041/26/mac/26).

The game can also ask to accept incoming connections on your Mac. If you choose
**Deny** for the game, **Join Game → Local** can stay empty because the firewall
blocks replies to the search. Favorites and connecting by address still work.
You can allow incoming connections for the game in the same firewall options.

For routed LANs/cloud machines, allow the selected UDP port in the host/network
firewall and restrict who can reach rcon.

**What was tested against hostile packets.** For 0.3.1 the code that reads
what a stranger can send a listed server was fuzzed under the address and
undefined-behaviour sanitizers, 30 minutes for each of five targets on each
game version, with no crash:

- connectionless packets (`getstatus`, `getinfo`, `rcon` and the rest of
  that dispatcher);
- the challenge request, the connect request and the key server's reply;
- the packet channel and its fragment reassembly;
- a connected player's messages: client commands, userinfo, the download
  commands and both move packets;
- the message reader (delta decoding) and the command tokeniser.

That is evidence, not a guarantee, and it does not cover the game scripts, map
and mod files, or HTTP downloads. The engine is from 2005 and has had no
security audit ([SECURITY.md](../SECURITY.md)). A server for friends on a
trusted network or a VPN remains the safer choice; if you list one publicly,
set a strong rcon password or none, and run it under an account that holds
nothing you care about. Keep `sv_allowDownload 0` unless the server has custom
maps or a mod that players download from it: then the server sends only the
archives it has loaded and lists, never its config or the game's own archives,
and a web address takes that traffic off the game server
([Custom maps and mods](#custom-maps-and-mods)).

Recommended baseline: `sv_fps 20`, eight slots, `sv_maxRate 25000`, `sv_pure 1`,
`sv_allowDownload 0` (1 on a server with custom files players download), `sv_punkbuster 0`. The rate setting limits non-LAN clients'
bytes per second; zero means no server cap. Stock 1.3's LAN send path bypasses
this throttle, so loopback testing does not establish WAN bandwidth enforcement. Keep the stock IWD set identical on
clients and server. Pure validation compares protocol checksums of IWD contents,
not a SHA-256 digest of the ZIP file. The runtime accepts higher `sv_fps` values
(10–1000 is the registered range), but higher rates need live validation with
your player count and should not be assumed faster or stable.

Set `rcon_password` in the private config; an empty password disables rcon.
In a connected client's console, set the matching password, then use
`rcon status`, `rcon map_restart` or `rcon map_rotate`. The stock rcon protocol
carries the password over UDP without transport encryption. Keep it on a trusted
network/VPN and use a password distinct from your account credentials.

Public listing is off by default (`dedicated 1`). `install --public` selects
`dedicated 2`; `sv_master1` through `sv_master5` select endpoints, and empty
entries disable endpoints. The example keeps the historical master name in
slot 1, but availability of that public service is not claimed. Tests use only
a private loopback master receiver. Public mode sends heartbeats every 180 seconds,
status every 600 seconds, and a `flatline` heartbeat during shutdown. Status
includes server settings and the names, scores and pings of connected players.
To enable public listing, restart in public mode with the masters set.

## Keep the Mac awake and update

The screen can sleep or lock; the computer must remain awake to serve packets.
For a temporary session, `caffeinate -i -s -w <server-pid>` prevents idle sleep
and, on AC power, system sleep until that PID exits. Re-run it after a server
restart. Inspect `pmset -g` before changing persistent settings. If an
administrator chooses `sudo pmset -c sleep 0` for an always-on AC host, record
the old value and restore it when the machine returns to normal use. These
commands are described by the installed `man caffeinate` and `man pmset`.
No power settings are changed by the helper. Prefer wired networking and monitor
host availability separately from the launchd process status.

Stop the service, build/install the new dedicated binary at the same path, then
start it and inspect the logs and `getstatus` before clients reconnect. Keep
configuration and licensed data out of binary updates. To change install paths,
stop and uninstall, then reinstall with the new paths; configuration is preserved.

## CoD2x servers

Add `-DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1` to the configure line, in its own
build directory, and the same target is a CoD2x 1.4.6.8 server: it is listed
under protocol 120 and has CoD2x's bans and hardware IDs, wallbang settings,
zPAM selection, the match service, and web requests and WebSocket connections
for scripts. It keeps its settings in `main/config_mp_server.cfg` and its log
in `main/console_mp_server.log`.

A CoD2x server talks to the CoD2x project's servers, as CoD2x's own server
does:

- A public server (`dedicated 2`) reports to `cod2master.activision.com` and
  `master.cod2x.me` (`sv_master1` to `sv_master3`).
- With `sv_update` on, the default, a listed server asks `master.cod2x.me`
  whether a newer CoD2x or zPAM exists when a map starts and every 30 to 35
  minutes, over HTTPS with a UDP fallback. Network-only servers skip these
  scheduled checks. The HTTPS request
  includes the CoD2x version, platform and installed zPAM version if present.
  The console reports when a newer CoD2x version is available. The Mac server
  identifies itself to the service as CoD2x’s Linux server.
- With `sv_updateZpam` on, the default, a listed server with zPAM and web
  downloads set up fetches and verifies newer zPAM archives. It saves the
  archives and `zpam.json` in its own `fs_homepath/main` and uses them at a
  map change. Give a hand-started server a writable home separate from the
  game folder. Hosting sets a separate home for each server.

Set both `sv_update 0` and `sv_updateZpam 0` to stop these update checks. These
features were tested against stand-ins on a Mac, not against the CoD2x
project's servers, and the server has not hosted a public match.

A separate `scripts/server/package-server.sh [binary] [output-directory]` makes
a local server tarball and SHA-256 sidecar. It includes the native binary,
service templates/helper, config, guide and license, with no game data or shaders.
It rejects non-arm64 binaries and direct non-system library dependencies.
Signing/notarization and release publication remain release-operator tasks.
