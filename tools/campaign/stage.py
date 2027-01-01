#!/usr/bin/env python3
"""Stage just the offline campaign in a fresh test package, before sealing it."""
import argparse
from pathlib import Path
import shutil
import stat

HERE = Path(__file__).resolve().parent
LIBRARY = {'macos': 'campaign/libcampaign_vm.dylib', 'windows': 'libcampaign_vm.dll',
           'linux': 'campaign/libcampaign_vm.so'}


def install(build, output, system):
    """Every component is named. Never walk a build, runtime or player folder."""
    if output.name != 'Campaign':
        raise ValueError('Choose a new Campaign folder in the test package.')
    suffix = '.exe' if system == 'windows' else ''
    programs = ['campaign_client'+suffix, 'campaign/campaign'+suffix]
    files = [(build/name, name, 0o755) for name in programs + [LIBRARY[system]]]
    files.append((HERE/'fight.gsc', 'campaign/fight.gsc', 0o644))
    for source, _, _ in files:
        info = source.lstat()
        if not stat.S_ISREG(info.st_mode) or not info.st_size:
            raise ValueError(f'Expected a regular campaign component at {source}')
    output.mkdir(parents=True)
    for source, name, mode in files:
        dest = output/name
        dest.parent.mkdir(parents=True, exist_ok=True)
        with source.open('rb') as src, dest.open('xb') as dst:
            shutil.copyfileobj(src, dst)
        dest.chmod(mode)
    return [name for _, name, _ in files]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--platform', choices=LIBRARY, required=True)
    parser.add_argument('--build', type=Path, required=True, help='Native plain build with the campaign enabled')
    parser.add_argument('--output', type=Path, required=True, help='New Campaign directory in an unsigned test layout')
    args = parser.parse_args()
    try:
        install(args.build, args.output, args.platform)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))


if __name__ == '__main__':
    main()
