"""Replay a dense stock workload and compare every decision."""
import argparse
import json
from pathlib import Path
import subprocess

import sweep


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    parser.add_argument('game', type=Path)
    parser.add_argument('--log', type=Path, help='Keep the decision log locally')
    args = parser.parse_args()
    members = sweep.catalogue(sweep.require_archives(args.game/'main'))
    data = sweep.read_member(members['maps/duhoc_assault.d3dbsp'], 192*sweep.MIB)
    expected = sweep.map_info(data)[0]['actor_']
    previous = None
    for mode in ('nav:fight', 'nav:log', 'nav:log'):
        run = subprocess.run([args.build/'campaign_map', str(len(data)), '0', '0', '0', '0', mode],
                             input=data, capture_output=True, timeout=180, check=True)
        row = json.loads(run.stdout)
        print(json.dumps(row, sort_keys=True), flush=True)
        if (row['actors'] != expected or row['ticks'] != 100 or not row['moves'] or
                not row['shots'] or not row['deaths'] or not row['peak_rss_bytes']):
            raise ValueError('incomplete fight')
        if mode == 'nav:fight':
            digest = row['digest']
        elif digest != row['digest'] or (previous is not None and previous != run.stderr):
            raise ValueError('decision logs differ')
        else:
            previous = run.stderr
    if args.log:
        args.log.write_bytes(previous)


if __name__ == '__main__':
    main()
