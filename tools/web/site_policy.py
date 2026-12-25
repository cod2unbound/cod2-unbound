"""The content policy of the game site, in one place for every way it is served.

A page gets the hashes of its own inline scripts, so nothing else that ends up
in the page can run. It reaches the site and the site's relays. Only the
launcher reaches further. Print the lines for a site's Caddy settings with

    python3 tools/web/site_policy.py SITE --host play.example --caddy
"""
import argparse
import base64
import hashlib
import json
from pathlib import Path
import re
from urllib.parse import urlsplit

HEADER = 'Content-Security-Policy'
# Relays and stand-ins of a page that is served on this computer.
LOCAL = ('http://127.0.0.1:*', 'ws://127.0.0.1:*')


def inline_scripts(page):
    """The text of each script a browser runs from the page itself."""
    # The game page keeps the generated loader in a template, where it never runs.
    page = re.sub(r'<template\b.*?</template>', '', page, flags=re.S | re.I)
    page = re.sub(r'<!--.*?-->', '', page, flags=re.S)
    for attributes, text in re.findall(r'<script\b([^>]*)>(.*?)</script>', page, re.S | re.I):
        if not re.search(r'\ssrc\s*=', attributes, re.I) and text:
            yield text.replace('\r\n', '\n')


def relays(root, host):
    """The addresses of the site's relays. The page takes one on its own host name only, under these ports."""
    root = Path(root)
    script = root / 'game_launch.js'
    built = re.search(r"new Set\('([0-9,]+)'\.split", script.read_text('utf-8')) if script.is_file() else None
    ports = set(built[1].split(',') if built else ())
    for path in root.rglob('game-data/manifest.json'):
        listed = json.loads(path.read_text('utf-8'))
        for name in ('relay', 'hostRelay'):
            url = urlsplit(listed.get(name) or '')
            if url.scheme in ('wss', 'https') and url.hostname == host:
                ports.add(str(url.port or 443))
    # A browser that doesn't count wss: as the page's own address needs it by name.
    return [address for port in sorted(ports | {'443'}, key=int)
            for address in ([f'wss://{host}'] if port == '443' else [f'wss://{host}:{port}', f'https://{host}:{port}'])]


def services(page):
    """What the operator lets mods and leagues of a CoD2x game talk to, from the page's own tags."""
    found = re.findall(r'<meta\s+name="cod2x-(?:mod-service|match-service|mod-socket)"\s+content="([^"\s;,]+)"', page)
    return list(dict.fromkeys(f'{url.scheme}://{url.netloc}' for url in map(urlsplit, found)))


def policy(page='', reach=()):
    """The policy for one HTML page, or for any other file when `page` is empty. `reach` are the relays."""
    hashes = [f"'sha256-{base64.b64encode(hashlib.sha256(text.encode()).digest()).decode()}'"
              for text in inline_scripts(page)]
    rules = {
        'default-src': ["'none'"],
        # The game page checks the engine's bytes first and starts them from memory.
        'script-src': ["'self'", 'blob:', "'wasm-unsafe-eval'", *hashes],
        'worker-src': ["'self'", 'blob:'],
        'style-src': ["'self'", "'unsafe-inline'"],
        'font-src': ["'self'"],
        'img-src': ["'self'", 'data:', 'blob:'],
        'media-src': ["'self'", 'blob:'],
        # The launcher fetches a config from any address the player types, and
        # has the services in Settings > Privacy. The game reaches the relays,
        # which also pass on the maps and mods of other people's servers.
        'connect-src': ["'self'", *(['https:'] if 'id="launcher"' in page else []), *reach, *services(page)],
        # The starting card is the launcher in a frame of the game page.
        'frame-src': ["'self'"],
        'frame-ancestors': ["'self'"],
        'base-uri': ["'none'"],
        'form-action': ["'none'"],
    }
    return '; '.join(' '.join([name, *sources]) for name, sources in rules.items())


def policy_for(path, reach=LOCAL):
    path = Path(path)
    return policy(path.read_text('utf-8') if path.suffix == '.html' and path.is_file() else '', reach)


def site(root, host):
    """Each page of a site with its policy, by the path it is served at. The empty path stands for every other file."""
    root = Path(root)
    reach = relays(root, host)
    policies = {}
    for path in sorted(root.rglob('*.html')):
        url = '/' + path.relative_to(root).as_posix()
        policies[url] = policy_for(path, reach)
        if path.name == 'index.html':
            policies[url.removesuffix('index.html')] = policies[url]
    if not policies:
        raise ValueError('No pages found')
    return {**policies, '': policy(reach=reach)}


def caddy(policies):
    """The pages' own headers, and one for every other file. No address matches two of them."""
    pages = {url: value for url, value in policies.items() if url}
    lines = ['@notpages not path ' + ' '.join(pages), f'header @notpages {HEADER} "{policies[str()]}"']
    grouped = {}
    for url, value in pages.items():
        grouped.setdefault(value, []).append(url)
    for number, (value, urls) in enumerate(grouped.items(), 1):
        lines += [f'@page{number} path {" ".join(urls)}', f'header @page{number} {HEADER} "{value}"']
    return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('site', type=Path, help='The finished site')
    parser.add_argument('--host', required=True, help='The name the site is opened under')
    parser.add_argument('--caddy', action='store_true', help='Print Caddy settings instead of JSON')
    args = parser.parse_args()
    if not re.fullmatch(r'[a-z0-9-]+(\.[a-z0-9-]+)*', args.host):
        parser.error('Expected a host name such as play.example')
    policies = site(args.site, args.host)
    print(caddy(policies) if args.caddy else json.dumps(policies, indent=2))


if __name__ == '__main__':
    main()
