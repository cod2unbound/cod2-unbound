"""Observe the first live objective using collision, controls and real script ticks."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

import sweep


def report(lines):
    goal = next((s.split(' ', 3) for s in lines if s.startswith('walk-goal ')), None)
    stops = [s for s in lines if s.startswith(('stopped ', 'blocked ', 'failed '))]
    end = next((s.split() for s in lines if s.startswith('walk-end ')), None)
    result = {'stops': stops[:8], 'stop_count': len(stops)}
    result['triggers'] = list(dict.fromkeys(s.split(' ', 2)[2] for s in lines if s.startswith('walk-trigger ')))
    if goal:
        result.update(first_tick=int(goal[1]), objective_id=int(goal[2]), objective=goal[3])
    if end:
        result.update(tick=int(end[1]), reason=end[2], travel=float(end[3]), contacts=int(end[4]),
                      path_steps=int(end[5]), nearest=float(end[6]), position=list(map(float, end[7:10])),
                      node=int(end[10]), goal_node=int(end[11]))
    else:
        result['reason'] = 'worker-error'
    target = next((s.split()[2:] for s in lines if s.startswith('walk-target ')), None)
    if target:
        result['target'] = list(map(float, target))
    if goal:
        for line in lines:
            if not line.startswith('objective-state '):
                continue
            _, tick, index, state = line.split()
            if int(tick) >= result['first_tick'] and int(index) == result['objective_id'] and state == 'done':
                result.update(done_tick=int(tick))
                if end and not stops:
                    result['reason'] = 'completed'
                break
    return result


def walk(exe, name, data, payload, ticks):
    command = [exe, str(len(data)), '0', '0', '0', '0', 'walk:maps/'+name]
    try:
        proc = subprocess.run(command, input=data+f'walk {ticks}\n'.encode()+sweep.entity_input(data)+payload,
                              capture_output=True, timeout=180)
    except subprocess.TimeoutExpired as e:
        return {'reason': 'timeout', 'exit': 124, 'tail': (e.stdout or b'')[-256:].decode('ascii', 'replace')}
    lines = proc.stdout.decode('ascii', 'replace').splitlines()
    result = report(lines)
    result['exit'] = proc.returncode
    if proc.returncode or result['reason'] == 'worker-error':
        result.update(tail=lines[-5:], error=proc.stderr[-512:].decode('ascii', 'replace'))
    if result.get('stop_count'):
        result['source'] = proc.stderr[-384:].decode('ascii', 'replace').strip()
    if 'COD2_CAMPAIGN_WALK' in os.environ:
        sys.stderr.buffer.write(proc.stderr)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--data', type=Path, required=True)
    parser.add_argument('--ticks', type=int, default=2400)
    parser.add_argument('--map', action='append')
    args = parser.parse_args()
    members = sweep.catalogue(sweep.require_archives(args.data/'main'))
    maps = {m[1]: item for path, item in members.items() if (m := sweep.MAP.fullmatch(path))}
    if not 1 <= args.ticks <= 72000 or set(args.map or [])-maps.keys():
        parser.error('Choose an installed map and a tick limit between 1 and 72000.')
    payload = sweep.load_scripts(members)
    bad = False
    for name in sorted(args.map or maps):
        if name.startswith(('movie_', 'slideshow_')) or name == 'credits':
            row = {'reason': 'presentation'}
        else:
            data = sweep.read_member(maps[name], 192*sweep.MIB)
            row = walk(args.build/'campaign_map', name, data, payload, args.ticks)
            bad |= bool(row['exit'] or row.get('stop_count') or row['reason'] == 'worker-error')
        print(json.dumps(dict(name=name, **row)), flush=True)
        print(name, row['reason'], row.get('tick', ''), row.get('stops', [])[:1], file=sys.stderr, flush=True)
    return int(bad)


if __name__ == '__main__':
    sys.exit(main())
