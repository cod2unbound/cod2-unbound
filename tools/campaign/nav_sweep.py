"""Check every stock path graph without extracting game data."""
import argparse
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
    maps = {m[1]: item for path, item in members.items() if (m := sweep.MAP.fullmatch(path))}
    errors = 0
    graphs = 0
    for name in sorted(maps):
        data = sweep.read_member(maps[name], 192*sweep.MIB)
        counts, _ = sweep.map_info(data)
        try:
            result = subprocess.run([args.build/'campaign_map', str(len(data)), '0', '0', '0', '0',
                                     'nav:check'], input=data, capture_output=True, timeout=120)
            if result.returncode:
                raise ValueError(f'exit {result.returncode} {result.stderr[:200]!r}')
            row = json.loads(result.stdout)
            n = row['nodes']
            if (n != counts['node_'] or bool(n) == name.startswith(('movie_', 'slideshow_')) or
                    bool(n) != bool(row['links']) or row['pairs'] != (n*(n-1)+7)//8):
                raise ValueError('inventory mismatch')
            if (row['blocked'] != len(row['mismatches']) or bool(n) != bool(row['routes']) or
                    any(not (0 <= i < n and 0 <= j < n and reason in (1, 2))
                        for i, j, reason in row['mismatches'])):
                raise ValueError('link audit mismatch')
            graphs += bool(n)
            print(json.dumps(dict(name=name, **row), sort_keys=True), flush=True)
        except (ValueError, subprocess.TimeoutExpired) as exc:
            print(f'{name}: {exc}', file=sys.stderr)
            errors += 1
    print(f'{len(maps)} stages, {graphs} graphs, {errors} errors', file=sys.stderr)
    return int(errors or len(maps) != 39 or graphs != 28)


if __name__ == '__main__':
    sys.exit(main())
