"""Provision a static multiplayer site with byte-identical operator-owned IWDs."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import tempfile


def provision(install, output, relay, cod2x_iwd=None, host_relay=None, servers=()):
    main = install / 'main'
    files = sorted(p for p in main.iterdir() if p.is_file() and
                   re.fullmatch(r'(?:localized_[a-z]+_)?iw_?\d+\.iwd', p.name, re.I))
    if not any(p.name.lower() == 'iw_00.iwd' for p in files):
        raise ValueError(f'No stock multiplayer installation in {main}')
    if cod2x_iwd is not None:
        if cod2x_iwd.name.lower() != 'iw_cod2x_01.iwd' or not cod2x_iwd.is_file():
            raise ValueError('Expected the CoD2x server archive iw_CoD2x_01.iwd')
        files.append(cod2x_iwd)
    dest = output / 'game-data'
    dest.mkdir(parents=True, exist_ok=True)
    records = []
    for path in files:
        with path.open('rb') as src:
            digest = hashlib.file_digest(src, 'sha256').hexdigest()
        target = dest / digest
        if not target.exists():
            with tempfile.NamedTemporaryFile(dir=dest, delete=False) as tmp:
                try:
                    with path.open('rb') as src:
                        shutil.copyfileobj(src, tmp)
                    tmp.flush()
                    with open(tmp.name, 'rb') as check:
                        if hashlib.file_digest(check, 'sha256').hexdigest() != digest:
                            raise ValueError(f'{path} changed while copying')
                    os.replace(tmp.name, target)
                finally:
                    Path(tmp.name).unlink(missing_ok=True)
        records.append(dict(path='main/' + path.name, size=target.stat().st_size, sha256=digest))
    manifest = dict(version=1, files=records, relay=relay)
    if servers:
        choices = [dict(name=name, relay=endpoint) for name, endpoint in servers]
        if relay and all(choice['relay'] != relay for choice in choices):
            choices.insert(0, dict(name='Default server', relay=relay))
        manifest['servers'] = choices
        manifest['relay'] = relay or choices[0]['relay']
    if host_relay:
        manifest['hostRelay'] = host_relay
    with tempfile.NamedTemporaryFile(mode='w', dir=dest, delete=False) as tmp:
        json.dump(manifest, tmp)
    os.replace(tmp.name, dest / 'manifest.json')
    print(f'Provisioned {len(records)} archives in {dest}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('install', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--relay', help='Same-host WebSocket endpoint for the dedicated server')
    parser.add_argument('--server', nargs=2, metavar=('NAME', 'RELAY'), action='append', default=[],
                        help='Offer a named join endpoint in the launcher (repeatable)')
    parser.add_argument('--host-relay', help='Local WebSocket endpoint for hosting a stock match')
    parser.add_argument('--cod2x-iwd', type=Path, help='Include the IWD supplied by the CoD2x server')
    args = parser.parse_args()
    provision(args.install, args.output, args.relay, args.cod2x_iwd, args.host_relay, args.server)
