"""Audit every stock route with the campaign compiler and independent counts."""
import collections
import json
import math
from pathlib import Path
import re
import subprocess
import sys
import tempfile

import save_sweep as replay
import sweep
import vehicle_data


def route_exercise(nodes):
    named = {n[b'targetname']: n for n in nodes}
    counts = collections.Counter(n[b'targetname'] for n in nodes)
    links = []
    for a in nodes:
        b = named.get(a.get(b'target'))
        if not b or counts[a[b'targetname']] != 1 or counts[b[b'targetname']] != 1:
            continue
        length = math.dist(tuple(map(float, a[b'origin'].split())), tuple(map(float, b[b'origin'].split())))
        if length > 1:
            links.append((abs(length-100), a[b'targetname'], b[b'targetname']))
    _, start, end = min(links)
    if not all(re.fullmatch(rb'[A-Za-z0-9_]+', name) for name in (start, end)):
        raise ValueError('unsafe node name in test input')
    return f"""
        cars = getentarray("script_vehicle","classname");
        car = cars[0];
        here = getvehiclenode("{start.decode()}","targetname");
        next = getvehiclenode("{end.decode()}","targetname");
        car attachpath(here);
        car setorigin(here.origin);
        car setwaitnode(next);
        car setspeed(10,0);
        car startpath();
        car waittill("reached_wait_node");
        if (distance(car.origin,next.origin) > 9) wrong_link();
        car freevehicle();
    """


def driver_checkpoint(build, stage, data, payload):
    controls = 'w'*8 + 'k' + 'w'*7 + 'd'*5 + 'j' + 'w'*30 + 'k...'
    at = 16
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        def run(mode, route, checkpoint=0):
            return replay.lines(replay.worker(build, Path(tmp), stage, payload, mode, route,
                                              checkpoint, bsp=data))
        control = run('run', controls)
        saved = run('save', controls, at)
        marker, = [s for s in saved if s.startswith(f'saved {at} ')]
        restored = run('load', controls[at:])
        if (replay.frames(control) != replay.frames(saved) or
                replay.stream(saved, marker) != replay.stream(restored, f'restored {at}') or
                not any(s.endswith(' second_shot') for s in restored) or
                any(s.startswith(('stopped ', 'blocked ')) for s in saved)):
            raise ValueError(f'{stage} differs across tank checkpoint')


def main(build, game):
    members = sweep.catalogue(sweep.require_archives(game/'main'))
    definitions = vehicle_data.definitions(members)
    tags = sweep.model_tags(members)
    totals = collections.Counter()
    for path, item in sorted(members.items()):
        match = sweep.MAP.fullmatch(path)
        if not match:
            continue
        data = sweep.read_member(item, 192*sweep.MIB)
        records = [dict(re.findall(rb'"([^"]+)"\s*"([^"]*)"', body))
                   for body in re.findall(rb'\{([^{}]*)\}', sweep.entity_text(data))]
        nodes = [r for r in records if r.get(b'classname') in
                 (b'info_vehicle_node', b'info_vehicle_node_rotate')]
        names = {r[b'targetname'] for r in nodes}
        broken = [r[b'target'].decode() for r in nodes if b'target' in r and r[b'target'] not in names]
        vehicles = sum(r.get(b'classname') == b'script_vehicle' for r in records)
        stage = match[1]
        script = f'main() {{ n = getallvehiclenodes(); if (n.size != {len(nodes)}) wrong(); wait .05; }}'
        if stage in ('libya', '88ridge', 'rhine'):
            lookup = '"player_lvt","targetname"' if stage == 'rhine' else '"startinside","script_noteworthy"'
            script = script[:-1] + f"""
                v = getent({lookup});
                p = level.player;
                if (distance(p.origin,v gettagorigin("tag_player")) > .05) bad_seat();
                v useby(p);
                if (v getvehicleowner() != p) bad_owner();
                v rotateto((0,160,0),.2);
                wait .3;
                if (distance(p.origin,v gettagorigin("tag_player")) > .05) slipped();
                v useby(p);
                if (isdefined(v getvehicleowner())) stuck();
            }}"""
        if nodes:
            script = script[:-1] + route_exercise(nodes) + '}'
        payload = sweep.entity_input(data) + definitions + tags + sweep.script_input({f'maps/{stage}.gsc': script.encode()})
        result = subprocess.run([build/'campaign_script', 'maps/'+stage], input=payload,
                                capture_output=True, timeout=30)
        expected = f'vehicles {vehicles} nodes {len(nodes)} unresolved {len(broken)}'.encode()
        if result.returncode or expected not in result.stdout.splitlines() or b'returned' not in result.stdout.splitlines():
            raise ValueError((stage, result.stdout[-512:], result.stderr[-512:]))
        if stage in ('88ridge', 'libya'):
            body = b'''
                main() {
                    v = getent("startinside","script_noteworthy");
                    if (!isdefined(v getwheelsurface("back_left"))) no_ground();
                    v useby(level.player);
                    v waittill("turret_fire");
                    v waittill("turret_fire");
                    savegame("second_shot");
                }
            '''
            payload = sweep.entity_input(data) + definitions + tags + sweep.script_input({f'maps/{stage}.gsc': body})
            cmd = [build/'campaign_map', str(len(data)), '0', '0', '0', '0', 'drive:maps/'+stage]
            runs = [subprocess.run(cmd, input=data+payload, capture_output=True, timeout=30) for _ in range(2)]
            for run in runs:
                if run.returncode or run.stdout.count(b'drive ') != 50:
                    raise ValueError((stage, run.stdout[-512:], run.stderr[-512:]))
            if runs[0].stdout != runs[1].stdout:
                raise ValueError(f'{stage} diverged on replay')
            driver_checkpoint(build, stage, data, payload)
            totals.update(driver_replays=1, driver_checkpoints=1)
        totals.update(maps=1, routes=bool(nodes), vehicles=vehicles, nodes=len(nodes), unresolved=len(broken))
        print(json.dumps(dict(stage=stage, nodes=len(nodes), vehicles=vehicles, unresolved=broken)))
    print(dict(totals), file=sys.stderr)
    return int(totals['maps'] != 39)


if __name__ == '__main__':
    sys.exit(main(*map(Path, sys.argv[1:])))
