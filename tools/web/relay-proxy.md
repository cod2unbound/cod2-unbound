# Serving the multiplayer relay behind an HTTPS proxy

A shared relay accepts up to eight game sockets per client address and 128
in total. A player can use more than one socket. Players on the same public
IP address share the eight-socket allowance.

Direct TCP listeners count the connecting address and ignore client address
headers. A reverse proxy on the same host would put all players in one group.
Use `--proxy-socket` on a Unix host to listen on a private Unix socket instead.
The HTTPS proxy supplies the address it observed for each client.

## Run the relay

Use a dedicated runtime directory owned by the relay account. Use mode 0700
for a single account or 0750 for a group limited to the relay and proxy.
The socket has mode 0660. If the services run as different accounts, give the
socket the shared group through the relay's primary group or the directory's
setgid bit. Keep the directory outside the site root.

```sh
python3 tools/web/game_relay.py \
  --origin https://play.example.org \
  --proxy-socket /run/game-relay/browser.sock \
  --list-server 192.0.2.10:28960
```

Replace the example origin and destination with the approved ones. Use
`--master` for a directory or repeat `--list-server` for individual servers.
Add `--any-server` to let players join [any public server](README.md#let-players-join-any-public-server)
that answers the relay. It uses the same routes.
The relay removes its socket on normal shutdown. If an old socket remains
after an abrupt stop, verify its owner and whether a process is listening
before retiring it. The relay leaves existing paths alone.

## Route browser traffic

This example assumes Caddy directly accepts the browser's HTTPS connection.
In the site block, replace the upstream address header with the address
Caddy observed. Forward only the routes needed for the enabled features.

```caddyfile
@multiplayer path /ping /servers /route
handle @multiplayer {
    reverse_proxy unix//run/game-relay/browser.sock {
        header_up X-Real-IP {remote_host}
    }
}
```

With `--server-downloads`, add `/archive` to the paths. Its replies are files
of any size, so leave response buffering and caching off for it. With
`--browser-matches` too, add `/match/*`, which carries the files of hosted
matches.

With `--release-files`, add `/release/*` too, on the site's own address. The
relay then needs to reach `api.github.com`, `github.com` and GitHub's file hosts
over HTTPS. A zPAM release can be close to 200 MB for each player who hosts with it.

With `--steam-downloads`, add `/steam/*`, again without buffering or caching. One of
its addresses is a WebSocket. The relay then needs to reach `api.steampowered.com`
and `*.steamcontent.com` over HTTPS and Steam's connection servers on TCP 27017
and other ports from 27000 to 27099. A copy of the game is 3.7 GB for each player who fetches one. For
`site_server.py` it is the value `steam_downloads`, 0 unless you set it.

The relay expects exactly one IPv4 or IPv6 address on WebSocket upgrades.
IPv4 and its IPv4-mapped IPv6 form count together. If another proxy sits in
front of Caddy, the example counts that proxy. Verify the client address at
the last hop before enabling a multi-proxy setup.

Keep the [site headers and relay URL](README.md) consistent across both
editions. The private socket is for shared game traffic. Local hosting,
local identity and the local public download service stay on the player's
machine. The socket alone provides no public TLS certificate.

Run `python3 -B tests/browser/voice_transport.py` with aiohttp installed to
check direct connections, per-address and shared limits, and socket cleanup.
See [Caddy upstreams and headers](https://caddyserver.com/docs/caddyfile/directives/reverse_proxy)
and [request placeholders](https://caddyserver.com/docs/caddyfile/concepts#placeholders).

## Put the whole site on a server

`site_server.py` makes every setting from one file of values and installs a
version next to other sites. Three values have no default. The owner of the server
decides the third, `quiet_proxy_errors`, because it also changes other sites' messages (see below).

```json
{"host": "play.example.org", "address": "192.0.2.10", "quiet_proxy_errors": true, "match_ports": "28960-28971", "connections": 200}
```

```sh
python3 tools/web/site_server.py prepare values.json build/web-site relay-packages new-version
```

`new-version` then holds the pages, the relay, the packages, the settings, a list
of what runs (`RUNS.txt`) and the checksums of everything. Copy it to the server.
There, as root and inside that folder, `python3 site_server.py install` puts it
on, `check` looks at it, `back` returns to the version before and `off` takes
the site off. With `--dry-run` each says its steps and does nothing.

* A main file that does not read `caddy_sites` yet gets one `import` line at its end, and the folder if it is missing. `off` takes both away again, unless other sites have moved in there since.
* A step that fails undoes the ones before. Caddy's settings are saved, tested and compared: when any other site would change, they are not loaded.
* The site listens on `address` alone (`bind`), so nothing else that Caddy serves is there. A site that listens on every address, a private one for instance, stays off it.
* The firewall opens last, and only in ufw: TCP 80 and 443 and the match ports, for `address` alone. Before that, and again in `check`, the script asks at `address` for every other name in Caddy's settings, on 443 and 80. Anything beyond Caddy's empty answer for an unknown name stops the install and undoes it. The certificate of such a name is still shown there, because Caddy keeps one store of them; it holds only the public name. A name that the server's owner bound to `address` is only listed. Ports that are open already stay as they are.
* `off` closes the web ports first and then takes the site away, because a listener on every address would otherwise answer there. It closes only what this script opened. `back` refuses a version without a listener of its own.
* Caddy asks for the certificate when it reads the settings, before the ports are open, and again by itself some minutes later.
* A game stays on the version it began with. A version that nobody uses ends at the next install.
* The relay has to be one process. The key check, the hosted matches and the limits of each player are in its memory only.
* It runs under an account of its own, writes no file and reaches no private network.
* `check` also prints what the relay counted since its start: how joins, key checks, downloads and matches ended, connections, load and restarts. They are numbers with fixed names. `/counts` answers only on the relay's own socket, never to a request that came through the web server.
* An unexpected error leaves one line in the journal with its kind, the file and the line of the relay's code. Its message is left out, because it can hold what a player sent.
* Build both editions with the options below. `COD2_WEB_HTTP_MIRRORS` stays off, because the relay passes on what a joined server names.

```sh
emcmake cmake -S . -B build/web/release -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DCOD2_WEB_WASMFS=ON -DCOD2_WEB_WASMFS_GAME_WORKER=ON \
  -DCOD2_WEB_RELAY_PORTS=443 -DCOD2_WEB_ZPAM_PROXY=ON
cmake --build build/web/release --parallel
emcmake cmake -S . -B build/web/cod2x-release -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DCOD2_WEB_WASMFS=ON -DCOD2_WEB_WASMFS_GAME_WORKER=ON \
  -DCOD2_WEB_RELAY_PORTS=443 -DCOD2_WEB_ZPAM_PROXY=ON -DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1
cmake --build build/web/cod2x-release --parallel
python3 tools/web/check_release_input.py --stock build/web/release --cod2x build/web/cod2x-release
```

Nothing about a visitor is recorded. Caddy keeps no access log for a site unless
told to, but it writes the visitor's address and the requested address next to an
error, and a download that a player interrupts is one. That address names the
server somebody joined. The settings leave both out. Caddy sorts such messages by
kind and not by site, so messages of the reverse proxy for other sites on the
same server lose the visitor too. With `"quiet_proxy_errors": false` Caddy's main
settings stay as they are, and those two stay in its log. `RUNS.txt` then says so.

All files have the same names in every version, so a browser asks for them again
at each visit and gets a short "unchanged". Only fonts and the picture are kept
for a month.

## Serve direct zPAM downloads

When a CoD2x game requests a missing zPAM archive, the file host can
accept a native download while omitting the cross-origin header a browser
needs. To serve those requests on the game's HTTPS origin, add the following
handlers before the static site handler. Build both editions with
`-DCOD2_WEB_ZPAM_PROXY=ON` so they share the same launcher. The option
defaults to off. The site's own handler is used even if the relay passes on
server downloads, because the game asks for these two archives itself.

```caddyfile
@zpam {
    method GET HEAD
    path_regexp pack ^/zpam/main/((?i:zpam(_maps_v)?[0-9]+[.]iwd))$
    expression `{http.request.uri.query} == ""`
}
handle @zpam {
    rewrite * /zpam/main/{re.pack.1}
    reverse_proxy https://cod2x.me {
        header_up -*
        header_up Host cod2x.me
        header_up User-Agent CoD2x
        header_up Accept-Encoding identity
        header_up Range {http.request.header.Range}
        header_up If-Range {http.request.header.If-Range}
        header_down -Set-Cookie
        header_down -Location
        header_down Content-Type application/octet-stream
        header_down Content-Disposition attachment
    }
}
```

The proxy streams only the two archive name patterns used by
`Cod2x_ZpamDirectURL` from the fixed upstream. It preserves range requests
for interrupted downloads. The browser still verifies the downloaded IWD.
This zPAM option leaves Original and unrelated server downloads unchanged.

## Serve approved HTTP map and mod directories

Some game servers advertise an HTTP directory and require the browser
to use it. An HTTPS page cannot fetch these archives directly. Enable
`-DCOD2_WEB_HTTP_MIRRORS=ON` for both builds to request them from the
game site under `/iwd/<host[:port]>/<path>`. This works for Original
and CoD2x. The option defaults to off. HTTPS sources, loopback files,
URLs containing a query or credentials, and connections with a file
relay retain their existing handling.

Configure one fixed handler per approved directory before the static
site handler. The example accepts the IWD files directly under
`http://192.0.2.1:8080/www/mod/`. Replace the example address, port and
directory in the matcher, rewrite, upstream and Host header together.
Use a distinct matcher name for each handler. Caddy collapses repeated slashes for path matching.
For a server advertising `/www//mod/`, match `/www/mod/` but use
`/www//mod/{re.maps.1}` in the rewrite to preserve the original path.
Keep the upstream and directory fixed. Only the file name comes from the match.

```caddyfile
@maps {
	method GET HEAD
	path_regexp maps ^/iwd/192[.]0[.]2[.]1:8080/www/mod/([a-zA-Z0-9_!+~()\[\].-]+[.](?i:iwd))$
	expression `{http.request.uri.query} == ""`
}
handle @maps {
	rewrite * /www/mod/{re.maps.1}
	reverse_proxy http://192.0.2.1:8080 {
		header_up -*
		header_up Host 192.0.2.1:8080
		header_up User-Agent "CoD2 wwwdl"
		header_up Accept-Encoding identity
		header_up Range {http.request.header.Range}
		header_up If-Range {http.request.header.If-Range}
		header_down -Set-Cookie
		header_down -Location
		header_down Content-Type application/octet-stream
		header_down Content-Disposition attachment
	}
}
```

Leave unconfigured directories unavailable. Do not construct an upstream
from the request path or enable the local Internet file relay on a shared
site. The player can still download through the game connection when the
server supports it. The site uses HTTP for the last hop to these mirrors.
The game checks the received IWD against the server's advertised checksum.
