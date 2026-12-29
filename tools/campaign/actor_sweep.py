"""Run all map scripts with the optional soldier VM services and BSP collision."""
import argparse
from collections import Counter
import json
from pathlib import Path
import subprocess
import sys

import sweep


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    parser.add_argument('game', type=Path)
    args = parser.parse_args()
    members = sweep.catalogue(sweep.require_archives(args.game/'main'))
    scripts = sweep.load_scripts(members)
    maps = {m[1]: item for path, item in members.items() if (m := sweep.MAP.fullmatch(path))}
    results = Counter()
    failed = 0
    for name in sorted(maps):
        data = sweep.read_member(maps[name], 192*sweep.MIB)
        try:
            run = subprocess.run([args.build/'campaign_map', str(len(data)), '0', '0', '0', '0',
                                  'nav:script:maps/' + name], input=data+sweep.entity_input(data)+scripts,
                                 capture_output=True, timeout=60)
            lines = run.stdout.decode('ascii', 'replace').splitlines()
            stops = [s for s in lines if s.startswith(('failed ', 'stopped ', 'waiting', 'returned'))]
            result = stops[-1] if stops else f'exit {run.returncode}'
            row = dict(name=name, result=result, calls=sorted({s[6:] for s in lines if s.startswith('needs ')}),
                       wait=next((s for s in lines if s.startswith('wait ')), None))
            results[result] += 1
            if run.returncode or 'compiled' not in lines or not row['wait'] or not stops:
                failed += 1
                print(name, result, run.stderr[-250:], file=sys.stderr)
            print(json.dumps(row, sort_keys=True), flush=True)
        except subprocess.TimeoutExpired:
            failed += 1
            print(name, 'timeout', file=sys.stderr)
    print(f'{len(maps)} stages, {failed} failures, {results}', file=sys.stderr)
    return int(failed or len(maps) != 39)


if __name__ == '__main__':
    sys.exit(main())
