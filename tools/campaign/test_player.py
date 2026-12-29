"""Run unarmed player commands twice and compare every tick on a stock BSP."""
import math
from pathlib import Path
import subprocess
import sys

import sweep


def trace(build, data, route, start=None):
    mode = 'tracefrom:' if start is not None else 'trace:'
    if start is None:
        start = sweep.map_info(data)[1][0]
    command = [build/'campaign_map', str(len(data)), *map(str, start), mode + route]
    result = subprocess.run(command, input=data, stdout=subprocess.PIPE, timeout=30, check=True)
    ticks = [tuple(map(float, s.split())) for s in result.stdout.splitlines()]
    if len(ticks) != len(route) or any(t[0] != i or len(t) != 11 or
                                       not all(map(math.isfinite, t)) for i, t in enumerate(ticks, 1)):
        raise ValueError('incomplete player trace')
    return ticks


def main(build, game):
    members = sweep.catalogue(sweep.require_archives(game/'main'))
    data = sweep.read_member(members['maps/moscow.d3dbsp'], 192*sweep.MIB)
    # Approach the low wall without pressing jump. Even a failed ledge
    # search formats a diagnostic through the shared thread-local buffer.
    ledge = (-871, -49, -53, 0)
    if trace(build, data, 'w'*20, ledge) != trace(build, data, 'w'*20, ledge):
        raise ValueError('ledge approach diverged')
    print('PASS ledge approach')
    for route in ['.'*20, '.'*12 + 'w'*32 + '.'*12, '.'*12 + 'j'*6 + 'w'*8,
                  '.'*12 + 'c'*18 + '.'*18, '.'*12 + 'x' + '.'*28,
                  '.'*12 + 'p'*32 + '.'*32, '.'*12 + 'w'*6 + '.'*10 + 'p'*32 + '.'*32]:
        first = trace(build, data, route)
        if trace(build, data, route) != first:
            raise ValueError('replay diverged')
        if not first[-1][9]:
            raise ValueError('player did not settle')
        if 'w' in route and math.dist(first[11][1:3], first[-1][1:3]) < 12:
            raise ValueError('no forward movement')
        if 'j' in route and abs(first[-1][7] - first[11][7]) < 80:
            raise ValueError('turn lost')
        if 'x' in route and not any(t[6] > 0 and not t[9] for t in first[12:]):
            raise ValueError('jump lost')
        if 'p' in route and 'w' not in route:
            if min(t[8] for t in first) != 60 or not first[20][10] == 65536:
                raise ValueError('prone obstruction lost')
            print('PASS blocked prone at start')
            continue
        for key, height in [('c', 40), ('p', 11)]:
            if key in route and (min(t[8] for t in first) != height or first[-1][8] != 60):
                raise ValueError('stance lost')
        print('PASS', route, len(first), 'matching ticks')


if __name__ == '__main__':
    main(Path(sys.argv[1]), Path(sys.argv[2]))
