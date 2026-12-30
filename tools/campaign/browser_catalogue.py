"""Prepare the private window's stdin streams. Leave the archives in place."""
import argparse
from pathlib import Path
import tempfile

import progress
import sweep
import window


def write(out, build, game):
    stock = progress.stock(game)
    members, _, maps, stages, identity = stock
    with tempfile.TemporaryDirectory() as home:
        campaign = window.Campaign(build, Path(home), stock)
        menu = campaign.manifest().splitlines(keepends=True)
    # The window fills in profile-dependent fields at each fresh start.
    out.write(b'SPCATALOG 1\n' + identity + progress.prompt_codes(campaign.prompts))
    for s in stages:
        out.write(f'{s.name} {s.chapter} {s.level} {s.requires} {s.page}\n'.encode('ascii'))
    out.writelines(menu[1:34])
    if len(campaign.choices) != len(menu)-34:
        raise ValueError('Unexpected campaign menu format.')
    for name, row in zip(campaign.choices, menu[34:]):
        page, _, label = row.split(b' ', 2)
        out.write(name.encode('ascii') + b' ' + page + b' ' + label)
    for stage in stages:
        data = sweep.entity_input(sweep.read_member(maps[stage.name], 192*sweep.MIB))
        out.write(f'{len(data)}\n'.encode('ascii'))
        out.write(data)
    out.write(sweep.load_scripts(members, combat=True))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('build', 'data', 'output'):
        parser.add_argument('--'+key, type=Path, required=True)
    args = parser.parse_args()
    if args.output.resolve().is_relative_to(args.data.resolve()):
        parser.error('Choose an output outside the installation.')
    with args.output.open('xb') as stream:
        write(stream, args.build, args.data)
