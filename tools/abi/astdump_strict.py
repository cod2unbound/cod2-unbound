#!/usr/bin/env python3
"""Reject numeric conversions of type-punned float/integer bits."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.abi import clang_cache
from tools.worker_limit import workers

FLOAT = r"(?:float|double|vec_t)"
INTEGER = r"(?:unsigned int|int|uint32_t|int32_t|DWORD|unsigned long|long|uint|UINT|LONG|dword|signed int|unsigned)"
CONVERSIONS = {
    '<IntegralToFloating>': (INTEGER, FLOAT),
    '<FloatingToIntegral>': (FLOAT, INTEGER),
}
LOCATION = re.compile(r"<(?:(/[^:>]+):(\d+):\d+|line:(\d+):\d+|col:\d+)")


def scan(lines):
    current_file = current_line = None
    pending = []
    for line in lines:
        match = LOCATION.search(line)
        if match:
            if match[1]:
                current_file, current_line = match[1], int(match[2])
            elif match[3]:
                current_line = int(match[3])
        if not pending and 'ToFloating>' not in line and 'ToIntegral>' not in line:
            continue
        indent = len(line) - len(line.lstrip(' |`-'))
        for check in pending:
            if indent <= check[0]:
                check[2] = 0
                continue
            check[2] -= 1
            pointer, value = CONVERSIONS[check[4]]
            if check[5]:
                if re.search(r"UnaryOperator .*'(?:const )?" + value + r" \*' prefix '&'", line):
                    yield check[1], check[3]
                    check[2] = 0
                check[5] = False
            elif re.search(r"CStyleCastExpr .*'(?:const )?" + pointer + r" \*'.*<BitCast>", line):
                check[5] = True
        pending = [check for check in pending if check[2] > 0]
        for kind in CONVERSIONS:
            if kind in line:
                pending.append([indent, (current_file, current_line), 9, line.strip()[:120], kind, False])


def run(entry, folder, checker):
    args = entry.get('arguments') or shlex.split(entry['command'])
    command = []
    skip = False
    for arg in args:
        if skip:
            skip = False
        elif arg in ('-o', '-MF', '-MT', '-MQ'):
            skip = True
        elif arg not in ('-c', '-MD', '-MMD'):
            command.append(arg)
    cached = clang_cache.cache_file(folder, command, entry['directory'], checker)
    if cached and cached.exists():
        return [(tuple(loc), message) for loc, message in json.loads(cached.read_bytes())]
    command += ['-fsyntax-only', '-w', '-Xclang', '-ast-dump', '-fno-color-diagnostics']
    with subprocess.Popen(command, cwd=entry['directory'], stdout=subprocess.PIPE,
                          text=True, errors='replace') as proc:
        findings = list(scan(proc.stdout))
        if proc.wait():
            raise RuntimeError('Clang AST failed for ' + entry['file'])
    clang_cache.save(cached, findings)
    return findings


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('database', type=Path)
    parser.add_argument('--jobs', type=int, default=3)
    args = parser.parse_args()
    entries = [e for e in json.loads(args.database.read_bytes())
               if '/dedicated_gen/' not in e['file'] and '-DDEDICATED' not in e.get('command', '')
               and '-DDEDICATED' not in e.get('arguments', []) and e['file'].endswith(('.c', '.m', '.cpp', '.mm'))]
    if not entries:
        parser.error('no matching translation units in compile database')
    cache = os.getenv('COD2_ABI_CACHE')
    folder = Path(cache) / 'conversions' if cache else None
    if folder:
        folder.mkdir(parents=True, exist_ok=True)
    checker = hashlib.sha256(Path(__file__).read_bytes()).hexdigest()
    seen = set()
    with ThreadPoolExecutor(workers(args.jobs)) as pool:
        for findings in pool.map(lambda e: run(e, folder, checker), entries):
            for loc, text in findings:
                if loc not in seen:
                    seen.add(loc)
                    print(f'{loc[0]}:{loc[1]} | {text}')
    print(f'bit-conversion audit: {len(seen)} violations')
    return bool(seen)


if __name__ == '__main__':
    sys.exit(main())
