"""Observe the first live objective using collision, controls and real script ticks."""
import argparse
import re
import io
import json
import struct
import os
from pathlib import Path
import subprocess
import sys

import sweep


def climb_track(raw):
    """Expand sparse root keys for Pmove, without extracting any animation files."""
    data = io.BytesIO(raw)
    version, frames, _, flags, rate = struct.unpack('<HHHBh', data.read(9))
    if version != 14 or flags != 2 or not 1 <= frames <= 257 or not 1 <= rate <= 1000:
        raise ValueError('invalid mantle animation')

    def keys(fmt):
        count, = struct.unpack('<H', data.read(2))
        if count > frames:
            raise ValueError('invalid mantle key count')
        indices = list(range(count))
        if 1 < count < frames:
            indices = list(struct.unpack('<'+('B' if frames <= 256 else 'H')*count,
                                         data.read(count*(1 if frames <= 256 else 2))))
        if count > 1 and (indices[0] or indices[-1] != frames-1 or sorted(set(indices)) != indices):
            raise ValueError('invalid mantle key indices')
        return [(i, struct.unpack('<'+fmt, data.read(struct.calcsize('<'+fmt)))) for i in indices]

    if any(v != (0,) for _, v in keys('h')):
        raise ValueError('unexpected mantle rotation')
    points = keys('fff')
    if len(points) < 2:
        raise ValueError('missing mantle motion')
    rows = []
    for (a, v), (b, w) in zip(points, points[1:]):
        for i in range(a, b):
            rows.append(tuple(x+(y-x)*(i-a)/(b-a) for x, y in zip(v, w)))
    return rate, rows+[points[-1][1]]


def climb_input(members):
    names = [f'mp_mantle_up_{i}' for i in range(57, 20, -6)]
    names += ['mp_mantle_over_high', 'mp_mantle_over_mid', 'player_mantle_over_low']
    data = []
    for name in names:
        rate, rows = climb_track(sweep.read_member(members['xanim/'+name], sweep.MIB))
        data.append(f'climb {name} {len(rows)-1} {rate}\n')
        data.extend(' '.join(f'{v:.9g}' for v in point)+'\n' for point in rows)
    return ''.join(data).encode('ascii')


def flight_input(members):
    """Match the weapon loader's surface order and times in seconds."""
    surfaces = ('Default Bark Brick Carpet Cloth Concrete Dirt Flesh Foliage Glass Grass '
                'Gravel Ice Metal Mud Paper Plaster Rock Sand Snow Water Wood Asphalt').split()
    rows = []
    for key in sorted(members):
        if not re.fullmatch(r'weapons/sp/[a-z0-9_-]{1,47}', key):
            continue
        data = sweep.read_member(members[key], 8201).split(b'\\')
        fields = dict(zip(data[1::2], data[2::2]))
        if not fields.get(b'projectileSpeed') or not float(fields[b'projectileSpeed']):
            continue
        speed, fuse = (float(fields.get(k) or 0) for k in (b'projectileSpeed', b'fuseTime'))
        burst = any(fields.get(k) for k in (b'projExplosionEffect', b'projExplosionSound'))
        values = [float(fields.get((axis+name+'Bounce').encode()) or 0)
                  for axis in ('parallel', 'perpendicular') for name in surfaces]
        rows.append(f"{key.split('/')[-1]} {speed:g} {fuse:g} {int(burst or float(fields.get(b'explosionRadius') or 0) > 0)} "
                    + str(int(fields.get(b'explosionInnerDamage') or 0)) + ' '
                    + ' '.join(f'{v:.9g}' for v in values)+'\n')
    return (str(len(rows))+'\n'+''.join(rows)).encode('ascii')


