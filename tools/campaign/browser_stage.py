#!/usr/bin/env python3
"""Prepare one private offline stage from a local game installation."""
import argparse
from pathlib import Path
import tempfile

from browser import textures
import progress
import sweep


def pack(game, build, name, skill, output):
    if output.resolve().is_relative_to(game.resolve()):
        raise ValueError('Choose an output file outside the game.')
    members, files, maps, stages, identity = progress.stock(game)
    if name not in maps:
        raise ValueError('Unknown campaign stage.')
    bsp = sweep.read_member(maps[name], 192*sweep.MIB)
    with tempfile.TemporaryDirectory() as folder:
        status = progress.profile(build, Path(folder), stages, identity)
    choices = progress.settings(stages, status, progress.replies(build, files))
    scripts = sweep.load_scripts(members, combat=True)
    colors = textures.atlas(bsp, sweep.require_archives(game/'main'))
    # The browser only sees the chosen map and mission catalogue. Keep
    # these private files separate from the page and the public build.
    with output.open('xb') as f:
        f.write(f'SP2 {len(bsp)} {name}\n'.encode('ascii'))
        f.write(bsp)
        f.write(f'{name} {skill}\n'.encode('ascii'))
        f.write(choices)
        f.write(sweep.entity_input(bsp))
        f.write(scripts)
        f.write(colors)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--data', type=Path, required=True)
    parser.add_argument('--build', type=Path, required=True, help='Native campaign worker directory')
    parser.add_argument('--map', required=True)
    parser.add_argument('--skill', type=int, choices=range(4), default=1)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    try:
        pack(args.data, args.build.resolve(), args.map, args.skill, args.output)
    except (OSError, KeyError, ValueError) as exc:
        parser.error(str(exc))
