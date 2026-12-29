"""Compare two successive loads and a return visit with fresh processes."""
import json
from pathlib import Path
import subprocess
import sys

import sweep


def main(build, data, names):
    members = sweep.catalogue(sweep.require_archives(data/'main'))
    exe = build/'campaign_map'
    args, inputs, expected = [exe], [], []
    for name in names:
        bsp = sweep.read_member(members[f'maps/{name}.d3dbsp'], 192*sweep.MIB)
        _, starts = sweep.map_info(bsp)
        row = sweep.run_map(exe, bsp, starts[0], 'wjwd')
        if row.pop('exit') or row.get('ticks') != 4:
            raise RuntimeError(f'{name} failed alone')
        expected.append(row)
        args.extend([str(len(bsp)), *map(str, starts[0]), 'wjwd'])
        inputs.append(bsp)
    run = subprocess.run(args, input=b''.join(inputs), stdout=subprocess.PIPE,
                         timeout=90, check=True)
    if [json.loads(line) for line in run.stdout.splitlines()] != expected:
        raise RuntimeError('map state leaked across a transition')
    print('PASS', ' -> '.join(names), 'matched isolated runs')


if __name__ == '__main__':
    main(Path(sys.argv[1]), Path(sys.argv[2]), ['moscow', 'movie_africa', 'moscow'])