def report(lines):
    goal = next((s.split(' ', 3) for s in lines if s.startswith('walk-goal ')), None)
    stops = [s for s in lines if s.startswith(('stopped ', 'blocked ', 'failed '))]
    end = next((s.split() for s in lines if s.startswith('walk-end ')), None)
    result = {'stops': stops if len(stops) <= 8 else stops[:7]+stops[-1:], 'stop_count': len(stops)}
    post = next((s.split()[2] for s in lines if s.startswith('walk-post ')), None)
    if post:
        result['defensive_node'] = int(post)
    result['triggers'] = list(dict.fromkeys(s.split(' ', 2)[2] for s in lines if s.startswith('walk-trigger ')))
    via = [int(s.split()[2]) for s in lines if s.startswith('walk-via ')]
    if via:
        result['via_reached'] = via
    clearance = next((s.split()[1:] for s in lines if s.startswith('walk-clearance ')), None)
    if clearance:
        result.update(stalled_ticks=int(clearance[0]), linked_to=int(clearance[1]),
                      ahead=dict(zip(('stand', 'crouch', 'prone', 'raised'),
                                     (('open', 'world', 'entity')[int(v)] for v in clearance[2:]))))
    destination = next((s.split()[1] for s in lines if s.startswith('walk-destination ')), None)
    if destination and destination != '-':
        result['destination'] = destination
    if goal:
        result.update(first_tick=int(goal[1]), objective_id=int(goal[2]), objective=goal[3])
    if end:
        result.update(tick=int(end[1]), reason=end[2], travel=float(end[3]), contacts=int(end[4]),
                      path_steps=int(end[5]), nearest=float(end[6]), position=list(map(float, end[7:10])),
                      node=int(end[10]), goal_node=int(end[11]))
    else:
        result['reason'] = 'worker-error'
        tick = next((s.split()[1] for s in reversed(lines) if s.startswith('tick ')), None)
        if tick:
            result['tick'] = int(tick)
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


def via_node(text):
    number, _, posture = text.partition('/')
    if not number.isdecimal() or not 1 <= int(number) <= 65535 or posture not in ('', 'crouch', 'prone'):
        raise argparse.ArgumentTypeError('Expected a node slot, optionally followed by /crouch or /prone.')
    return int(number), ('', 'crouch', 'prone').index(posture)


def walk(exe, name, data, climbs, payload, ticks, recover=False, via=()):
    route = f'walk {ticks} {int(recover)} {len(via)}\n'
    route += ''.join(f'via {slot} {stance}\n' for slot, stance in via)
    command = [exe, str(len(data)), '0', '0', '0', '0', 'walk:maps/'+name]
    try:
        proc = subprocess.run(command, input=data+route.encode()+climbs+sweep.entity_input(data)+payload,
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
    parser.add_argument('--recover', action='store_true', help='Try low passages and low obstacles when stalled.')
    parser.add_argument('--via', action='append', type=via_node, default=[], metavar='SLOT[/STANCE]',
                        help='Approach a path node first. Repeat to follow a route on one map.')
    args = parser.parse_args()
    if args.via and (len(args.map or []) != 1 or len(args.via) > 64):
        parser.error('Use up to 64 approach nodes with one map.')
    members = sweep.catalogue(sweep.require_archives(args.data/'main'))
    maps = {m[1]: item for path, item in members.items() if (m := sweep.MAP.fullmatch(path))}
    if not 1 <= args.ticks <= 72000 or set(args.map or [])-maps.keys():
        parser.error('Choose an installed map and a tick limit between 1 and 72000.')
    climbs = climb_input(members) + flight_input(members)
    payload = sweep.load_scripts(members)
    bad = False
    for name in sorted(args.map or maps):
        if name.startswith(('movie_', 'slideshow_')) or name == 'credits':
            row = {'reason': 'presentation'}
        else:
            data = sweep.read_member(maps[name], 192*sweep.MIB)
            row = walk(args.build/'campaign_map', name, data, climbs, payload, args.ticks, args.recover, args.via)
            bad |= bool(row['exit'] or row.get('stop_count') or row['reason'] == 'worker-error')
        print(json.dumps(dict(name=name, **row)), flush=True)
        print(name, row['reason'], row.get('tick', ''), row.get('stops', [])[:1], file=sys.stderr, flush=True)
    return int(bad)


if __name__ == '__main__':
    sys.exit(main())
