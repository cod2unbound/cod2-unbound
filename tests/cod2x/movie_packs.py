#!/usr/bin/env python3
"""Prepare a private playback probe or compare two sets of console observations.

No client is started. See tests/cod2x/movie_packs.md for the two runs.
"""
import argparse
from pathlib import Path
import re
import zipfile

NATURAL = ('before', 'playing', 'next', 'chained', 'next2', 'menu')
EXPLICIT = ('clean', 'active', 'disconnected')
STAGES = NATURAL + EXPLICIT
MARKER = re.compile(r"(execing|couldn't exec) movieprobe_([a-z0-9]+)\.cfg$")
CONTROLS = dict(before=False, playing=True, chained=True, clean=False, active=True, disconnected=False)


def prepare(folder, first, second):
    for demo in first, second:
        if not re.fullmatch(r'[A-Za-z0-9_-]{1,48}', demo):
            raise ValueError('Use a simple recording name without a path or extension')
    if first.lower() == second.lower():
        raise ValueError('Choose two different recordings')
    folder.mkdir()
    main = folder / 'main'
    main.mkdir()
    (folder / 'movie').mkdir()
    with zipfile.ZipFile(folder / 'movie/movieprobe.iwd', 'x') as pack:
        for stage in STAGES:
            pack.writestr(f'movieprobe_{stage}.cfg', '// archive presence probe\n')

    def script(name, *lines):
        (main / f'probe_{name}.cfg').write_text('\n'.join(lines) + '\n')

    script('natural', 'exec movieprobe_before.cfg', 'set nextdemo "exec probe_next.cfg"',
           f'demo {first}', 'wait 5', 'exec movieprobe_playing.cfg')
    script('next', 'exec movieprobe_next.cfg', 'set nextdemo "exec probe_next2.cfg"',
           f'demo {second}', 'wait 5', 'exec movieprobe_chained.cfg')
    script('next2', 'exec movieprobe_next2.cfg', 'wait 45', 'exec movieprobe_menu.cfg')
    script('explicit', 'exec movieprobe_clean.cfg', 'set nextdemo ""',
           f'demo {first}', 'wait 5', 'exec movieprobe_active.cfg', 'wait 5', 'disconnect')
    script('after', 'exec movieprobe_disconnected.cfg')


def observations(lines):
    rows = []
    for line in lines:
        match = MARKER.fullmatch(line.strip())
        if match:
            rows.append((match[2], match[1] == 'execing'))
    if tuple(stage for stage, _ in rows) != STAGES:
        raise ValueError('Expected exactly one observation per stage, natural run then explicit run')
    results = dict(rows)
    for stage, expected in CONTROLS.items():
        if results[stage] != expected:
            raise ValueError(f'Invalid control at {stage}. Check the movie folder, recordings and clean start')
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='action', required=True)
    make = commands.add_parser('prepare')
    make.add_argument('folder', type=Path)
    make.add_argument('first')
    make.add_argument('second')
    compare = commands.add_parser('compare')
    compare.add_argument('reference', type=Path)
    compare.add_argument('candidate', type=Path)
    args = parser.parse_args()
    try:
        if args.action == 'prepare':
            prepare(args.folder, args.first, args.second)
            return 0
        reference, candidate = [observations(file.read_text().splitlines())
                                for file in (args.reference, args.candidate)]
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print('stage        reference candidate')
    for stage in STAGES:
        print(f'{stage:12}', *('present' if row[stage] else 'absent' for row in (reference, candidate)))
    return int(reference != candidate)


if __name__ == '__main__':
    raise SystemExit(main())
