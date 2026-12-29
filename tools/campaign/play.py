#!/usr/bin/env python3
"""Start a local Moscow walk using the mission VM's opening frame."""
import argparse
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile

import sweep


def opening(build, game):
    members = sweep.catalogue(sweep.require_archives(game/'main'))
    bsp = sweep.read_member(members['maps/moscow.d3dbsp'], 192*sweep.MIB)
    payload = sweep.entity_input(bsp) + sweep.load_scripts(members)
    state = sweep.run_script(build/'campaign_script', 'moscow', payload)
    if state['exit'] or not state['compiled'] or not state['first_wait']:
        raise ValueError(f"Moscow did not reach a wait ({state['result']})")
    fields = [float(x) for x in state['opening'].split()]
    if len(fields) != 14 or not all(map(math.isfinite, fields)):
        raise ValueError('invalid opening frame')
    print(f"Moscow VM at tick {state['tick']}, first wait {state['first_wait']}, "
          f"{state['result']}", file=sys.stderr, flush=True)
    return state['opening']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, required=True, help='Headless campaign build')
    parser.add_argument('--client', type=Path, required=True, help='Native campaign executable')
    parser.add_argument('--data', type=Path, required=True, help='Local game folder')
    parser.add_argument('--check', action='store_true', help='Walk a fixed route silently and save two pictures')
    parser.add_argument('--output', type=Path, required=True, help='Private output directory')
    args = parser.parse_args()
    if not os.environ.get('COD2_MAC_SHADER_CACHE') or os.environ.get('COD2_MAC_APPROXIMATE_SHADERS'):
        parser.error('prepare the native shader cache first')
    game = args.data.resolve()
    try:
        frame = opening(args.build.resolve(), game)
    except (OSError, KeyError, ValueError, subprocess.TimeoutExpired) as exc:
        parser.error(str(exc))
    args.output.mkdir(parents=True, exist_ok=True)
    home = Path(tempfile.mkdtemp(prefix='campaign-', dir=args.output.resolve()))
    env = dict(os.environ, HOME=str(home), CFFIXED_USER_HOME=str(home),
               COD2_CAMPAIGN_HOME=str(home), COD2_CAMPAIGN_OPENING=frame,
               COD2X_TEST_SERVICE_URL='http://127.0.0.1:9',
               COD2X_TEST_UPDATER_ADDRESS='127.0.0.1:9',
               COD2X_TEST_UPDATER_URL='http://127.0.0.1:9/api/updater/check')
    cmd = [str(args.client.resolve()), str(game)]
    if args.check:
        env.update(SDL_AUDIODRIVER='dummy', COD2_SETUP_NONINTERACTIVE='1', COD2_CRASH_NOPOPUP='1')
        (home/'.cod2').mkdir()
        (home/'.cod2/preferences').write_text('codkey=000000000000000086D3\n')
        cmd.append('--check')
    print('Campaign output', home, file=sys.stderr, flush=True)
    rc = subprocess.call(cmd, cwd=home, env=env)
    if args.check and not rc:
        shots = sorted((home/'main/screenshots').glob('shot*.jpg'))
        if len(shots) != 2 or any(p.stat().st_size < 1024 for p in shots) or shots[0].read_bytes() == shots[1].read_bytes():
            parser.error('expected two distinct game captures')
    return rc


if __name__ == '__main__':
    sys.exit(main())
