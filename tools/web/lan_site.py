"""Serve a paired browser build on a local host or guest relay."""
from dataclasses import dataclass
from ipaddress import IPv4Address, IPv4Network
from pathlib import Path
import re
from urllib.parse import urlsplit

from aiohttp import web

from pair_site import GAME, HOME
from site_policy import HEADER, policy_for


@dataclass
class LanSite:
    links: str
    routes: list
    invited: frozenset[str] = frozenset()


def lan_address(value):
    address = IPv4Address(value)
    networks = ('10.0.0.0/8', '172.16.0.0/12', '192.168.0.0/16')
    if not address.is_loopback and not any(address in IPv4Network(net) for net in networks):
        raise ValueError('Use a private LAN IPv4 address')
    return str(address)


def download_instructions(directory):
    # The game appends the archive path. The guest relay uses a directory
    # prefix ending in a slash. Neither address belongs in the launcher URL.
    address = directory.removesuffix('/')
    url = urlsplit(address)
    if (len(address) > 200 or not url.hostname or url.port == 0 or
            not re.fullmatch(r'https?://[a-z0-9._~:/%-]+', address, re.ASCII | re.IGNORECASE)):
        raise ValueError('Use a plain HTTP(S) download directory such as http://192.168.1.5:18836/cod2')
    return ('Before starting the map, enter these lines in the game console for your file server\n'
            '/set sv_allowDownload 1\n'
            '/set sv_wwwDownload 1\n'
            f'/set sv_wwwBaseURL "{address}"\n'
            '/set sv_wwwDlDisconnected 0\n'
            'Ask guests to add this option to their --join-site command\n'
            f'--download-base {directory}\n')


def prepare(args):
    if args.bind != '127.0.0.1' or not 1 <= args.listen <= 65535 or args.server or args.master:
        raise ValueError('A LAN site needs a loopback listener without --server or --master')
    args.origin = f'http://127.0.0.1:{args.listen}'
    relay = f'ws://127.0.0.1:{args.listen}'
    launcher = f'{args.origin}/?relay={relay}/route'
    if args.download_base:
        if args.host_site:
            args.download_base = args.download_base.rstrip('/') + '/'
        elif not args.download_base.endswith('/'):
            args.download_base += '/'
    if args.host_site:
        if args.list_server or not args.host_port or not 1 <= args.host_port <= 65535 or not args.invite:
            raise ValueError('--host-site needs --host-port and --invite, without --list-server')
        address = lan_address(args.host_bind)
        invited = frozenset(map(lan_address, args.invite))
        if any(IPv4Address(ip).is_loopback != IPv4Address(address).is_loopback for ip in invited):
            raise ValueError('Use --host-bind with the LAN address of the hosting computer')
        instructions = download_instructions(args.download_base) if args.download_base else ''
        links = (f'Host  {launcher}&hostRelay={relay}/host#home\n'
                 f'{instructions}'
                 f'After the map opens, invite players with this line\nconnect {address}:{args.host_port}')
        return LanSite(links, pages(args.host_site), invited)

    if len(args.list_server) != 1 or args.host_port is not None or args.invite:
        raise ValueError('--join-site needs one --list-server IPv4:port')
    host, port = args.list_server[0]
    links = f'First run  {launcher}#home\nJoin  {launcher}#join={lan_address(host)}:{port}'
    if not args.local_cod2x_identity:
        links += ('\nSome CoD2x servers require native identity. On macOS, use '
                  '--local-cod2x-identity as described in tools/web/README.md.')
    return LanSite(links, pages(args.join_site))


def pages(directory):
    # Only serve the files pair_site publishes. Never expose a directory
    # listing, a game installation or other files alongside the build.
    root = Path(directory).resolve()
    names = ['index.html', *HOME]
    for edition in ('stock', 'cod2x'):
        names.extend(f'{edition}/{name}' for name in GAME)
        worker = f'{edition}/cod2.worker.js'
        if (root / worker).is_file():
            names.append(worker)
    files = {}
    for name in names:
        path = (root / name).resolve()
        if not path.is_relative_to(root) or not path.is_file():
            raise ValueError(f'Expected a paired site. Missing local file {name}')
        files['/' + name] = path
    files['/'] = files['/index.html']

    # Windows can get these types from local file associations.
    types = {'.wasm': 'application/wasm', '.js': 'text/javascript', '.css': 'text/css',
             '.html': 'text/html', '.svg': 'image/svg+xml'}

    async def serve(request):
        path = files[request.path]
        response = web.FileResponse(path, headers={
            HEADER: policy_for(path, local=True),
            'Cross-Origin-Opener-Policy': 'same-origin',
            'Cross-Origin-Embedder-Policy': 'require-corp',
            'Cache-Control': 'no-cache',
        })
        if path.suffix in types:
            response.content_type = types[path.suffix]
        return response

    return [web.get(url, serve) for url in files]
