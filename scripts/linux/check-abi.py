#!/usr/bin/env python3
"""List runtime requirements without executing the packaged Linux binaries."""

import argparse
import os
from pathlib import Path
import re
import subprocess


# Ubuntu 24.04 x86-64, libc6 2.39 and libstdc++6 14.2. Check imports only.
LIMITS = {'GLIBC': (2, 39), 'GLIBCXX': (3, 4, 33), 'CXXABI': (1, 3, 15)}


def version(numbers):
    return '.'.join(map(str, numbers))


def requirements(info):
    libraries = re.findall(r'\(NEEDED\)[^\n]*?\[([^\]]+)\]', info)
    needed = {}
    imports = info.partition('Version needs section')[2]
    for family, value in re.findall(r'Name: (GLIBC|GLIBCXX|CXXABI)_([0-9.]+)\b', imports):
        numbers = tuple(map(int, value.split('.')))
        if numbers > LIMITS[family]:
            raise ValueError(f'{family}_{value} exceeds Ubuntu 24.04 ({version(LIMITS[family])})')
        needed[family] = max(numbers, needed.get(family, ()))
    return libraries, needed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('stage', type=Path, help='extracted installation directory')
    root = parser.parse_args().stage
    print('file', *LIMITS, 'NEEDED', sep='\t')
    count = 0
    for path in sorted(root.rglob('*')):
        if path.is_symlink() or not path.is_file():
            continue
        with path.open('rb') as binary:
            if binary.read(4) != b'\x7fELF':
                continue
        info = subprocess.check_output(['readelf', '-WdV', '--', path], text=True,
                                       env={**os.environ, 'LC_ALL': 'C'})
        try:
            libraries, needed = requirements(info)
        except ValueError as error:
            raise SystemExit(f'{path}: {error}') from error
        print(path.relative_to(root), *(version(needed.get(family, ())) or '-' for family in LIMITS),
              ','.join(libraries) or '-', sep='\t')
        count += 1
    if not count:
        raise SystemExit(f'{root}: no ELF files found')


if __name__ == '__main__':
    main()
