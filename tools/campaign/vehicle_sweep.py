"""Audit every stock route with the campaign compiler and independent counts."""
import collections
import json
from pathlib import Path
import re
import subprocess
import sys

import sweep
import vehicle_data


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
                    v useby(level.player);
                    v waittill("turret_fire");
                    v waittill("turret_fire");
                    savegame("second_shot");
                }
            '''
            payload = sweep.entity_input(data) + definitions + tags + sweep.script_input({f'maps/{stage}.gsc': body})
            cmd = [build/'campaign_vehicle_drive_test', 'maps/'+stage]
            runs = [subprocess.run(cmd, input=payload, capture_output=True, timeout=30) for _ in range(2)]
            for run in runs:
                if run.returncode or run.stdout.count(b'drive ') != 50:
                    raise ValueError((stage, run.stdout[-512:], run.stderr[-512:]))
            if runs[0].stdout != runs[1].stdout:
                raise ValueError(f'{stage} diverged on replay')
            totals.update(driver_replays=1)
        totals.update(maps=1, routes=bool(nodes), vehicles=vehicles, nodes=len(nodes), unresolved=len(broken))
        print(json.dumps(dict(stage=stage, nodes=len(nodes), vehicles=vehicles, unresolved=broken)))
    print(dict(totals), file=sys.stderr)
    return int(totals['maps'] != 39)


if __name__ == '__main__':
    sys.exit(main(*map(Path, sys.argv[1:])))
