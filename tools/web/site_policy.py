"""The content policy of the game site, in one place for every way it is served.

A page gets the hashes of its own inline scripts, so nothing else that ends up
in the page can run. Print the lines for a site's Caddy settings with

    python3 tools/web/site_policy.py SITE --caddy
"""
import argparse
import base64
import hashlib
import json
from pathlib import Path
import re

HEADER = 'Content-Security-Policy'


def inline_scripts(page):
    """The text of each script a browser runs from the page itself."""
    # The game page keeps the generated loader in a template, where it never runs.
    page = re.sub(r'<template\b.*?</template>', '', page, flags=re.S | re.I)
    page = re.sub(r'<!--.*?-->', '', page, flags=re.S)
    for attributes, text in re.findall(r'<script\b([^>]*)>(.*?)</script>', page, re.S | re.I):
        if not re.search(r'\ssrc\s*=', attributes, re.I) and text:
            yield text.replace('\r\n', '\n')


def policy(page='', local=False):
    """The policy for one HTML page, or for any other file when `page` is empty."""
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
        # Relays, a config's address, a file host. A page opened over HTTPS
        # reaches none of them, and nothing in a home network, without TLS.
        'connect-src': ["'self'", 'https:', 'wss:', *(['http:', 'ws:'] if local else [])],
        # The starting card is the launcher in a frame of the game page.
        'frame-src': ["'self'"],
        'frame-ancestors': ["'self'"],
        'base-uri': ["'none'"],
        'form-action': ["'none'"],
    }
    return '; '.join(' '.join([name, *sources]) for name, sources in rules.items())


def policy_for(path, local=False):
    path = Path(path)
    page = path.read_text('utf-8') if path.suffix == '.html' and path.is_file() else ''
    return policy(page, local)


def site(root, local=False):
    """Each page of a site with its policy, by the path it is served at."""
    root = Path(root)
    policies = {}
    for path in sorted(root.rglob('*.html')):
        url = '/' + path.relative_to(root).as_posix()
        policies[url] = policy_for(path, local)
        if path.name == 'index.html':
            policies[url.removesuffix('index.html')] = policies[url]
    if not policies:
        raise ValueError('No pages found')
    return policies


def caddy(policies):
    """The pages' own headers, and one for every other file. No address matches two of them."""
    lines = ['@notpages not path ' + ' '.join(policies), f'header @notpages {HEADER} "{policy()}"']
    grouped = {}
    for url, value in policies.items():
        grouped.setdefault(value, []).append(url)
    for number, (value, urls) in enumerate(grouped.items(), 1):
        lines += [f'@page{number} path {" ".join(urls)}', f'header @page{number} {HEADER} "{value}"']
    return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('site', type=Path, help='The finished site')
    parser.add_argument('--caddy', action='store_true', help='Print Caddy settings instead of JSON')
    args = parser.parse_args()
    policies = site(args.site)
    print(caddy(policies) if args.caddy else json.dumps(policies, indent=2))


if __name__ == '__main__':
    main()
