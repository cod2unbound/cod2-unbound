"""Compare complete client packets one at a time, never caching the data on disk."""
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile

import choices_test
import progress
import sweep
import window


def compare(exe, game, root):
    root.mkdir()
    native = root / 'native'
    native.mkdir()
    home = root / 'reference'
    stock = progress.stock(game)
    campaign = window.Campaign(Path(exe).resolve().parent, home, stock)
    total = 0
    digest = hashlib.sha256()
    with subprocess.Popen([exe, game / 'main', native], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        def check(name=None):
            nonlocal total
            packet = campaign.manifest(slots=True)
            if name:
                packet += campaign.payload(name)
            n = int(proc.stdout.readline())
            assert n == len(packet), (name, n, len(packet))
            actual = proc.stdout.read(n)
            if actual != packet:
                pos = next((i for i, (a, b) in enumerate(zip(packet, actual)) if a != b), len(actual))
                raise AssertionError(f'Client input for {name} differs at byte {pos}')
            digest.update(actual)
            total += n

        proc.stdin.write(Path(sweep.__file__).with_name('fight.gsc').read_bytes())
        proc.stdin.close()
        check()
        campaign.choose('new 1')
        for stage in stock[3]:
            check(stage.name)
            campaign.profile('complete', stage.name, 1)
        check()
        campaign.choose('credits')
        check('credits')
        for index, name in enumerate(campaign.choices):
            for skill in range(4):
                assert campaign.launcher_choice('select', skill, index) == (name, str(skill))
                check()
        assert proc.stdout.read(1) == b'' and proc.wait() == 0
    for save in ('current.sp', 'previous.sp'):
        path = Path('campaign-local') / save
        assert (native / path).read_bytes() == (home / path).read_bytes()
    print('39 complete stages, menu, standalone credits and 108 mission choices', total, digest.hexdigest())


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as root:
        game = Path(root)
        choices_test.fixture(game / 'main')
        compare(sys.argv[1], game, game / 'fixture')
        if len(sys.argv) > 2:
            compare(sys.argv[1], Path(sys.argv[2]), game / 'installed')
