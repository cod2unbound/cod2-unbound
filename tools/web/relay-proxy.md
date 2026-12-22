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

## Serve direct zPAM downloads

When a CoD2x game requests a missing zPAM archive, the file host can
accept a native download while omitting the cross-origin header a browser
needs. To serve those requests on the game's HTTPS origin, add the following
handlers before the static site handler. Build both editions with
`-DCOD2_WEB_ZPAM_PROXY=ON` so they share the same launcher. The option
defaults to off. A relay that already provides archive downloads takes
precedence.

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
Original and unrelated server download URLs retain their usual handling.
