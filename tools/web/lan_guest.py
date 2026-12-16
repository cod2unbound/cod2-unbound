"""Serve a paired browser build on the guest's loopback relay."""
from dataclasses import dataclass
from ipaddress import IPv4Address, IPv4Network
from pathlib import Path

from aiohttp import web

from pair_site import GAME, HOME


@dataclass
class Guest:
    links: str
    routes: list


def prepare(args):
    if (args.bind != '127.0.0.1' or not 1 <= args.listen <= 65535 or
            len(args.list_server) != 1 or args.server or args.master or args.host_port is not None):
        raise ValueError('--join-site needs a loopback listener and one --list-server IPv4:port')
    host, port = args.list_server[0]
    address = IPv4Address(host)
    networks = ('10.0.0.0/8', '172.16.0.0/12', '192.168.0.0/16')
    if not address.is_loopback and not any(address in IPv4Network(net) for net in networks):
        raise ValueError('Use the LAN address from the host’s connect line')
    args.origin = f'http://127.0.0.1:{args.listen}'
    launcher = f'{args.origin}/?relay=ws://127.0.0.1:{args.listen}/route'
    links = f'First run  {launcher}#home\nJoin  {launcher}#join={address}:{port}'
    return Guest(links, pages(args.join_site))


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
            'Cross-Origin-Opener-Policy': 'same-origin',
            'Cross-Origin-Embedder-Policy': 'require-corp',
            'Cache-Control': 'no-cache',
        })
        if path.suffix in types:
            response.content_type = types[path.suffix]
        return response

    return [web.get(url, serve) for url in files]
