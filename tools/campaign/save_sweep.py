"""Compare complete campaign frames and command streams across worker lifetimes."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

import save_fixture
import sweep


def worker(build, home, name, payload, mode, route, at=0, skill=1, bsp=b'', identity=None):
    command = [build/'campaign_map']
    if bsp:
        command.extend([str(len(bsp)), '0', '0', '0', '0'])
    command.append('nav:checkpoint' if bsp else 'checkpoint')
    header = f'{name} {mode} {skill} {at} {route or "-"}\n'.encode('ascii')
    if identity is None:
        digest = hashlib.sha256(bsp)
        digest.update(payload)
        identity = digest.digest()
    env = dict(os.environ, COD2_CAMPAIGN_HOME=str(home.resolve()))
    return subprocess.run(command, input=bsp+header+identity+payload, env=env,
                          capture_output=True, timeout=60)


def lines(result):
    if result.returncode:
        raise ValueError(f'worker exit {result.returncode}: {result.stderr[:1200]!r} {result.stdout[-300:]!r}')
    return result.stdout.decode('ascii', 'replace').splitlines()


def frames(output):
    return [s for s in output if s.startswith('frame ')]


def stream(output, marker):
    # Include VM events that could be emitted and removed within one tick.
    # The frame lines carry digests of the world and the host command queue.
    start = output.index(marker)+1
    return [s for s in output[start:] if not s.startswith('saved ')]


def compare(build, home, name, data, scripts, scripted=False, fixture=False):
    payload = sweep.entity_input(data) + scripts
    route = '.wjl.e..'
    if scripted:
        route = '.' * 100
    at = 0 if not fixture and name.startswith('movie_') else 2
    skill = 3 if fixture else 1
    # Authored saves affect issavesuccessful() on the next tick. Give
    # their uninterrupted control a private slot so it sees the same result.
    with tempfile.TemporaryDirectory(dir=home) as tmp:
        mode = 'save' if scripted or fixture else 'run'
        control = lines(worker(build, Path(tmp), name, payload, mode, route, bsp=data, skill=skill))
        control = [s for s in control if not s.startswith('saved ')]
    requested = 0 if scripted or fixture else at or 0xffffffff
    before = lines(worker(build, home, name, payload, 'save', route, requested, bsp=data, skill=skill))
    if [s for s in before if not s.startswith('saved ')] != control:
        raise ValueError('publishing the checkpoint changed the run')
    saved = [s for s in before if s.startswith('saved ')]
    if scripted and saved:
        at = int(saved[-1].split()[1])
        saved = saved[-1:]
    if len(saved) != 1 or int(saved[0].split()[1]) != at or not int(saved[0].split()[2]):
        raise ValueError(f'no archived wait at tick {at}: {saved}')
    after = lines(worker(build, home, name, payload, 'load', route[at:], bsp=data, skill=skill))
    if (f'restored {at}' not in after or len(frames(before)) != len(route) or at >= len(route) or
            stream(before, saved[0]) != stream(after, f'restored {at}')):
        raise ValueError('state or event stream differs')
    if fixture and ('transition 6 next' not in after or int(saved[0].split()[2]) < 4 or
                    any(s.split()[3] != 'live' for s in frames(before))):
        raise ValueError('synthetic wait or transition failed')
    blocked = [s for s in before if s.startswith('blocked ')]
    return dict(name=name, blocked=len(blocked), first_blocked=next(iter(blocked), None),
                scripts='fixture' if fixture else 'stock', checkpoint=at, waits=int(saved[0].split()[2]),
                matched=len(route)-at, stop=next((s for s in before if s.startswith('stopped ')), None),
                live_ticks=sum(s.split()[3] == 'live' for s in frames(after)),
                trace=hashlib.sha256('\n'.join(frames(after)).encode()).hexdigest())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    parser.add_argument('game', type=Path)
    parser.add_argument('--map')
    options = parser.add_mutually_exclusive_group()
    options.add_argument('--fixture', action='store_true',
                        help='Use synthetic VM waits with real map geometry and entity records')
    options.add_argument('--scripted', action='store_true', help='Use the script checkpoint during the first 100 ticks')
    parser.add_argument('--require-live', action='store_true', help='Fail if an unsupported call stops the VM')
    args = parser.parse_args()
    members = sweep.catalogue(sweep.require_archives(args.game/'main'))
    maps = {m[1]: item for path, item in members.items() if (m := sweep.MAP.fullmatch(path))}
    if len(maps) != 39 or (args.map and args.map not in maps):
        parser.error('expected the 39 stock stages')
    scripts = None if args.fixture else sweep.load_scripts(members)
    bad = 0
    with tempfile.TemporaryDirectory(dir=args.build) as tmp:
        for name in sorted(maps) if not args.map else [args.map]:
            try:
                data = sweep.read_member(maps[name], 192*sweep.MIB)
                source = save_fixture.scenario(name) if args.fixture else scripts
                row = compare(args.build, Path(tmp), name, data, source, args.scripted, args.fixture)
                if args.require_live and row['live_ticks'] != row['matched']:
                    bad += 1
            except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
                row = dict(name=name, error=str(exc))
                bad += 1
            print(json.dumps(row, sort_keys=True), flush=True)
    return int(bool(bad))


if __name__ == '__main__':
    sys.exit(main())
