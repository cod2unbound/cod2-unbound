#!/usr/bin/env python3
"""Run a local campaign stage with its scripts in the native client."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

import sweep


def catalogue(game, stage):
    members = sweep.catalogue(sweep.require_archives(game/'main'))
    bsp = sweep.read_member(members[f'maps/{stage}.d3dbsp'], 192*sweep.MIB)
    return sweep.entity_input(bsp) + sweep.load_scripts(members)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--map', default='moscow', help='Campaign stage name')
    parser.add_argument('--client', type=Path, required=True, help='Native campaign executable')
    parser.add_argument('--data', type=Path, required=True, help='Local game folder')
    parser.add_argument('--check', action='store_true', help='Walk a fixed route silently and save two pictures')
    parser.add_argument('--skip', action='store_true', help='Exercise skipping a briefing in check mode')
    parser.add_argument('--output', type=Path, required=True, help='Private output directory')
    args = parser.parse_args()
    if not os.environ.get('COD2_MAC_SHADER_CACHE') or os.environ.get('COD2_MAC_APPROXIMATE_SHADERS'):
        parser.error('prepare the native shader cache first')
    game = args.data.resolve()
    try:
        if not sweep.MAP.fullmatch(f'maps/{args.map}.d3dbsp'):
            parser.error('invalid map name')
        payload = catalogue(game, args.map)
    except (OSError, KeyError, ValueError, subprocess.TimeoutExpired) as exc:
        parser.error(str(exc))
    args.output.mkdir(parents=True, exist_ok=True)
    home = Path(tempfile.mkdtemp(prefix='campaign-', dir=args.output.resolve()))
    env = dict(os.environ, HOME=str(home), CFFIXED_USER_HOME=str(home),
               COD2_CAMPAIGN_HOME=str(home), COD2_CAMPAIGN_MAP=args.map,
               COD2X_TEST_SERVICE_URL='http://127.0.0.1:9',
               COD2X_TEST_UPDATER_ADDRESS='127.0.0.1:9',
               COD2X_TEST_UPDATER_URL='http://127.0.0.1:9/api/updater/check')
    cmd = [str(args.client.resolve()), str(game)]
    if args.skip and not (args.check and args.map.startswith(('movie_', 'slideshow_'))):
        parser.error('--skip requires --check and a presentation stage')
    env.pop('COD2_CAMPAIGN_SKIP', None)
    if args.skip:
        env['COD2_CAMPAIGN_SKIP'] = '1'
    if args.check:
        env.update(SDL_AUDIODRIVER='dummy', COD2_SETUP_NONINTERACTIVE='1', COD2_CRASH_NOPOPUP='1')
        (home/'.cod2').mkdir()
        (home/'.cod2/preferences').write_text('codkey=000000000000000086D3\n')
        cmd.append('--check')
    print('Campaign output', home, file=sys.stderr, flush=True)
    rc = subprocess.run(cmd, input=payload, cwd=home, env=env).returncode
    if args.check and not rc and not args.map.startswith(('movie_', 'slideshow_')):
        shots = sorted((home/'main/screenshots').glob('shot*.jpg'))
        if len(shots) != 2 or any(p.stat().st_size < 1024 for p in shots) or shots[0].read_bytes() == shots[1].read_bytes():
            parser.error('expected two distinct game captures')
    return rc


if __name__ == '__main__':
    sys.exit(main())
