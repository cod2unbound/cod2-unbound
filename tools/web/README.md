# Testing multiplayer in a browser

Serve the Emscripten output directory on localhost. The launcher, JavaScript,
Wasm, stylesheet and map image must come from the same build. Choose a licensed
installation containing the multiplayer IWD archives.

Deploy each edition’s `cod2.html`, `cod2-build.txt`, `cod2.js` and `cod2.wasm`
together. The build records the two SHA-256 digests on the game page and in
the text file. The page checks the record and both downloads before starting
the game. The page and its workers use the same verified script. Allow blob
scripts and workers when configuring a content security policy. A tab returning
to the foreground checks for a newer build at most once a minute. It leaves a
running match alone.

The standard build does not require WebAssembly SIMD. In six short
Chrome 156 runs of an 88-frame Original DX9 replay on an Apple silicon Mac,
the standard build reached a median of 145.0 fps and the `-msimd128` build
reached 145.5 fps. The ranges overlapped and the SIMD module was 87,435
bytes larger. Both builds produced the same image at the sampled frame.
Keep the standard build compatible with browsers without SIMD. A future
release that requires SIMD should check support before downloading the
engine and explain the requirement to the player.

Browsers connect through a WebSocket relay. The relay lists approved UDP endpoints and forwards each packet to the address selected by the game. Install the Python
`aiohttp` package in a virtual environment. For a local
server listening on UDP port 28979 and a client served on port 18743, run

```sh
python tools/web/game_relay.py --server 127.0.0.1 --port 28979 --listen 18745 --origin http://127.0.0.1:18743
```

For a site where players choose their own game files, configure the browser
build with `-DCOD2_WEB_RELAY_PORTS=18745` and open the site root. The launcher
and game use that port on the page's hostname. Use the same setting for both
editions of a paired site. The default is empty. You can also supply a single
relay with `?relay=ws://127.0.0.1:18745/route` on a local page. An explicit
URL takes precedence, followed by the build setting and the archive manifest.

For several locations, give each relay a separate port on the same hostname
and pass up to four ports, for example `-DCOD2_WEB_RELAY_PORTS=8443,9443`.
On HTTPS, each port must serve HTTPS and WSS. Forward `/ping` alongside the
existing relay paths. It returns an empty HTTP 204 without querying any game
servers. Refresh compares the median of three round trips to each reachable
relay. Join reuses the selected route once, so the listing and the connection
use the same directory. Launching the game independently measures again.
No timing requests are needed with a single relay. Hosting still uses its
separate local control endpoint.

**Launch** opens the multiplayer menu. **Servers** → **Refresh Server List** checks
addresses on the relay’s directory. Select a reply and click **Join** to
start at that address. **Connect to Address** takes an address, a host name or
a join link and asks that one server. A refresh also asks favorites and recent
servers that are on no list. The launcher filters by the edition in this build.
Its favorites belong to this site and are separate from in-game Favorites.
A server appears in Recent after an active remote match. Quit returns to Home.

To start directly without the launcher, open `http://127.0.0.1:18743/cod2.html?relay=ws://127.0.0.1:18745/route`, or configure the relay URL in the hosted manifest. Once the assets
and renderer are ready, the engine opens its multiplayer main menu.
Use **Join Game**, choose **Internet**, then **Refresh List**. Repeat
`--list-server HOST:PORT` to include additional servers. Use `--master HOST:PORT`
to discover public IPv4 servers from an operator-selected UDP master.
The relay queries protocols 118 and 120 separately. If a master stays silent
or the last packet is lost, the relay retains previously listed servers for
up to 60 seconds from their last observation. A partial response updates
only the addresses it contains. A complete reply replaces that protocol’s
listing immediately, even when empty. Run the loopback tests with
`python3 -B -m unittest tools.tests.test_web_directory`.

The launcher and in-game browser can use recent server replies in
`/servers?details=1`. The initial ping adds the relay’s measured server
ping to the time taken to reach the relay and back. Forward the response
headers `X-CoD2-Directory-Ms` and `Access-Control-Expose-Headers` so clients
can subtract time spent preparing the list. Older relays include that wait
in the initial estimate. Live replies still use the full measured round trip.

A relay with masters asks the listed servers once for everybody who has the
launcher's server list open. `/servers?details=1&launcher=1` starts this, and
it ends 60 seconds after the last such request. The page asks for the list only
while somebody can see it. At most 60 questions go out in a second and 10 to
one address. Each server gets `getstatus`, because only that reply names the
edition. Those with reserved slots then get `getinfo` for their public places,
and those that stayed silent a second try. A status reply also names the
players. The relay only counts those lines: it keeps no name and no score and
passes none on. It keeps the public fields for 45 seconds.

The page asks again with `since=` and the last `X-CoD2-Directory-Mark` for the
rows that are new. `X-CoD2-Directory-Left` has two numbers: servers that can
still answer their first question, and rows that can still gain something. The
refresh ends when the first is 0. With 560 servers that takes 11 seconds, and
well under a second for the next person. The page itself asks only saved
servers and the selected one, for their players. Join asks the server first. A
relay that sends no such numbers leaves all questions to the page.

A gateway operator can opt into `--warm-directory` to keep the short replies
ready before a player opens the server list. The gateway sends game info
requests while it runs, even with no players connected. Leave it off for
a player's local relay. It uses only the approved directory entries and
keeps public info fields for 45 seconds. This sweep requests no player rosters.
It replaces the one for open lists. The site's own start command leaves it
off: other people's servers would be asked day and night with nobody there.

A master sends its list as several packets of up to 111 servers. Each but the
last ends with `\EOT`, which ends only the packet. `\EOF` ends the list. The
gateway reads until then and a quarter of a second longer, because packets can
overtake each other. A list without its end adds servers and withdraws none.

The gateway refreshes the master list every 15 seconds independently
of game info requests. During a lookup it can serve the previous nonempty
list for up to two extra seconds, subject to the 60-second address limit.
On startup the gateway can ask configured servers and servers from
complete master replies for details while it waits for the other replies.
Only the merged list is published. The first lookup still has to finish
before the list is available.

The gateway starts another game info pass after 12 seconds or when the previous
pass finishes, whichever is later. It sends at most 60 requests per
second and 10 to one address, and spreads servers of one address over the
list. One lost reply empties no row of a list of 1000 servers. A newly
started gateway can have partial coverage. Missing or expired details follow
the ordinary in-game ping path. Closing the gateway stops both tasks.

The launcher asks for info and status together on priority checks and
invitations. Once a full status reply arrives during a refresh, background
rows try status first. A complete roster and zero reserved slots can
supply the player count and public capacity directly. Private slots,
missing fields or a delayed response trigger a separate info request.
The launcher requests `/servers?details=1&launcher=1`. For 45 seconds the
relay can reuse public details from a complete status reply with no reserved
slots. It counts roster lines and discards their contents. Previews never
enable Join. The in-game list still receives only actual info replies so
that its native filters have the original fields. Run
`node --test tests/browser/launcher_servers.mjs` to check both paths.

While the relay opens, the browser queues up to 32 packets. If the queue is
full, a join challenge can replace the last queued server list or status
query. Run `node --test tests/browser/game_transport.mjs` to check the queue,
route failures, page exit and retries without a game key.

On page exit the game thread gets a chance to send its normal disconnect
over the original socket. The page closes the socket after the frame, or
after two seconds if the worker stalls. A browser can destroy the worker
before that frame runs. Only a separate server observing a joined client
leave can confirm that the player slot was released.

A closed tab, a crash or a lost line would therefore leave the player standing
on the server until its `sv_timeout`. So the game writes its goodbye ahead of
time (`src/web/goodbye.c`) and leaves it with the relay under an address that
nobody has: a new one every second, and at once after another command or a new
map. The relay keeps the last one for each route. When the route ends, also
because the relay itself stops, it sends that packet three times, unchanged, to
the server that let this player in and to no other. When the line only broke,
the packet waits as described below. The relay never writes or changes one. The game takes it back when it says goodbye itself; joining another server
or the end of a match on this relay ends it too. While the next map loads the
game writes none, so a tab closed then still leaves its player behind.

A line that breaks for a moment does not end the match. A player whom a server
let in gets a secret word on the route, `{"place": word}`. When the connection
ends without a close frame, the relay keeps the UDP port that the server knows
for 30 seconds (`RETURN_TIME`). The page opens a new connection, sends
`return word` first and plays on from the same port, so any server sees only a
gap. It is the same for every server and for matches hosted here. A page that
closes sends a close frame, and its player leaves at once. A browser can keep a
page that is left with the Back button, stopped and with its connection open, so
the page also says `leave word` in a `POST` to `/route` as it goes. A crashed tab and a
line that stays away end after the 30 seconds.

A browser can take half a minute to notice a dead line. So a page that has
heard nothing for 2.5 seconds sends `here`, and the relay answers
`{"here": true}`. Without an answer in the same time it comes back on a new
connection. The old one is closed only afterwards. A word that is unknown or too
late closes the route with 4003, and one for a match that has ended with the
code that says why. At most 64 ports wait at a time, and two for one home. What
the server sends meanwhile is thrown away. Nothing about a player is kept beyond
that. `/counts` says how many places waited, came back and ran out.

`tests/browser/goodbye.c` compares the packets of a match with and without it,
byte for byte, and lets the engine's own server code read each goodbye. The
command to build it is at its top. `tests/browser/voice_transport.py` checks
the relay's part.

