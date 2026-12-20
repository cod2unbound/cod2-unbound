#!/usr/bin/env python3
"""Test content for hosting custom maps and mods, made from the licensed game data at run time.

Writes into OUTPUT (which must not exist):

  unbound_pack.iwd     a map pack with one map, mp_unbound_yard: the stock Toujane's map
                       file and level script under a new name, and an arena file naming it
  unboundmod/          a mod folder: description.txt and z_unboundmod.iwd with one game
                       type of its own, unbtdm (the stock Team Deathmatch script, renamed,
                       with a description file naming it "Unbound TDM")
  fixture.json         names, sizes and SHA-256 of both archives

Nothing here is committed: the files are the game's own, renamed, and stay in the test's
output folder. No outside mod is used.

  custom_content_fixture.py --data ~/Games/CoD2 OUTPUT
"""
import argparse
import hashlib
import json
from pathlib import Path
import sys
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.game_data import require_archives

MAP = 'mp_unbound_yard'
GAMETYPE = 'unbtdm'
STAMP = (2026, 12, 18, 0, 0, 0)


def read_stock(data, name):
    # Later archives win, as in the game.
    for archive in sorted((data / 'main').glob('iw_*.iwd'), reverse=True):
        with zipfile.ZipFile(archive) as z:
            if name in z.namelist():
                return z.read(name)
    raise SystemExit(f'the game data has no {name}')


def write(archive, files):
    with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED) as z:
        for name in sorted(files):
            info = zipfile.ZipInfo(name, date_time=STAMP)
            info.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(info, files[name])
    return {'name': archive.name, 'bytes': archive.stat().st_size, 'sha256': hashlib.sha256(archive.read_bytes()).hexdigest()}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument('--data', type=Path, help='the licensed game folder (its main holds iw_00.iwd and up)')
    source.add_argument('--synthetic', action='store_true', help='write small metadata-only archives for launcher tests')
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    out = args.output.resolve()
    if out.exists():
        raise SystemExit(f'{out} exists; use a new folder')
    if args.synthetic:
        bsp, level, script = b'fixture BSP', b'fixture level', b'fixture game type'
    else:
        data = args.data.expanduser().resolve()
        require_archives(data / 'main')
        bsp = read_stock(data, 'maps/mp/mp_toujane.d3dbsp')
        level = read_stock(data, 'maps/mp/mp_toujane.gsc')
        script = read_stock(data, 'maps/mp/gametypes/tdm.gsc')
    (out / 'unboundmod').mkdir(parents=True)
    arena = (f'{{\n\tmap\t\t\t"{MAP}"\n\tlongname\t"Unbound Yard"\n\tgametype\t"dm tdm sd hq ctf {GAMETYPE}"\n}}\n').encode()
    pack = write(out / 'unbound_pack.iwd', {
        f'maps/mp/{MAP}.d3dbsp': bsp,
        f'maps/mp/{MAP}.gsc': level,
        'mp/unbound_yard.arena': arena,
    })
    (out / 'unboundmod/description.txt').write_bytes(b'Unbound Test Mod\n')
    mod = write(out / 'unboundmod/z_unboundmod.iwd', {
        f'maps/mp/gametypes/{GAMETYPE}.gsc': script,
        f'maps/mp/gametypes/{GAMETYPE}.txt': b'"Unbound TDM" team\n',
    })
    record = {'map': MAP, 'gametype': GAMETYPE, 'pack': pack, 'mod': {'folder': 'unboundmod', **mod}}
    (out / 'fixture.json').write_text(json.dumps(record, indent=2) + '\n')
    print(json.dumps(record))


if __name__ == '__main__':
    main()