The addressed relay sends game packets only to an exact address and port
in its directory, or with `--any-server` to
[any public server that answered it](#let-players-join-any-public-server).
The fixed route uses the configured server. Each game
connection has a one-second budget of 400 outgoing packets and 256 KiB,
including up to 32 connectionless packets for queries, joins and voice.
The game payload limit is 2,048 bytes. The relay allows eight simultaneous
WebSockets per peer address and 128 overall across its game, host and
authorization routes.

Voice uses the same server list and outgoing packet limits as the rest of
the game. The addressed relay accepts larger replies from contacted servers
when the complete payload is a batch of up to 40 voice frames. Run
`python3 -B tests/browser/voice_transport.py` with the relay environment
to check the directory and fixed-server paths through WebSockets and UDP
on loopback. The test uses synthetic frames and needs no game key or audio device.

Enter the player’s own key in **Multiplayer Options → Enter Key Code**. The browser
stores it with AES-GCM and a non-extractable IndexedDB key. The same menu has
**Forget my key**. Authorization sends the key through the configured relay to
the retail authorization service. The game server receives a digest. A local
relay supports the exchange on loopback. A shared operator can opt in with
`--forward-authorization` behind a same-host WSS endpoint and an HTTPS client
origin. The relay forwards the UDP exchange to `cod2master.activision.com:20700`.

### Joining servers with custom maps and mods

You can select a server before installing its map or mod. Both Original 1.3
and CoD2x enable downloads by default. The server must offer the files
through the game connection or a working HTTP(S) download host.

If a join skips a missing file, check **Allow Downloading** in the base game.

1. Quit the modded game. Choose **Launch** on the launcher to open the
   main menu without joining a server.
2. Open **Multiplayer Options**, set **Allow Downloading** to **Yes** and
   go back. If you also disabled web downloads, enter `/cl_wwwDownload 1`
   in the main menu console. The console equivalent of **Allow Downloading**
   is `/cl_allowDownload 1`.
3. Quit normally to save the profile, then select the server and join again.

Original 1.3 can save changes made during a modded match to that mod's
profile. The next launch still starts with the base profile, so turning
downloads on only inside the match can leave them off on the next join.
CoD2x saves the active player's setting in the base profile in both cases.

If a server sends a malformed web address for a requested archive, the
browser rejects the address and asks the game server to send the file
directly. This works only if the server offers game downloads.

If the server does not start the first file or a later file within 15
seconds, the browser reconnects once. It keeps completed files. A second
unanswered request returns you to the menu with the file name. This timer
does not interrupt a file already transferring or a web redirect. When the
web address fails and the game server never sends the file itself either,
the browser waits the same 15 seconds, reconnects once and then ends the
join.
If a round restarts during a transfer and the server keeps sending fresh
game updates without acknowledging the next file request, the browser
reconnects after three seconds. The first file keeps the normal timeout.

If the map changes as the final file arrives, the browser waits for the
server to acknowledge the completed download before loading the new map.
If a round restarts during a download and the server keeps sending current
snapshots without acknowledging completion, the browser reconnects after
three seconds. The usual wait for a missing game state is 15 seconds.

Some servers disconnect you while a separate site sends a map or mod.
If that site is unavailable, returns a missing file error or sends the
wrong version, the browser can reconnect once to request the file from
the game server. The retry applies only to the next matching server and
file within 60 seconds. It keeps both download preferences unchanged.
The server must offer the file itself. Cancelling a download, running
out of storage, an access denial or a rate limit will not start this retry.

If you still need to try the game connection manually, leave **Allow
Downloading** on. In the console, enter `/cl_wwwDownload 0` and then
`/reconnect`. Restore web downloads with `/cl_wwwDownload 1` after the
attempt if they were enabled before.

For a fixed server, pass
`--download-base` with the server’s advertised HTTP(S) IWD directory and its
trailing slash. The relay streams archives from that directory to browsers
when the file host does not supply cross-origin headers. A remote
HTTPS deployment needs a same-host WSS endpoint forwarding to the relay.

For a local player using the Internet directory, use `--public-downloads`
with `--master` and an exact loopback origin (aiohttp 3.12 or newer).
This option works on the addressed route for both Original and CoD2x.
After a listed server accepts a connection, the game can request custom
maps and mods from different public HTTP(S) hosts, including the CoD2x
zPAM service. The file host may specify its own port. Names with clan
tags or punctuation such as `~[league]!.iwd` work in both the directory
and fixed-base modes. Each redirect must still name an IWD. The relay
checks the actual socket destination, sends no cookies and preserves range
requests. On macOS a launcher can run `archive_worker` separately from
the UDP relay. Pass its Unix socket in a private session directory as
`archive_socket` when calling `run`. Only the relay handles game traffic.
The player’s download settings and the normal in-game UDP
transfer still apply. Keep using `--download-base` for a fixed directory
or a shared relay. Run `python3 -B tests/browser/server_downloads.py`
in the relay environment for a local transfer test.

#### Pass on the files that a joined server names

A shared relay can serve players on servers with their own maps and mods. Start
it with `--server-downloads`, with or without `--any-server`. It is off by
default and is no general proxy: the relay reads the web address in the
message the server sends to that player, so a changed page cannot name
another one.

| Rule | Reason |
| --- | --- |
| Only the exact address that the server a person is joining named, for 30 minutes | Nobody picks what the relay fetches |
| Only names ending in `.iwd` and only data that starts as a ZIP archive | No web pages, no other files |
| At most the size that the server named, and never over 2 GiB | A file host cannot send without end |
| Two files at once and 4 GiB for each person, then 1 MiB a second, 16 files in all | Several large mods in a row, no mirror for everybody |
| One look at a new address a second, 10 at once | Guessing addresses is slow |
| Internet addresses only, ports 80, 443 and from 1024, not the relay's own | No reach into a private network |
| Every redirect is checked by the same rules | A file host cannot send the relay elsewhere |

The file passes through and is never stored. The file host sees the relay's
address and the game's name for its downloader, with no cookies and nothing
about the player. A server whose message does not fit into one packet, or one
that names no web address, sends its files over the game connection as before.

#### Pass on a player's own copy from Steam

Steam answers no web page of another site, so setup's download from Steam goes
through the relay. Start it with `--steam-downloads 2` for two at once. It is off
by default, and the page asks `/steam/ready` and offers nothing without an answer.
The page also has a switch of its own, `steamDownload` in
`src/web/launcher/src/lib/features.ts`, which is on. The site still has to enable the relay.

The player scans a code with the Steam app. The page seals the sign-in with a key
that only it and Steam have (`src/core/steam-channel.ts`), so the relay carries it
and cannot read it. A connection that isn't sealed is ended. The page signs out
before it asks for the first file. The files come as the pieces that Steam keeps:
only Steam gives the page the key to them, for an account that owns the game, and
the page checks every piece. `steam_relay.py` holds all of it.

| Rule | Reason |
| --- | --- |
| Only the parts of Call of Duty 2, by number, and names of 40 hexadecimal digits | The page names no address and no other game |
| Only servers in Steam's own public lists, at public addresses, files only from `steamcontent.com` | No reach anywhere else |
| Files only for a page that has a place, which it gets with the sign-in connection | No open mirror |
| One download for each person, `--steam-downloads` in all, 6 GiB and then 4 GiB a day | A whole copy and what a second try repeats, no mirror |
| `--steam-rate` megabytes a second for all together, 20 by default, and no new download while the relay is busy | Game packets come first |
| A sign-in connection ends after 15 minutes, 256 KB up or 16 MB down | It is no way to use Steam for anything else |

Nothing is stored or logged. `check` shows how many sign-ins and files there were,
as numbers only. Run `python3 -B tests/browser/steam_relay.py` for the relay and
`node --test tests/browser/launcher_core_steam.mjs` for the page's side. Both use
a stand-in for Steam on loopback (`--steam-stand-in`).

#### Pass on the files of a match that a browser hosts

With `--server-downloads` and `--browser-matches`, a match gets an address of its
own on the site, `/match/files/` and a random word. The host's page names its
archives and their sizes, and the host's game sends players there who lack one,
as any server names its web host. For each download the relay asks the page for
the file over a second connection (`/match/send`), in pieces of 8 KB, and hands
every piece on. A player in a browser asks for it at `/archive` as for the files
of any other server. When anything fails, the game takes the file from the match
itself, as after any failed web download. `match_files.py` holds all of it.

| Rule | Reason |
| --- | --- |
| Only while the match is open, and only for an address that is playing on it or on its way in | No file host for anybody else |
| Only names on the page's list: one folder, a name ending in `.iwd`, up to 64 files of up to 512 MB | Nothing else of the host's computer |
| Never `iw_NN.iwd`, `localized_*.iwd` or a file with the exact size of one of the game's own archives | Every player has them, and they are nobody's to hand on |
| The first bytes are those of a ZIP archive, and the size is exactly the one named | No web page, no endless file |
| Sent as a plain attachment that no browser opens and no other site can read. A request from a browser at that address is refused | A stranger's bytes leave from the site's address |
| At most 1 MB a second for each match, 6 MB for all together and a quarter of that while the relay is busy | Game packets come first |
| Eight at once for each match, two for each person, 16 in all, within a person's 4 GiB | As for other servers' files |

The host's line carries the match too. The relay measures how long each piece
takes from the question to its arrival. Four pieces in a row that take 20 ms
longer than on an empty line mean that packets queue there, and the relay asks
more slowly (`Line`). Every 20 seconds it looks afresh how long an empty line
takes. The relay writes nothing down: no file, no name, only how many downloads
ended in which way (`downloads` in `/counts`).

WasmFS keeps incomplete HTTP downloads with a strong ETag and a known
length in a private OPFS directory. The server address, port and original
URL identify a partial file. Another server can install an archive with
the same name without losing the first server’s download progress.
The shared player home lock covers this directory. The cache holds up to
64 partial files and 512 MiB of payload. Oldest partial files go first.
This cache never evicts installed files, profiles or stock archives.
Players can separately [limit installed server downloads](../../src/web/launcher/README.md#review-downloaded-maps-and-mods)
in the launcher. Automatic cleanup of installed files is off by default.
Larger downloads and responses without a strong validator start fresh on
the next visit.

### Let players join any public server

Without further options the relay carries packets only to servers on its
directory. Add `--any-server` to let players join any public server by address
or host name, as the desktop launchers do.

```sh
python tools/web/game_relay.py --master cod2master.activision.com:20710 --any-server --listen 18745 --origin http://127.0.0.1:18743
```

The page sends one address or name in the body of `POST /servers`, so it
appears in no address bar, link or access log. Without a port, 28960 is used.
The relay looks names up itself, asks the server for its public information and
answers with the numeric address and one result.

| Result | Meaning |
| --- | --- |
| `listed` | The directory names it, or it is a match hosted on this relay |
| `answered` | It is on no list and answered just now |
| `silent` | No game server answered |
| `network` | The address belongs to a private or reserved range |
| `name` | The name leads nowhere |
| `invalid` | Not an address |
| `busy` | A limit below was reached |
| `port` | No game server uses this port, or the relay lists other ports of this address only |
| `address` | The relay runs without `--any-server` and does not list it |

| Limit | Why |
| --- | --- |
| Private, loopback, link-local, multicast and reserved ranges are refused, also after a lookup | A page must not reach into other networks |
| Ports below 1024 are refused | Name, time and router services live there, and no game server |
| The relay machine's own addresses are refused, unless the directory or a match on this relay names them | Such packets would not pass its firewall |
| Before a server answered, only the relay's own `getinfo` goes there, at most twice per question | No player can send anything to somebody who runs no game server |
| The question carries a random word, and only a reply from that address with that word counts | Nobody can answer for somebody else |
| A closed port, a refusal and silence give the same result after the same time | The relay finds game servers and nothing else |
| The relay repeats its question every 30 seconds while somebody plays, and stops carrying packets two minutes after the last answer | An address that no longer runs a server gets no traffic |
| 40 new servers a minute for each person | Enough for thirty recent servers, useless for a scan |
| One question a second to one address, 30 at once, and 30 a second in all | Many players together cannot bother anybody |
| 1,000 packets and 256 KB a second for each person over all connections, listed servers included | Eight players behind one address, no more |

A person is one IPv4 address or one IPv6 /64 network. After the answer the same
short list of messages applies as for listed servers: game packets, voice,
`getinfo`, `getstatus`, `getchallenge` and `connect`. `rcon` never passes. The
HTTPS proxy needs no further route. Earlier relays answer `POST /servers` with
405, and the page then falls back to the directory.

#### A full site says so

One relay uses one processor. `--connections` limits the sockets of all players
together, 128 without the option. A player holds one, and a second for some
seconds at each key check. Guests of a hosted match who play without a browser
hold none, so `--busy-at 70` also closes the door while the relay uses 70
percent of its processor. Then `POST /servers` answers `full`, the launcher
says so before the game loads, and a page that wants to host hears that no
place is left. Whoever is connected plays on, key checks included.

`python -B tests/browser/relay_load.py` measures what a machine carries, on
loopback alone, with players that send 60 packets a second and get 20
snapshots. Run it on the machine that will serve the site. On an Apple M6 one
relay carried 500 players with 99 of 100 packets within 12 milliseconds. At 600
it got slow. A match of twelve hosted by a browser costs about as much as 20 to
30 players on servers, because its packets pass the relay twice.

#### CoD2x servers know a browser player by an ID of the CD key

A CoD2x server makes its bans from the player's `cl_hwid2`. A page cannot read
a computer's serial numbers, so in the browser this ID is worked out from the
CD key: `c0d2eb`, then 26 digits of a SHA-256 over the key. The same key gives
the same ID in every browser. The start is a mark, so an admin can see a
browser player and turn them away.

A public relay works the ID out itself, from the key in the player's own
authorization packet, and holds back a connection request to a CoD2x server
with another ID, two IDs or none. The player gets a sentence in the game. The
request of an Original 1.3 player has no such ID. There the
[question before it](#the-original-game-knows-a-player-by-the-key) is checked
instead. The key is read in memory and never kept or logged. Its ID, kept with
the key's hash, is good for 15 minutes after the game last showed the key, and
the relay forgets it at most twelve hours after that, whether or not anybody
else comes. It looks once a minute (`FORGET_INTERVAL`). One address can show six
keys, then one more every two hours; a key shown before does not count again.
The check goes by address, so somebody in the same home can join with the ID of
another player there. And it holds only for players who come through this relay.
On a server outside the browser, a changed game on a computer can send a browser
player's ID, mark included, and a ban for it hits that player. In a match hosted
here the relay takes an ID with the mark from nowhere else.
The key server answers the game server and not the relay, so the relay cannot
see a made-up key. Without this limit somebody could type new ones all day and
be a new player each time. A relay on `127.0.0.1` does not check.

#### The original game knows a player by the key

The original game asks a server to let it in with a hash of its CD key, and
shows the key itself to the key server. The game server passes the hash on. The
key server goes by the address and the hash together, and answers with a number
that belongs to the key. Kicks and bans go by that number. All browser players
have the relay's address, and still a ban meets one of them alone.

That holds only while nobody asks as somebody else. Asked with another player's
hash, or with none, the key server would give the number of another key that was
shown from the relay's address. So a public relay passes such a question on only
with the hash of a key that this person showed, to every server. It works the
hash out itself, and a packet that shows a key by another key's hash goes
nowhere. Whoever asks otherwise gets a sentence in the game. A relay on
`127.0.0.1` does not check.

The question waits until the key has gone out. The two travel on separate
connections, and a question that came first would be refused: the game then
waits two seconds before it tries again. It never waits for the key server's
own answer.

It is not known whether the key server keeps several keys of one address side by
side, or only the last one. In the second case somebody who joins at the same
moment could have a player refused who did nothing wrong. So the relay
gives whoever was refused one more try during which no other key goes out, for
one second at most. `key_turns` in the relay's numbers counts how those ended:
`let_in` means that the key was good and another one had been in its way,
`refused` that the key server does not want this key. Then nobody waits for it
again.

In a match hosted here the relay puts a number of its own for the player's key
in the place of the key server's, when that says yes. Its no is never changed.
While the key server is silent, nobody new is let in for up to 20 minutes after
its last word. After that a player is let in without a number, as on the Mac,
and a ban does not catch them.

The relay knows a player by address. Give the site an IPv4 address only, or
a browser could open one connection over IPv4 and the next over IPv6 and be
taken for two people.

### Host a stock multiplayer match

A browser can run the game server and play in the match. The relay binds
a UDP port for incoming players. For a loopback match with both the hosting
browser and a joining browser on the same machine, run

```sh
python tools/web/game_relay.py --host-port 28991 --server 127.0.0.1 --port 28991 --listen 18745 --origin http://127.0.0.1:18743
```

Use `--host-relay ws://127.0.0.1:18745/host` when provisioning, or open
`cod2.html?hostRelay=ws://127.0.0.1:18745/host`. Choose **Start New Server**
in the game, set the match rules there and start the match. Native peers
connect to the relay’s UDP port.
The game worker owns the hosting socket and handles addressed packets
directly when worker WebSockets are available. Other builds use the page.
Disconnecting from a game hosted through the in-game menu releases the UDP port.
When the browser saves a page for Back navigation, it can also freeze the
game worker before its socket closes. The page then notifies the local relay
with a match-specific POST to `/host`. The relay allows one second for final
packets before releasing the port. Switching tabs leaves the match running.
Update the local relay along with the page to enable this fallback.
For a LAN match, set `--host-bind` to the relay machine's LAN address and
use that address for joining players. Host control stays on loopback.

On a LAN, a native client can use the console command
`connect <relay-lan-ip>:<host-port>`. With the disk-backed build, a hidden
hosting tab continues processing native players' packets at the stock server
tick rate while the browser allows the page to run. Closing the host tab ends
the match. Internet players need a reachable UDP port on the relay.

### Let browsers host public matches

A shared relay behind an HTTPS proxy can give each browser host a public UDP
port. Everybody joins by that address, from a Mac, from Windows, with the
original 1.3 game or in a browser, where `index.html#join=ADDRESS` opens it.
There is no separate invitation. Anybody who has the address can try to join,
so a match for friends needs a password. The game still runs in the host's
browser and ends with that tab. The machine must hold the public IPv4 address
itself, not behind address translation, and its firewall must let the chosen
UDP ports in. Add these options to the shared relay, with your own address.

```sh
--browser-matches 198.51.100.1 --match-ports 28960-28991 --forward-authorization \
  --announce stock=cod2master.activision.com:20710 \
  --announce cod2x=cod2master.activision.com:20710 \
  --announce cod2x=master.cod2x.me:20710
```

The [HTTPS proxy](relay-proxy.md) must also pass `/match` and `/authorize`
to the relay. The game page offers to let others join only when
`/match` answers.

When the key server is silent, a match of the original game keeps new players
out for 20 minutes after its last word, and each of them for seven seconds, as
on the Mac. In a listed match only the key server's answers count as its word, while
on the Mac the queries of the master count too: here they come from the master's real
address, which the browser's game does not know. Players read "Awaiting challenge"
meanwhile. A CoD2x match lets them in after five seconds, on the Mac too. `/host`, for the home network, passes no key
question on, so it keeps nobody longer than five seconds, and players with a home
address do not wait at all. `python3 -B tests/browser/key_wait.py` checks these
times against the Mac's.

`--announce` names the masters that hear about a match when its host chose to
list it. Each edition has its own, and `--announce` can be repeated: a CoD2x
server reports to CoD2x's master as well as to the game's. Without it no match is ever reported.
Both editions can host. The relay, the game page and the launcher keep the same
list of them (`MATCH_EDITIONS`, `CoD2GameHost.editions` and `hostEngines`), and
the launcher starts each server with its own edition (`hostedGames`). The relay sends the server's
own heartbeat every three minutes from the match's port, asks the host's game
for its status every ten, and reports the end. `HEAD /match` returns the
editions that can be listed in `X-CoD2-Listing`. A host opens
`/match?edition=stock&listed=0|1` and receives the public address and
whether the match is listed as one JSON message. When a match ends, the relay
closes the route of its browser players with 4000 (the host stopped sharing),
4001 (the match ended) or 4002 (the host is gone).

A match of the original game lets nobody new in while the key server is silent,
for up to 20 minutes after its last word, as on the Mac. The relay sees the
questions of the host's game and the missing answers: `POST /servers?keys` with a
match's address in the body returns `{"keyServer": "silent"}` or
`{"keyServer": "answers"}`, and `{}` for a CoD2x match, for any other server and
where the relay passes no key questions on. It contacts nobody. A guest's page
asks after ten seconds without an answer from the server, then every two, and
says why on the starting card. The host's page asks every twelve seconds and says it in the panel.

| Limit | Why |
| --- | --- |
| Strangers may only send `getinfo`, `getstatus`, `getchallenge` and `connect` | Nothing else is meant for somebody who has not joined |
| `rcon` never passes, for players either | The host's page gives its commands to the game directly |
| An address is a player once it repeats a random word the relay sent it | A forged sender never sees the word, and neither does the host page |
| Before that, one packet for each that came, at most 10 KB at once and 2 KB/s for each address over all matches, 64 KB/s for a match | Forged questions cannot flood somebody else |
| 256 addresses in a match, and strangers never displace players | A crowd cannot fill the match's memory or push players out |
| 256 KB/s to each player and 2 MB/s for a match | A dishonest host page cannot use more than a full match needs |
| The host reaches only addresses that wrote to its port, never private or reserved ones | A page must not reach into other networks |
| Two matches for each person, and one port for each match | One person cannot take every port |

| All places for players are taken, or the relay is busy | The page hears that the site is full |

The word travels in the game's own `echo` message, which the original client
and CoD2x both answer. A single status reply is larger than its question. That is how every server
list works, so the limits bound the total and not that one reply. When a host
disappears, the relay tells the players, who would otherwise wait for a
timeout. A port that was just used is the last to be used again. Run
`python tests/browser/voice_transport.py` for the loopback checks. They use
stand-ins for the key server and the masters. The checks run in the
`web-relay-venv` environment: Python 3.12 with `aiohttp` 3.14.5.

### Servers saved in the launcher

Servers › Hosting keeps its list in the page's plain storage and each server's
passwords in the encrypted store. Maps and mods are copied into the browser's
own files under `hosting/`, apart from the installation and the player's
folder. A record in IndexedDB says which copy stands for which path, so a
change is complete or has not happened, a duplicated server shares its files,
and a copy that no record names is deleted.

Start and Play hands the server's settings, its files and its reach to the game
page through the encrypted store. The launch request carries only the name of
that entry, which can be read once. The game page puts links to the files and
the settings into `/server` in memory, names it `fs_cdpath`, and opens the match
as soon as the server runs. It holds the lock `cod2-hosting:<id>` until the
server ends, so a launcher in another tab knows where it runs. The last 2,000
lines of the console are kept as the server's log, without its password.

zPAM's releases are listed by its project on GitHub, which does not let another
site's page read the downloads. CoD2x's own menus and icons come from a release
there too. A relay with `--release-files` passes both on to the site's own pages:

| Address | Answer |
| --- | --- |
| `/release/zpam3`, `/release/zpam4` | The newest release for the original game or CoD2x: name, version, size, SHA-256 |
| `/release/zpam3/3.36` | That release, while it is the newest. 410 once there is another |
| `/release/cod2x-files` | The CoD2x release pinned in `tools/web/release_files.py`, as in `launcher/Core.swift` |

The relay asks for zPAM's list at most once an hour for all players, or again
five minutes after a failure, and keeps the last good answer in memory. It follows redirects to GitHub's file hosts
only, stores no file, and holds the last piece back until the SHA-256 is right.
A person downloads one file at a time, and all together four. The page checks
size and SHA-256 again. Without the option the page says that this site can't
pass the download on. Run `python tests/browser/release_files.py` for the
checks, which use a stand-in for GitHub on loopback.

### Host a LAN match with a paired site

Run the following on the host computer with Python 3.11 or later and
`aiohttp`. Replace the site directory with the output from `pair_site.py`,
the first address with this computer's LAN IPv4 address and the second
with the invited player's address. Repeat `--invite` for more players.

```sh
python tools/web/game_relay.py --host-site build/web/paired --host-bind 192.168.1.5 --host-port 28993 --invite 192.168.1.6 --listen 18791
```

Open the **Host** link on this computer, choose the edition, launch and
choose **Start New Server**. Select the local installation when prompted.
Once the map opens, give the invited player the printed `connect` line.
The page and controls stay on the host's loopback interface. The game
listens on the selected LAN address and accepts packets from the invited
addresses. Keep the tab and terminal open during play. Quit the game before
pressing Ctrl+C in the terminal.

### Join a LAN match from a second browser

On the guest computer, use Python 3.11 or later with `aiohttp`, an existing
paired site from `pair_site.py` and the player's own game installation.
Use the address and port from the host's `connect` line. For example, run
this from the project root on the guest computer.

```sh
python tools/web/game_relay.py --join-site build/web/paired --list-server 192.168.1.5:28993 --listen 18784
```

Replace `build/web/paired` with the paired site directory. The relay serves
both editions locally on the guest computer. Open **First run** in a new
browser profile to complete Setup. Once the host has a map open, use the
**Join** link in the same profile. It checks the host's edition and launches
that client. Keep the same listen port on future visits to retain the
browser's storage for this site. If you skipped the folder step in Setup,
choose your installation when the game asks for it. Select the directory
containing `main`.

**CoD2x** servers ask for an identity before they offer any downloads. It
comes from the guest's player key. To join with the Mac's own identity
instead, use the [local Mac helper](#local-cod2x-multiplayer-on-macos) on the
guest's own machine. Build it once as described below, then start the guest relay
with the same site, address and port and the additional option shown here.

```sh
python tools/web/game_relay.py --join-site build/web/paired --list-server 192.168.1.5:28993 --listen 18784 --local-cod2x-identity build/web/local-cod2x-identity
```

Original 1.3 does not require this option. The Mac check used the player's
CoD2x installation including `iw_CoD2x_01.iwd`. The second join reused the mod
files that the game downloaded on the first join.

The game can transfer missing maps and mods directly. If the host uses a
separate file service, pass its exact directory with `--download-base` as
described above. Keep the terminal open through the match, then quit the
game and press Ctrl+C in the terminal. Run `python tests/browser/test_lan_site.py`
to check the paired site with disposable files.

### Provision a site with game archives

On a provisioned site the game loads its archives when you launch it. Run this with Python 3.11 or newer, using an installation whose archives
you are authorized to serve. For example, on the loopback test host:

```sh
python3 tools/web/provision_host.py "/path/to/CoD2" build/web/release --relay ws://127.0.0.1:18745/game
```

Serve the resulting directory over HTTPS or loopback HTTP. Open `cod2.html`
on the origin allowed by the relay. The provisioner writes a manifest and
content-addressed copies of stock IWDs under `game-data/`. Original filenames
and contents are restored in the game's filesystem for stock pure checks.
Use the same command after an archive update or to repair a damaged copy
on the host. Clients verify new downloads by SHA-256 before caching. The
game still asks for the player's multiplayer key.

### Crash reports and CoD2x mod services

Browser releases leave out the desktop crash and error uploader. There
is no browser consent flow for those reports. Enabling a mod service
does not opt a player into diagnostic reporting. Match results belong
to the separate match service.

The release check rejects the native uploader in the compile commands.
It also checks the built HTML, JavaScript and wasm for the native error
and exception routes. The paired launcher checks the files it is about
to serve before installing the site directory. These checks cover known
destinations. A new reporting implementation would need its own disclosure,
consent and network checks.

The worker build supports the server script function `http_fetch`. A site
operator can allow a dedicated service origin by adding a tag inside the
`head` of the deployed CoD2x `cod2.html`. Use one tag per trusted origin.

```html
<meta name="cod2x-mod-service" content="https://match.example">
```

By default no service is enabled. Every hosted mod can send requests to
any path on an enabled origin. Use HTTPS or loopback HTTP. Requests omit
browser credentials and referrers and reject redirects. Browser CORS
rules apply, including preflight and which response headers scripts see.
Fetch normalizes header names and can report several connection failures
as `Failed to connect`. There are 16 concurrent slots. The 3 MiB limit
counts the exposed headers and decoded response body.

On normal shutdown the game allows up to one second for final script
callbacks and cancels outstanding requests. A vetoed restart leaves
requests active. Run `node --test tests/browser/cod2x_script_http.mjs`
to check the transport with in-memory responses.

For a hosted CoD2x league match, allow the exact match URL separately.
Use a dedicated endpoint on a trusted service. Leave this out to keep
league requests disabled.

```html
<meta name="cod2x-match-service" content="https://league.example/match/42">
```

The host runs `match create "https://league.example/match/42"` and
confirms the destination for that match. Only proceed with the players'
agreement. The league supplies the roster and maps. It can receive player
names and IDs, team data, mod results, cancellation reasons and server
shutdown errors. Use a canonical HTTPS URL or loopback HTTP, without
credentials, query or fragment. Keep secrets out of the URL and commands.
The same Fetch limits apply as above. An ordinary map change retains
the match. Ending it revokes permission for new requests. On shutdown
the server gives final match reports up to one second to finish.
Closing the tab can interrupt delivery.

The same build exposes `websocket_connect`, `websocket_sendText` and
`websocket_close`. WebSockets have a separate permission. Enable each
exact endpoint in the deployed page, including its path.

```html
<meta name="cod2x-mod-socket" content="wss://events.example/round">
```

Use a dedicated cookie-free service. The browser can attach cookies to
the handshake and every hosted mod can use an enabled endpoint. Allow
only the game site's Origin on that service. Use WSS or loopback WS.
The client also maps HTTPS and HTTP URLs to WSS and WS respectively
before comparing them to the configured endpoint. Requests with custom
handshake headers return -1. The browser handles control frames and
does not expose the native ping interval or pong timeout.

The host retains connections during a persistent round restart. It closes
them during full map changes and shutdown. Text messages reach the game
thread in order. Each connection buffers up to 256 events and 3 MiB of
text before disconnecting and retrying. Page departure and game abort
stop retries. Run `node --test tests/browser/cod2x_script_websocket.mjs`
for the transport checks.

### Build both editions

The stock release and the CoD2x protocol build use separate output directories.
With an activated Emscripten SDK, build each from the repository root:

```sh
emcmake cmake -S . -B build/web/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/web/release --parallel
emcmake cmake -S . -B build/web/cod2x-release -DCMAKE_BUILD_TYPE=Release -DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1
cmake --build build/web/cod2x-release --parallel
```

Configure both builds with `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON` to check the
compiled menu input, extended key labels, French number keys, edition-specific
chat, client and host voice routing, and both shadow command handlers. The check also matches the
1.3 drawing IDs for the server browser, game types, previews, key binding
status and recording meter. It checks input routing for the three clickable
selectors. Run it in the Emscripten environment and filesystem used to
configure the builds.

The check also builds each edition once more in a temporary folder, with the
same settings and one object file for each source. The linker then names every
call that does not fit its function. The release build would put a trap there
without a word, and the page would stop in the middle of a game.
It runs `tests/browser/call_types.py` for the narrower types that this linker
does not compare, and `tests/browser/start_values.py`, which names every value
that starts with something in the Mac's data files and with nothing in the
browser's.

```sh
python3 tools/web/check_release_input.py --stock build/web/release --cod2x build/web/cod2x-release
```

Original uses the game's push-to-talk binding while the page has focus
and pointer lock in an active voice-enabled match. Microphone permission
requires a secure context such as localhost. If the prompt takes focus,
return to the match and press the binding again. Release, focus loss,
leaving the match or quitting stops input. CoD2x keeps voice disabled.

Run the device-free voice tests with Node, Emscripten, its SDL2 port
and Python. The Node tests provide synthetic microphone data and check
the worklet, permission races and cleanup. The wasm32 fixture feeds
generated samples through the stock Speex encoder and checks the outgoing
voice packets in memory. A three-player server fixture checks the forwarded
payload, team and session rules, server mute, player preferences and local
echo. It runs in both editions with a simulated Original sender for CoD2x.
The fixture also checks all three mixer rates, a 512 Hz
received tone lasting 1.25 seconds, 64 talker slots, muting, the HUD timeout,
restart and output failure. These tests leave physical devices and the
network untouched. They do not prove browser permission or device behavior.

```sh
node --test --test-concurrency=1 tests/browser/voice_input.mjs tests/browser/fullscreen.mjs
python3 tests/browser/voice_playback.py build/web/voice-stock
python3 tests/browser/voice_playback.py build/web/voice-cod2x --cod2x
```

With Node available, run the entity event tests against each browser
configuration. These tests use the same compile database and need no game data.
The one-shot effect case checks the registered effect, its origin and both
orientation axes for two different rotations. It also checks invalid effect IDs.
The recurring effect case checks repeat timing and orientation. It separates
the camera from the predicted player to verify that the player determines
visibility and that an effect at the exact cutoff is culled. The host test
checks the delays stored on the effect entity, including rounding 62.5 ms
to 62 ms and 187.5 ms to 188 ms. For local sounds, the test switches between
snapshot slots and verifies the player number and origin passed to the mixer
for playback by name and by alias list.

```sh
python3 tests/browser/usercmds.py build/web/release
python3 tests/browser/usercmds.py build/web/cod2x-release
python3 tests/browser/entity_events.py build/web/release
python3 tests/browser/entity_events.py build/web/cod2x-release
```

Pictures, materials, lights and fonts come with the maps and mods of other
people's servers. This test compiles the engine's own loaders with `emcc` and
loads whole and damaged files under AddressSanitizer in Node.js. It needs no
game files.

```sh
python3 tests/browser/map_files.py
```

Run the native sun tests with each browser build to check sprite and flare
geometry, visibility, sample counts, fading and console commands.

```sh
python3 tests/browser/sun.py build/web/release
python3 tests/browser/sun.py build/web/cod2x-release
```

Use the same builds to check the spectator prompts with descriptive text on
and off, alternate bindings, translated key names and different snapshot flags.
The font test checks the heading above, below and at the bold threshold.
The overhead icon test checks both players’ records, team visibility and
spectator access. It checks scale, vertical offset and hiding in CoD2x and
verifies that Original keeps its unscaled sprites.

```sh
python3 tests/browser/spectator.py build/web/release
python3 tests/browser/spectator.py build/web/cod2x-release
```

To check DX9 model lighting without game data, build the WebGL pixel test
and serve its output directory over HTTP. Open `model.html` in the browser.
The test checks that all 17 programs are submitted before the first status
query, all link successfully, and a second preparation reuses them.
The point-light check clears destination alpha, then checks opaque and blended
light contributions and the outer edge of the falloff texture.
The final checks read RGB (64, 192, 0) from two lighting cubes,
(176, 192, 208) from a directional volume lookup, and (64, 80, 96) from
the center of the same volume probe. Two cached models in one indexed draw
check that their packed vertex coordinates select different probes. Three more
draws toggle a scaled detail texture on a tinted model and verify that the
next pass restores the original pixel color. A sprite behind a known depth
becomes visible only during its eye-offset pass and keeps the same screen edges.
The last three draws translate the camera. The four-component direction
stays visible at the center with RGB (48, 64, 80). Three-component points
on either side of that draw move off screen and leave the center black.

```sh
mkdir -p build/web/model-check
emcc -O2 -flto -Isrc/web tests/browser/browser_model_frame.c src/web/webgl2_compat.c \
  -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -o build/web/model-check/model.html
```

Check the programs of rarer game shaders: a flag that waves, is solid near its
pole and lit from both sides, the saved screen of a concussion, falling snow
with and without a roof over it, the glow of a planted bomb, moving treads and
the sea with its waves, reflection, sun and fog, with the DX7 forms of the
flag, the bomb and the sea. The page works the expected colors out a second
time in C and needs no game files. Open it over HTTP; it ends with `PASS`.

```sh
mkdir -p build/web/game-programs
emcc -O2 -flto -Isrc/web tests/browser/browser_game_programs.c src/web/webgl2_compat.c \
  -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -o build/web/game-programs/check.html
```

A game shader without a program in the browser is drawn as a plain picture.
Configure a build with `-DCOD2_WEB_NAME_SHADERS=ON` and the browser console
names each such shader once, `[shader] no program for ...`.

The model check also verifies that shadows attenuate direct sunlight on models
and world geometry and that disabling them restores the original brightness.
Run the shadow check over HTTP to verify caster depth, the four blur taps,
receiver coverage and the depth buffer with and without soft particles and MSAA.

```sh
mkdir -p build/web/shadow-check
emcc -O2 -flto -Isrc/web tests/browser/browser_shadows.c src/web/webgl2_compat.c \
  -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -o build/web/shadow-check/shadows.html
```

These checks run without game files or a graphics context. They count
uniform uploads across HUD and world switches, check texture settings
after a filter change or texture ID reuse, and reconstruct the original
index stream from consecutive draws that reuse vertex numbers.

```sh
mkdir -p build/web/draw-check
cc -std=c11 -O2 tests/browser/uniform_cache.c -o build/web/draw-check/uniform_cache
build/web/draw-check/uniform_cache
cc -std=c11 -O2 tests/browser/texture_state.c -o build/web/draw-check/texture_state
build/web/draw-check/texture_state
cc -std=c11 -O2 tests/browser/vertex_remap.c -o build/web/draw-check/vertex_remap
build/web/draw-check/vertex_remap
```

Check the static world buffer on a WebGL 2 canvas. The test compares DX7
and DX9 vertex colors with the streamed path, switches base vertices and
color sources, and reuses a released map address. It does the same for the
models that stand in a map, such as trees and crates: the engine writes each
of them into one cache once, `Host_WriteModelVertices` marks that part, and
only a marked part goes to the graphics card again. A draw that names other
values than the cache holds is streamed as before.

```sh
mkdir -p build/web/draw-check
emcc -O2 -flto -Isrc/web -DCOD2_HOSTED=1 tests/browser/browser_world_vertices.c \
  src/web/webgl2_compat.c -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 \
  -o build/web/draw-check/world_vertices.html
```

Check the DX9 scene depth, cutouts and soft particles, the glow materials and
the Gaussian kernels the same way. Each page ends with a line saying it passed.

```sh
mkdir -p build/web/filter-check
for t in float_depth glow gaussian; do
  emcc -O2 -flto -Isrc/web tests/browser/browser_$t.c src/web/webgl2_compat.c \
    -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -o build/web/filter-check/$t.html
done
```

To check the image-filter targets, build the readback fixture and open the
generated page over HTTP. It writes distinct colors to two textures, switches
back to the scene and checks a backbuffer copy with a separate read binding
and scissor enabled. It checks that repeated switches reuse validation,
that changing depth or redefining color storage forces another check and
that failed switches preserve the previous target. It reports the effective
sample count for each MSAA setting.

```sh
mkdir -p build/web/filter-check
emcc -O2 -flto -Isrc/web tests/browser/browser_filter_targets.c src/web/webgl2_compat.c \
  -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -o build/web/filter-check/filter.html
```

Check the edges of alpha-tested pictures with anti-aliasing (`r_aaAlpha`) and
the blend operations a material can ask for. Open the generated page over HTTP;
it prints the measured colors and ends with `PASS`.

```sh
mkdir -p build/web/draw-states-check
emcc -O2 -flto -Isrc/web tests/browser/browser_draw_states.c src/web/webgl2_compat.c \
  -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -o build/web/draw-states-check/states.html
```

Check the render scale: a 3D scene smaller than the canvas, how it is stretched,
that what follows keeps the canvas's own pixels, the copies glow and the saved
screen take, and CoD2x's film pass. Open the generated page over HTTP; it draws
at four scales with and without anti-aliasing and ends with `PASS`. The other
two run in Node: the sizes, viewports and mouse positions, and where the scene
begins and ends in a frame's commands.

```sh
mkdir -p build/web/render-scale-check
emcc -O2 -flto -Isrc -Isrc/headers -Isrc/web tests/browser/browser_render_scale.c \
  src/web/webgl2_compat.c src/web/cod2x_film.c \
  -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -o build/web/render-scale-check/scale.html
emcc -O2 -flto -fno-strict-aliasing -Isrc -Isrc/headers -Isrc/web/seams \
  tests/browser/render_scale_size.c -sENVIRONMENT=node -o build/web/render-scale-check/size.js
node build/web/render-scale-check/size.js
for edition in 0 1; do
  emcc -O2 -flto -fno-strict-aliasing -DCOD2_CODX=$edition -DCOD2_PORT_DEBUG=0 \
    -Wno-error=incompatible-pointer-types -Isrc -Isrc/headers -Isrc/web/seams \
    tests/browser/render_scale_commands.c -sERROR_ON_UNDEFINED_SYMBOLS=0 \
    -sENVIRONMENT=node -o build/web/render-scale-check/commands.js
  node build/web/render-scale-check/commands.js
done
```

Run the world sprite command with a pending HUD batch and with the camera
already in 3D. The check verifies when the renderer flushes the batch and
restores the view, what reaches the sprite draw, and where the next command
starts. Add `-DCOD2_CODX=1` for CoD2x.

```sh
mkdir -p build/web/sprite-check
emcc -O2 -flto -fno-strict-aliasing -Isrc -Isrc/headers -Isrc/web/seams \
  tests/browser/sprite_command.c -sENVIRONMENT=node -o build/web/sprite-check/sprite.js
node build/web/sprite-check/sprite.js
```

Draw a sprite after a flat picture and a changed viewport, as the client does
when the display's width or height is odd. The check uses the renderer's own
matrix code and verifies that the flat matrices are whole and that the sprite
gets the view's. Then run a frame of the main menu over a recording, over a
match and while a map loads. Add `-DCOD2_CODX=1` for CoD2x.

```sh
mkdir -p build/web/flat-check
check="-O2 -fno-strict-aliasing -DCOD2_PORT_DEBUG=0 -Isrc -Isrc/headers -Isrc/web/seams \
  -Wno-error=incompatible-pointer-types -Wno-error=int-conversion -Wno-error=implicit-function-declaration \
  -sERROR_ON_UNDEFINED_SYMBOLS=0 -sENVIRONMENT=node"
emcc $check tests/browser/flat_to_world.c src/PC/gfx_d3d/rb_state.c src/PC/universal/com_math.c \
  src/Mac/DirectX_9/MacOpenGLUtils.c -o build/web/flat-check/flat.js
node build/web/flat-check/flat.js
emcc $check tests/browser/recording_menu.c -o build/web/flat-check/menu.js
node build/web/flat-check/menu.js
```

Check the health warning with the optional bar disabled, then enable the
bar and verify colors, texture coordinates, the damage trail and pulse timing.
The fixture feeds player snapshots to the game and inspects the draw calls.
Add `-DCOD2_CODX=1` for CoD2x.

```sh
mkdir -p build/web/health-check
emcc -O2 -flto -fno-strict-aliasing -Isrc -Isrc/headers -Isrc/web/seams \
  tests/browser/health_hud.c -sENVIRONMENT=node -o build/web/health-check/health.js
node build/web/health-check/health.js
```

To check system memory recommendations, run the browser estimate fixture.
It checks reported memory above and below the fallback, a missing or invalid
estimate and a larger WebAssembly heap.

```sh
mkdir -p build/web/texture-check
emcc -O2 -flto -fno-strict-aliasing -Isrc -Isrc/headers -Isrc/web/seams \
  tests/browser/system_memory.c -sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=node \
  -o build/web/texture-check/system.js
node build/web/texture-check/system.js
```

To check texture memory accounting, run the adapter and device fixture.
It checks equal, unknown and constrained video memory, including large byte
counts. Add `-DCOD2_CODX=1` for CoD2x.

```sh
mkdir -p build/web/texture-check
emcc -O2 -flto -fno-strict-aliasing -Isrc -Isrc/headers -Isrc/web/seams \
  tests/browser/texture_memory.c -sENVIRONMENT=node -o build/web/texture-check/memory.js
node build/web/texture-check/memory.js
```

Models, animations and scripts come with the maps and mods of other people's
servers. Two tests compile the engine's own loaders and script engine with
`emcc` and run them in Node.js without game files. The first loads model and
animation files, whole and damaged, under AddressSanitizer. The second
repeats failing script calls and checks that the interpreter finishes each
instruction, keeps its stack and leaks no variable.

```sh
python3 tests/browser/model_files.py
python3 tests/browser/script_errors.py
```

`tests/browser/script_log.gsc` goes through every operator, call, wait, event,
switch and error of the script language. The desktop's script engine and the
browser's, built like the game, have to print the same log line for line. The
third command writes it down again after a wanted change. The last one times a
frame of 64 players' scripts.

```sh
python3 tests/browser/script_log.py --desktop
python3 tests/browser/script_log.py
python3 tests/browser/script_log.py --write
python3 tests/browser/script_log.py --load
```

`tests/browser/call_types.py` looks for functions that two files declare
differently, such as a `char` where the caller expects an `int`. The linker
says nothing about those, but in the optimised build the call becomes a trap
that stops the game. It compiles every source file of both editions without
linking them, in about twenty seconds, and ends with an error if it finds one.

```sh
python3 tests/browser/call_types.py
```

To check multiplayer archive installation, run the Wasm fixture. It exercises
rename and copy, verifies existing file contents and checks that a failed
install keeps the staged archive available to the client.

```sh
mkdir -p build/web/archive-check
emcc -O2 -Isrc -Isrc/headers -DCOD2_FEATURE_WWW_DOWNLOAD=1 \
  tests/browser/archive_install.c src/web/web_download.c -Wl,--wrap=rename \
  -sENVIRONMENT=node -o build/web/archive-check/install.js
node build/web/archive-check/install.js
```

Every entry of a downloaded archive is read once and compared with its own
checksum before the archive is kept. The check covers damaged, cut off and
wrongly sized files. With the path of a large archive it also prints how long
that one takes.

```sh
python3 tests/browser/archive_check.py
```

When a server's file does not fit, the join ends with a message box, nothing of
the file stays, and the server is not asked to send it over the game connection.
`tests/browser/download_no_room.py` runs the production code of both editions on
this computer with a limit on the size of a file, so that a real write falls
short. It then joins again and expects the download to work.

```sh
python3 tests/browser/download_no_room.py
```

The browser fixture interrupts a transfer, installs another server’s
same-named file, then reloads and resumes the first transfer with a
checksum-suffixed destination. It checks the first progress percentage
against the saved byte count, the range, the validator and both installed
files. With `--ignore-range` the host returns the full file on
resume and drops the connection before reaching the saved offset. The next
request must keep that offset and both installed files must still match.
With `--split-range`, the host limits each reply to 48 KiB. The browser
requests the next offset with the same strong ETag until the map is complete.
With `--fallback`, a 404 on resume exercises the game connection's install
path. A failed install or a different server keeps the saved prefix. A
successful install from the original server releases it.
Use Chrome or Chromium with a fresh temporary profile created by the script.

```sh
mkdir -p build/web/archive-check
emcc -O2 -I. -Isrc -Isrc/headers -DCOD2_FEATURE_WWW_DOWNLOAD=1 -DWEB_WASMFS \
  tests/browser/archive_resume.c src/web/web_download.c tools/shadergen/sha256.c \
  src/PC/qcommon/net_hardening.c --js-library src/web/opfs_read.js \
  -sINITIAL_MEMORY=67108864 -sWASMFS -pthread -sPTHREAD_POOL_SIZE=3 \
  -sPROXY_TO_PTHREAD=1 -sASSERTIONS=1 -o build/web/archive-check/check.js
cp tests/browser/archive_resume.html build/web/archive-check/
python3 tests/browser/archive_resume.py "$CHROME" build/web/archive-check
python3 tests/browser/archive_resume.py "$CHROME" build/web/archive-check --ignore-range
python3 tests/browser/archive_resume.py "$CHROME" build/web/archive-check --omit-tag
python3 tests/browser/archive_resume.py "$CHROME" build/web/archive-check --split-range
python3 tests/browser/archive_resume.py "$CHROME" build/web/archive-check --fallback
```

To check the console's version string and scrollback, run the two production
screen painters through a wasm32 renderer export table. The test verifies the
font, text length, position, color and callback count for each painter.

```sh
mkdir -p build/web/console-check
emcc -O1 -Isrc -Isrc/headers -Isrc/web/seams -Wno-error=int-conversion \
  -Wno-error=incompatible-pointer-types -Wno-error=implicit-function-declaration \
  tests/browser/console_exports.c src/PC/client_mp/cl_scrn_mp.c \
  -sENVIRONMENT=node -o build/web/console-check/calls.js
node build/web/console-check/calls.js
```

To check 3D texture uploads without game assets, build the WebGL2 readback
test with the active Emscripten SDK. Serve the resulting directory over HTTP
and open `volume.html`. The test reads two slices and a mip level from nine
D3D texture formats. The page title reports whether every format passed.

```sh
mkdir -p build/web/volume-check
emcc -O2 -flto -Isrc -Isrc/headers -Isrc/PC/speex -Isrc/PC/zlib -Isrc/web/seams -I. \
  -Wno-error=implicit-function-declaration -Wno-error=incompatible-pointer-types \
  tests/browser/volume_upload.c src/Mac/DirectX_9/CDirect3DVolumeTexture.c \
  src/Mac/DirectX_9/CDirect3DDevice.c src/Mac/DirectX_9/MacOpenGLUtils.c \
  src/PC/gfx_d3d/r_image_load_common.c src/web/webgl2_compat.c \
  -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -o build/web/volume-check/volume.html
```

For static 2D DXT files, serve the output directory over loopback and open
`static.html`. The test samples a texel at every mip for DXT1, DXT3 and DXT5,
including a single level and a reduced chain. It always exercises software
decoding and also tests compressed uploads if the context supports S3TC.
Expect `errors 0` and `copies 0` in the title. With the old loader the colors
still match, but the control makes 48 copies on an S3TC host or 24 without it.

```sh
mkdir -p build/web/static-check
emcc -O2 -flto -Isrc -Isrc/headers -Isrc/PC/speex -Isrc/PC/zlib -Isrc/web/seams -I. \
  -Wno-error=implicit-function-declaration -Wno-error=incompatible-pointer-types \
  tests/browser/static_dxt.c src/Mac/DirectX_9/CDirect3DSurface.c \
  src/Mac/DirectX_9/MacOpenGLUtils.c src/web/webgl2_compat.c \
  -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -o build/web/static-check/static.html
```

To check the static-model atlas generator, run the renderer fixture with Node.
It verifies eight BGRA texels, the untouched part of the atlas, and the model's
lookup coordinates. It uses the same expected bytes as the native renderer test.

```sh
mkdir -p build/web/model-check
emcc -O2 -flto -ffp-contract=off -fno-strict-aliasing -Isrc -Isrc/headers -Isrc/web/seams -I. \
  -Wno-error=incompatible-pointer-types -Wno-error=implicit-function-declaration \
  tests/lp64/renderer/static_lighting.c -sENVIRONMENT=node -o build/web/model-check/atlas.js
node build/web/model-check/atlas.js
```

To check small wavelet mip levels, input padding and all six cube faces,
run the loader and decoder with synthetic images. The fixture checks each
upload before the texture reaches the GPU.

```sh
mkdir -p build/web/wavelet-check
emcc -O2 -flto -ffp-contract=off -fno-strict-aliasing -Isrc -Isrc/headers -Isrc/web/seams -I. \
  -Wno-error=implicit-function-declaration -Wno-error=incompatible-pointer-types \
  tests/browser/wavelet_images.c src/PC/gfx_d3d/r_image_wavelet.c \
  -sEXIT_RUNTIME=1 -sENVIRONMENT=node -o build/web/wavelet-check/fixture.js
node build/web/wavelet-check/fixture.js
```

To compare all six generated faces of the light-grid, water and sun lighting
cubes with the native upload data, run this asset-free check with Node.

```sh
mkdir -p build/web/cube-check
emcc -O2 -flto -ffp-contract=off -fno-strict-aliasing -Isrc -Isrc/headers -Isrc/web/seams -I. \
  -Wno-error=implicit-function-declaration -Wno-error=incompatible-pointer-types \
  tests/browser/lighting_cubes.c src/PC/universal/com_math.c src/PC/gfx_d3d/r_utils.c \
  -o build/web/cube-check/cubes.js
node build/web/cube-check/cubes.js
```

Check that all nine renderer commands call the intended handlers and are
removed on shutdown. Add `-DCOD2_CODX=1` to check the CoD2x configuration.

```sh
mkdir -p build/web/commands
emcc -O2 -flto -Isrc -Isrc/headers src/PC/gfx_d3d/r_cmds.c \
  tests/browser/renderer_commands.c -sENVIRONMENT=node -sEXIT_RUNTIME=1 \
  -o build/web/commands/check.js
node build/web/commands/check.js
```

Check that repeated level briefing updates replace the image and reuse the
registered alias and handle.

```sh
mkdir -p build/web/material-alias
emcc -O2 -flto -fno-strict-aliasing -Isrc -Isrc/headers -Isrc/web/seams \
  src/PC/gfx_d3d/r_material.c tests/browser/material_alias.c \
  -sENVIRONMENT=node -sEXIT_RUNTIME=1 -o build/web/material-alias/check.js
node build/web/material-alias/check.js
```

For draw measurements, configure a separate build with
`-DCOD2_WEB_DRAW_TIMING=ON`. Each `[draw]` line in the browser console
reports calls and total CPU milliseconds spent submitting indexed draws
over 60 frames. Divide by 60 for the average cost per frame. The categories
are 2D, water materials, world geometry, cached and entity models, and
other dynamic geometry. Each draw counts once. GPU execution can continue
after a call returns. Keep this option off for normal frame rate tests.

Check the categories, skipped draws and counter reset with

```sh
mkdir -p build/web/timing
emcc -O2 -Isrc -Isrc/headers tests/browser/draw_timing.c \
  -sENVIRONMENT=node -sEXIT_RUNTIME=1 -o build/web/timing/check.js
node build/web/timing/check.js
```

Check the CoD2x client controls, bullet lines, third-person view, mounted gun
sensitivity, command splitting, model cache, player identity and match host with

```sh
mkdir -p build/web/cod2x-client
for t in controls debug_bullets third_person mounted_gun commands model_cache player_identity \
    host host_script host_names host_players leg_timer wallbang; do
  emcc -O2 -UNDEBUG -w -DWEB_BUILD=1 -DCOD2_CODX=1 -DCOD2_FEATURE_SCRIPT_NET=1 \
    -DCOD2_FEATURE_NET_HARDENING=1 -Isrc -Isrc/headers \
    -Isrc/PC/qcommon -Isrc/web/seams -I. tests/browser/cod2x_$t.c -DCOD2_PORT_DEBUG=0 \
    -sERROR_ON_UNDEFINED_SYMBOLS=0 -sENVIRONMENT=node -sEXIT_RUNTIME=1 \
    -o build/web/cod2x-client/$t.js && node build/web/cod2x-client/$t.js || break
done
```

The CoD2x pose settings use `tests/cod2x/test_pose.c` with the same options.

Check the recording player's jumps and its keys, mouse and first click with

```sh
mkdir -p build/web/recording
for t in state player; do
  emcc -O2 -UNDEBUG -w -DWEB_BUILD=1 -DCOD2_FEATURE_NET_HARDENING=1 -Isrc -Isrc/headers \
    -Isrc/PC/qcommon -Isrc/web/seams -I. tests/browser/recording_$t.c -DCOD2_PORT_DEBUG=0 \
    -sERROR_ON_UNDEFINED_SYMBOLS=0 -sINITIAL_MEMORY=128MB -sALLOW_MEMORY_GROWTH=1 \
    -sSTACK_SIZE=4MB -sENVIRONMENT=node -sEXIT_RUNTIME=1 \
    -o build/web/recording/$t.js && node build/web/recording/$t.js || break
done
```

The first compares each jump with playing straight through on a made-up
recording. The page's part is in `tests/browser/fullscreen.mjs`.

For a full install on a memory-constrained machine, build with
`-DCOD2_WEB_WASMFS=ON` in a separate build directory. Use Emscripten 4.0.15
or later for the [OPFS worker startup fix](https://github.com/emscripten-core/emscripten/pull/25114).
Serve the build with `Cross-Origin-Opener-Policy: same-origin` and
`Cross-Origin-Embedder-Policy: require-corp` over HTTPS or loopback HTTP.
Selecting a game folder streams the archives to browser storage. The engine
reads them from disk during play, and stores player files under its writable
home directory. Hosted installations store each verified archive once on disk.
The stock and CoD2x launchers share those archives on the same origin and
load the files listed in their respective manifests.

Send the site's content policy too. `python3 tools/web/site_policy.py SITE
--host play.example --caddy` prints it for a finished site: one line for every
file and one for each page with the hashes of its own inline scripts. Print it
again for every build. The game page reaches the site, its relays on that host
name and what the page's `cod2x-` tags name, so run the relay with file
downloads on: a map that only another web address has can't be fetched
directly. The launcher also reaches any `https:` address, because a player can
type the address of a config. The local site and `check_browser.py` serve
their pages under the same policy, with relays on 127.0.0.1. A new page needs no inline script and no inline event code. Run
`python3 -B tests/browser/test_site_policy.py` after changing a page.

The hosted WasmFS loader reads byte streams into 256 KiB verification blocks.
When the browser supports staged writes, the loader transfers each block to
the disk worker and reuses the buffer returned after the write. Ordinary
streams and browsers without staged writes still verify the complete archive
before publishing it.

On later starts, the loader checks the cached bytes before mounting them.
If an archive has changed, it tries another local copy and then downloads
that archive again if needed. Run the provisioner again on existing sites
to include SHA-256 hashes for each 4 MiB block in the manifest. These let
the browser check installed files with Web Crypto using one reusable buffer.
Older manifests still work with the streaming whole-file verifier.

To check the loader, serve `tests/browser/hosted_archive.html` beside the
WasmFS release files on a fresh isolated loopback origin. Open the test page
and check for `PASS hosted archive verification`. The fixture covers bounded
reads, ordinary streams, worker transfers, partial blocks, size and digest
failures, cache repair and warm reuse. It also checks concurrent publication
and interrupted staging when the browser supports moving files.

Open the host root for the in-game menu. Add `?perf` to display submitted FPS and p95
frame time. Stock 1.3 gameplay has been verified on local and public dedicated servers.
In the CoD2x build a player's identity comes from the player key and starts
with `c0d2eb` (`src/web/cod2x_player_identity.h`). On loopback the helper below
can supply the native identity instead.
Both renderer modes apply the archived CoD2x `r_filmTweak*` controls to the
scene before drawing the HUD. Identity settings skip the framebuffer copy and
shader pass.

### Run the C tests

Most C files in `tests/browser` have no script of their own. One call builds
all of these, for each edition they belong to, and runs them in Node. It needs
Emscripten 4.0.16 with SDL2 in its cache.

```sh
python3 -B tests/browser/run_c.py --game "$GAME"
python3 -B tests/browser/run_c.py --pages "$CHROME"
```

`$GAME` is the folder that holds the game's `main` folder. Only `music_stream`
needs it, for the menu music, and nothing in it is changed. Without `--game`
that one program is left out.

The second call opens the built WebGL pages in Chrome or Chromium. Both end
with the numbers found, run, failed and left out, and name every program that
failed or was left out. A C file that is neither in the script's table nor
built by another script is a failure, so add a new one there. A copy of the
source without the CoD2x layer leaves the programs of that edition out by
name. The recipes in this file build one program at a time.

### Local CoD2x multiplayer on macOS

For a browser running on the player’s Mac, compile the identity helper against
the same implementation as the native client. For a [paired LAN guest](#join-a-lan-match-from-a-second-browser),
run the compiler command below, then use the guest command above. For a
provisioned site, use the second command and configure the CoD2x site's
asset manifest to use this relay.

```sh
clang -O2 -DCOD2_CODX=1 -DCOD2_X64=1 tools/web/local_cod2x_identity.c src/PC/qcommon/cod2x_identity.c -framework CoreFoundation -framework IOKit -o build/web/local-cod2x-identity
python3 tools/web/game_relay.py --server 127.0.0.1 --port 28980 --listen 18749 --origin http://127.0.0.1:18747 --local-cod2x-identity build/web/local-cod2x-identity
```

The relay negotiates a local CoD2x WebSocket subprotocol with the CoD2x client.
It transmits the native identity digest in memory before forwarding game
datagrams. Keep the launcher origin and relay listener on loopback. The second command
uses the one dedicated server supplied with `--server` and `--port`. For a LAN
or internet match, use that server’s address there. Every player runs their
own helper and relay. Public CoD2x 1.4.6.8 gameplay has been verified with
zPAM and server-provided map archives.

### Compare the server list in native and browser builds

Run the same five server replies through the production list builder, sorting code and status parser. The fixture checks all 8,640 combinations of the ten filter controls, game types, the mod directory, ping order, player rows and the fallback message. It also simulates 64 fast replies across clock rollover. It checks that the browser waits for relay capacity before starting a ping, finishes the refresh, and allocates the same ping records the client declares. The native run checks the original dispatch timing.

The tests also exercise wheel selection, keypad navigation and double-clicks in a 25-row list. They check the arrows, thumb and page regions on both horizontal and vertical scrollbars.

The download check compares row spacing, text scale, percentage, copied size and rate in both editions. It covers the 4,096-byte threshold and transfers without a known size.

The same commands check the game type and map titles drawn while connecting. The check covers case-insensitive lookup, translation of the game type and fallback to the original ID for an unknown map or game type.

Two overlapping panels check where a click lands, which control responds to hover after a modal closes, and whether one click can leave a name field and activate a button.

The same runs check Mouse Sensitivity formatting, the decimal separator in all 15 language settings, cursor drawing and text offsets in the numeric field.

The language tests use a Czech-only asset list to check selection and fallback.
They check the six menu font roles for each language and the paths passed to
the font loader.

The fixture needs no game data. On a Mac with Clang, Emscripten and Node available, run each command from the repository root.

```sh
python3 tests/browser/server_list.py build/server-list/native
python3 tests/browser/server_list.py build/server-list/wasm --wasm
python3 tests/browser/server_list.py build/server-list/native-cod2x --cod2x
python3 tests/browser/server_list.py build/server-list/wasm-cod2x --wasm --cod2x
```

### Check the game memory reservation

With Emscripten 4.0.16 and Node, run both editions without game files.
The fixture checks the registered memory limits, allocates from both ends of
the arena, grows the ordinary heap, clears the arena and reuses both ends.

```sh
mkdir -p build
for edition in stock cod2x; do
  extra=""
  if [ "$edition" = cod2x ]; then extra=-DCOD2_CODX=1; fi
  emcc -O2 -pthread -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=64MB -sASSERTIONS=1 \
    -Isrc -Isrc/headers -Isrc/web/seams -I. $extra -Wno-error=int-conversion \
    -Wno-error=implicit-function-declaration -Wno-incompatible-pointer-types \
    -Wno-duplicate-decl-specifier -Wno-deprecated-non-prototype \
    tests/browser/hunk.c -o "build/hunk-$edition.js" || exit 1
  node "build/hunk-$edition.js" || exit 1
done
```

### Check CoD2x automatic recording without a server

The native playback fixture also runs under wasm32. It simulates a server
request, a filename collision, playback, Disconnect and Quit. The browser
must leave the upload queue empty even when the server supplies a URL.

```sh
mkdir -p build
emcc -O2 -pthread -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=64MB -sASSERTIONS=1 \
  -std=gnu11 -UNDEBUG -DCOD2_CODX=1 -I. -Isrc -Isrc/headers -Isrc/web/seams \
  -Isrc/PC/qcommon -Wno-error=int-conversion -Wno-error=implicit-function-declaration \
  -Wno-incompatible-pointer-types -Wno-duplicate-decl-specifier \
  -Wno-deprecated-non-prototype tests/cod2x/test_demo_playback.c \
  src/PC/qcommon/cod2x_demo.c -o build/demo-playback.js
node build/demo-playback.js
```

### Verify in-game menu navigation

With an isolated Chrome profile listening on a loopback DevTools port, run the following against each provisioned site. Pass `--edition cod2x` for the CoD2x build. The check clicks the retail menu, visits the settings screens, and compares captured game frames when returning to the main menu. Browser exceptions and blank screens fail the run.

Use `--check-nested-menus` with a fresh English profile and the stock maps
and game types. The check cycles all six Join Game filter labels, verifies
that the map image changes with the selection, and returns from server
filters, game type settings and the new profile dialog. It checks the
caret before and after typing a temporary name, cancels the dialog with
one click, visits Texture Settings and cancels both reset prompts. With `--host-port` and
`--check-pointer-lock`, it repeats the settings checks during a local match.

On a fresh DX9 profile, add `--check-dx9-shadows` to `--check-nested-menus`
to toggle Shadows and restore the original value before Apply.

Use `--check-recommended` on a separate disposable profile with the original
settings table. It accepts Optimal System Settings, which replaces player
settings and restarts the renderer. It checks that SDL detaches the old
audio callback and installs a new one. It waits for the main menu labels
and console to appear, since the preset can change the canvas dimensions.
The check reads back the CPU and memory
values, effects sorting, corpse count, gear and sound quality. With no
reported CPU clock, the browser keeps `sys_cpuGHz` at zero and chooses the
highest CPU row that fits the memory estimate. Run this check separately
from hosting, game links and Quit input.

Use `--check-startup-recovery` to block the game runtime script on the first load. The check requires a visible error, unblocks the request and clicks Restart client before exercising the retail menus.

Use `--check-bindings` with a fresh player profile to exercise Reload Weapon in the Shoot menu. The check assigns a second key, cancels an edit, replaces the full pair, clears the binding and restores R. It reads the saved profile after each edit.

Use `--check-quit-input` with a worker build and no hosting options. The
check inspects SDL's mouse, wheel and keyboard listeners before and after
confirming Quit. It then verifies that Chrome delivers input to the page
and the restart control stays visible without a browser exception.

Use `--check-game-link` with a disposable English profile and omit
`--host-port` so the check can quit the game. In CoD2x it sets a temporary
update flag, cancels and then confirms the retail prompt. It records the
requested release URL and substitutes a loopback destination before the
browser opens the new tab. Both editions must leave a pending game link
clickable after Quit. Run `node --test tests/browser/game_link.mjs` to check
the page's handling of links without game data.

```sh
node tools/web/check_menu_navigation.mjs --port 9222 --site http://127.0.0.1:18747/
```

To check sound startup and restart in isolation, launch Chrome with
`--autoplay-policy=document-user-activation-required` in a fresh test profile.
Run the command above with `--check-sound-restart` and use the provisioned
`cod2.html` URL for `--site`. Include the site's `relay` and `hostRelay`
query parameters when configured. Quote the URL to preserve both parameters.
Repeat with `--edition cod2x` on the CoD2x page. The first click
must start stereo output. The check mutes Master Volume, restores it, changes
Sound Quality, clicks Apply and Yes, and repeats to restore the initial
quality. It checks the game’s audio buffers before the browser and system
volume controls. Use a disposable profile because the check changes settings.

On a site provisioned with a host relay, add `--host-port <udp-port>` to test
starting a server from the in-game menu, receiving player chat containing a literal
`&&1`, and disconnecting. Use the relay's
configured UDP port and a fresh browser profile.

Add `--check-rehost` with `--host-port` on a fresh Beltot profile to start
a second match from Start New Server without reloading. The second match
must report Brecourt over UDP, reach active gameplay, deliver chat again
and release the same port on disconnect.

Use `--check-demo` with `--host-port` and a disposable profile in the base
game. Use `--edition cod2x` for CoD2x. The test reads the in-match memory
capacity, records two seconds, disconnects, checks both end markers in
browser storage, then runs `timedemo` and waits for active play and a
completed frame count. To limit peak memory, run separately from rehosting.

For CoD2x automatic recording, use a private loopback test mod that sets
`cl_demoAutoRecordName` on the connected player to `loopcheck`. Confirm that
`stoprecord` leaves recording active and Disconnect closes the file. Relaunch
the browser with the same profile, origin and mod before running
`timedemo loopcheck`. Disconnect can reset the active game directory to
`main`. These checks use local recordings only.

Run `--check-context-loss` separately with `--host-port`, an isolated Chrome
profile and a working local hosting relay. During a live match the test
loses the drawing context via `WEBGL_lose_context`. It checks the visible
graphics error, stopped frames and audio, and released relay. It clicks
Reload and starts a second match on the same port.

Add `--check-host-packets` to a loopback `--host-port` check to compare
54 numbered server queries during mouse input with a second 54 while the
test keeps the page busy for 85 ms every 240 ms. It reports round trips
and checks every reply for loss and reordering. Each pass requires the
game canvas to receive both leftward and rightward mouse movement.
With `--check-pointer-lock`, only movement during capture counts. With
`--check-background-host` the on-screen frame meter runs throughout.
Use a fresh dedicated test profile. The page may stutter during this test.

Run `--check-host-failure` separately with a fresh English profile. Serve the
page and a working game relay on `127.0.0.1`. Set `hostRelay` in the manifest
to a loopback WebSocket URL with a closed port, such as
`ws://127.0.0.1:18746/host` if that port is unused. Omit `--host-port`.
The warning must stay visible as snapshots advance and chat arrives, then
clear on Disconnect. A separate control opens a real route socket, supplies
the page's connecting state and closes the socket while the tab is hidden.
It checks that the game processes the loss before returning to the tab,
reports Server Disconnected, returns to the menu on dismissal and opens a
fresh relay connection. A licensed remote match still needs its own
interruption test.

With a fresh profile and the default Beltot map, add `--check-loading-stages`
to the host check. It compares all 13 engine notifications and page messages
with the native loading order and checks material and GPU program results.

Add `--check-background-host` to switch to a temporary tab during the match.
During two consecutive two-second intervals it checks that the background
clock receives frame acknowledgements and the server answers UDP status
requests. It uses `cl_shownet 3` to verify that the local client accepts new
snapshots and the server advances its acknowledged delta base while hidden.
The frame meter must advance before and after the tab switch and stay still
during both hidden samples. Start with the default
`cl_shownet 0` setting, which the check restores before disconnecting.

Add `--check-pointer-lock` to that run in a foreground browser with the default
Beltot match settings. The check joins a team, captures the mouse, releases it,
and verifies that one Escape resumes play and the next click recaptures it.

Add `--check-vote-previews` with `--check-pointer-lock` on a fresh Beltot
host with voting enabled. It opens both map voting panels from the pause
menu, switches the picture to Brecourt and back, and compares the two
panels outside the highlighted rows. It exits without submitting a vote.

Add `--check-fullscreen` with `--check-pointer-lock` and `--host-port` on a
fresh English profile in a browser that grants Keyboard Lock. The check runs
`r_fullscreen 1` and `vid_restart`, closes the console with its key and verifies the
Escape lock. A short press and a press with ten injected repeats must each
pause once. The next press must resume play. On leaving fullscreen, the saved
setting must stay 1. Check the browser's physical hold-to-exit gesture
separately. Run `node --test tests/browser/fullscreen.mjs` for the shell
checks without game data, including Quit and unavailable Keyboard Lock.

Use a fresh disposable profile for `--check-wheel` with `--check-pointer-lock`
and `--host-port`. This changes the wheel and side button bindings. The test assigns both
directions in the retail controls menu, checks the saved map selection after
wheel and arrow input in Start New Server, then counts commands during play.
Each vertical wheel message must trigger one action, even for a fractional
movement or a large jump. Horizontal and zero-motion messages must do nothing.
During play, two clicks each on Mouse 4 and Mouse 5 must trigger the matching
command once per press and leave the pointer captured.

Use `--check-latin` with `--check-pointer-lock` and `--host-port` on a fresh
English profile. The check changes the player name in Multiplayer Options,
closes the menu and checks the saved profile. It also checks the typed and
pasted messages in the local server log after Disconnect. Its synthetic
paste event leaves the system clipboard untouched.

For a game-data-free check of focus loss, Escape, wheel events and typed
and pasted text, run the SDL2 event pump under Node. The page callbacks
must leave key state and engine events untouched until the pump runs.
Add `-DCOD2_CODX=1` for CoD2x.

```sh
emcc -O2 -sUSE_SDL=2 -DWEB_BUILD=1 -Isrc -Isrc/headers -Isrc/web/seams \
  -Wno-duplicate-decl-specifier tests/browser/sdl_input.c \
  -sENVIRONMENT=node -sEXIT_RUNTIME=1 -o /tmp/sdl-input.js
node /tmp/sdl-input.js
```

### Check Safari archive workers on macOS

Wrap a single cold-start WebDriver test in the worker check. Pass the test
command and its arguments after `--`. The test supplies its own time limit,
disposable Safari origin, session teardown and disk checks.

```sh
python3 tools/web/check_safari_workers.py -- python3 "$SAFARI_STARTUP_TEST" stock
```

The check records WebContent process IDs and start times while Safari opens
files in a new automation origin's `hosted-iwd-v1` directory. A successful
test must identify at least one archive worker. The check waits up to 15
seconds for every identified worker to exit, including after a failed test.
It reports other new WebContent processes separately and waits for three
seconds of unchanged CPU time if any remain. Avoid running other Safari tests
at the same time. The check never sends signals to WebKit or Safari.

On interruption, serve a blank cleanup page at the game URL for the next
WebDriver refresh. Check the origin and page before removing the disposable
files. A normal navigation can keep the previous page's archive writer open.
Verify the origin's storage is empty before deleting the WebDriver session.

### Verify stereo output and Master Volume in Firefox

Start Firefox with a fresh disposable profile, `--no-remote` and
`--remote-debugging-port 9222`. Use a loopback site with the release game
and its matching archives. With Node 22.4 or newer, run one edition at a time.

```sh
node tools/web/check_firefox_audio.mjs --port 9222 --site http://127.0.0.1:18747/ --edition stock
```

For CoD2x, use `--edition cod2x` with its matching menu archive. The test
opens Options before, during and after muting Master Volume. It expects
music while idle on Original and silence while idle on CoD2x. Both editions
must produce sound on input. Each channel must keep delivering samples
even when muted.

Add `--check-host` on a site with a loopback host relay to start a default
Beltot match, check the ambient mix at full volume, mute and restore it
through the game console, then disconnect. Both runs use the retail Quit
button. The test reads aggregate levels from SDL's Web Audio output buffers.
It leaves browser and system volume alone and cannot verify physical speakers.
Close the isolated Firefox process and discard its profile after the run.

### Check music streaming against full MP3 decoding

Use Emscripten and Node with a local copy of the Original menu MP3. The test
mixes the entire track and compares both output channels sample for sample.
It also checks forward and backward seeks, loop boundaries and rate changes
without opening an audio device. Run from the repository root.

```sh
out=$(mktemp -d)
emcc -O3 -UNDEBUG -DCOD2_FEATURE_NET_HARDENING=1 -DSDL_DISABLE_IMMINTRIN_H \
  -DWEB_BUILD=1 -DWEB_WASMFS -pthread -Isrc -Isrc/headers -Isrc/web/seams -I. \
  -sUSE_SDL=2 -sNODERAWFS=1 -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=268435456 \
  -sEXIT_RUNTIME=1 -sENVIRONMENT=node,worker tests/browser/music_stream.c -o "$out/music.js"
node "$out/music.js" /path/to/menu_GRTEMP.mp3
```

### Compare the browser with a native Mac replay

Use the same multiplayer demo and camera configuration for both clients.
The Mac launcher supplies the original shader cache to the game. When running
the Mac game helper directly, verify the installed cache and pass it to the
helper in its environment before recording the DX9 reference.

```sh
export COD2_MAC_SHADER_CACHE="$HOME/Library/Application Support/CoD2 Unbound/shaders"
python3 tools/macos-port/extract_shaders.py --verify /dev/null "$COD2_MAC_SHADER_CACHE"
```

For each native DX9 capture, keep the verifier exit code and the SHA-256 of
the verified cache manifest with the helper command, its
`COD2_MAC_SHADER_CACHE` value, the demo and camera config hashes, and the
console log. Check that the log selects Direct3D 9 and names the screenshots
from this run. A generic-shader warning or an invalid cache entry disqualifies
the capture. The matched 1080p Webley control changed more than two million
pixels when the same helper ran the same camera with generic shaders.

Run the menu, profile and replay checks together with `tools/web/check_browser.py`.
Stage both editions under a private site root as `stock/` and `cod2x/`, each
with its local test manifest and archives. Stage the same binaries without a
manifest under `stock-picker/` and `cod2x-picker/`. Supply an archive-only
game install to the folder picker.

```sh
python3 tools/web/check_browser.py --root /path/to/private-sites \
  --install /path/to/test-install --browser /path/to/chrome \
  --demo /path/to/vis_toujane.dm_1 --config /path/to/play.cfg \
  --output /path/to/new-receipts --build "$tested_revision"
```

The kit serves only on loopback and uses a fresh browser profile for each
step. The output directory must be new. Each step records pass, fail or skip,
the checker log when run, and the hashes of the game binaries. A nonzero
exit means at least one check failed or could not run. Replay success means
the renderer completed the requested captures. Compare those frames with
their matching native references before drawing a visual parity conclusion.

For software rendering on a single CPU, allow more time with
`--timeout 1650`. The 600-second default can expire before all five
1920 × 1080 Toujane captures finish. The replay timer starts after archive
preparation. Check the saved frame count and the container's
`memory.events` counters separately when diagnosing a timeout.

Replay captures use manual texture detail at full resolution by default.
Use `--graphics r_picmip_spec=1` to drop the highest specular mip level.
The color, normal and specular settings (`r_picmip`, `r_picmip_bump` and
`r_picmip_spec`) accept 0 through 3. Each capture checks all three levels
and manual mode, including defaults. Compare the saved camera, HUD and model
settings with the native capture too. Demo playback can ignore protected
commands, so a screenshot named `third` can still show a first-person view.

The material shadow test runs without game archives. It checks DX9
lightmaps and moving models with the browser's fallback material arguments,
which omit the implicit shadow sampler. It also checks that static models
receive no projected mask and that disabling shadows clears the binding.

```sh
emcc -O1 -std=gnu11 -Isrc/headers -Isrc -Isrc/web/seams \
  tests/browser/shadow_sampler.c -o /tmp/cod2-shadow-sampler.js
node /tmp/cod2-shadow-sampler.js
```

For a paired character shadow comparison, record the same demo twice in separate
output directories with the same camera config. Use `--graphics sc_enable=0`
and `--graphics sc_enable=1`. Repeat `--graphics` for `sc_blur` (0 through 4),
`r_aaSamples` (1, 2 or 4), `r_zFeather`, `r_glow` and `r_distortion` (0 or 1)
as needed. A mismatch between a requested setting and the engine's readback
fails the run. Check the scene timestamps before comparing the two pictures.
A matching setting alone cannot establish that the scene contains a shadow.

Start Chrome with remote debugging on loopback using a dedicated test profile.
The capture tool opens a fresh tab and converts each named engine TGA into a PNG.
Use `--resolution WIDTHxHEIGHT` to match the native reference. The default is
1920x1080. The runner checks each image against the requested dimensions. Each PNG has a matching `.settings.json`
with the graphics settings queried at the screenshot command, including
`r_debugShader`. Compare these values with the native console capture after
profile autoconfiguration.

A screenshot stays queued for several frames. Keep the settings stable
until readback. The checker queries tracked settings again after individual
`set`, `seta` or direct assignments on their own lines. It rejects a frame
if the console reports a change while that screenshot is pending. It cannot
detect silent changes inside another script. When switching views, put
the wait before the change and reduce the following wait by the same amount
to preserve the next scene time. Verify the resulting times on both clients.

Match the rendered scene time before comparing pixels. Read `sceneTimeMs`
from each browser capture and compare it with the native scene time at
screenshot readback. Run the same replay script at startup on both clients.
In the outdoor Farmhouse demo, `wait 30` in the startup script captured
12,050 ms in both clients. Sending the same command from the Mac console
after startup captured 12,100 ms. That single frame changed the apparent
position of the first-person model. If the timestamps differ, recapture
with matched timing before reporting a rendering defect.

Use the same map startup sequence on both clients. Loading a map before
`timedemo` can leave its scripted glow settings active during playback.
For example, Burgundy sets `r_glowSkyBleedIntensity0` to 0.25 while a fresh
replay can use 0.5. When comparing skies and bright edges, check this value
along with `r_glowBloomIntensity0` and `r_glowBloomIntensity1` in each frame.

The runner checks the active renderer and writes each captured PNG and its
settings as the demo runs. Archive preparation has a separate 900-second limit.
The replay deadline starts when the game starts (`--timeout SECONDS`, default
600 seconds). The log reports both durations and the number of saved frames.
A timeout fails the check and leaves the completed captures in the output
directory. The replay starts offline and needs no player key.

```sh
node tools/web/compare_replay.mjs --site http://127.0.0.1:18747/ --port 9222 \
  --renderer dx9 --demo /path/to/vis_toujane.dm_1 --config /path/to/play.cfg \
  --output /tmp/browser-toujane-dx9
```

Repeat with `--renderer dx7` and a separate output directory. In ImageMagick,
the following reports the full-frame mean absolute RGB error on a 0–255 scale.

```sh
magick native/toujane_gun.tga /tmp/browser-toujane-dx9/toujane_gun.png \
  -compose difference -composite -format '%[fx:255*mean]\n' info:
```

For the upstream Linux CoD2x 1.4.6.8 server, pass its
`iw_CoD2x_01.iwd` to `provision_host.py --cod2x-iwd` when provisioning the
CoD2x launcher. The server extracts this file from its own release. Keep its
original name and bytes so the browser uses the same menus and radar assets
as the server. The renderer selector applies to stock and CoD2x alike.

### Verify browser player settings

Screen Refresh Rate reports the cadence of the page's animation callbacks.
The browser controls presentation and the row offers only the observed rate.
It cannot switch the physical display mode. The game frame cap and Sync Every
Frame still control when the game draws. A variable-refresh display, power
saving or a browser limit can make the observed rate differ from the
monitor's advertised maximum.

Open Graphics on a visible tab and wait for two matching one-second samples.
Compare Screen Refresh Rate with the console value of `r_displayRefresh`.
Move the window between monitors with Graphics open and check both values
again after Apply and a video restart. Three consecutive unsettled samples
should show Auto, including when callbacks keep stalling for 100 ms or
longer. A single stall should leave a stable reading in place. A hidden tab
should retain the last reading. Run
`node --test tests/browser/display_refresh.mjs` for the synthetic timing
cases and record physical display tests separately.

Serve the build output on loopback without a hosted game-data manifest. With
Chrome remote debugging enabled, run the following against an installation
containing the multiplayer archives. The check opens a temporary browser
profile, uses the folder input, saves settings through the game's config
writer, reloads the page and applies a video restart. It also checks native
device-pixel resolution, fullscreen entry and exit, and 4:3 presentation in a
widescreen window. Run it against each build with the desired renderer.
For a disk-backed build, launch Chrome with a fresh temporary user-data
directory and pass `--use-test-profile` to exercise persistent OPFS storage
in that profile across both launches.

With `r_fullscreen 1` the first click or key in the game asks for full screen,
after it asked for the mouse, because full screen uses up the browser's gesture.
In most browsers Esc always leaves full screen, and the next click or key in the
game brings it back. The page's own buttons and panels, Esc, the F keys and
shortcuts don't count. The page's Full Screen button is there only after the
browser refused. Leaving doesn't change `r_fullscreen`, so to stay in the page a
player chooses In This Tab in the launcher, or sets it to 0 in the game's
console and applies it with `vid_restart`. The original menus have no row for
it. Brave tells pages a made-up
screen size, so with the native resolution the picture takes the real one when
full screen shows it. The video doesn't restart for that, so it also works in a
match and in a tab that hosts one (`src/web/fit_display.c`).

```sh
node tools/web/check_player_settings.mjs --port 9222 --site http://127.0.0.1:18743/cod2.html \
  --install /path/to/CoD2 --renderer dx9
```
