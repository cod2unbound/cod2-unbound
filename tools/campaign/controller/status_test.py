"""Compare JSON bytes for every stage, including quotes and fallback titles."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from unittest.mock import patch
import zipfile

import choices_test
import progress
import window


def compare(exe, game, home):
    stock = progress.stock(game)
    campaign = window.Campaign(Path(exe).resolve().parent, home, stock)
    words = window.menu_words(game)
    expected = []
    stamp = 1750000000123456000
    file = home / 'campaign-local/current.sp'
    for n in range(41):
        status = campaign.profile('menu')
        if n:
            os.utime(file, ns=(stamp, stamp))
            assert file.stat().st_mtime_ns == stamp
        if n and n <= 39 and stock[3][n-1].level:
            status[0] = status[0][:-1] + '20'
        with patch.object(campaign, 'profile', return_value=status):
            expected.append(json.dumps(campaign.launcher_status(words)))
        if not n:
            campaign.choose('new 1')
        elif n <= 39:
            campaign.profile('complete', stock[3][n-1].name, 1)
    actual = subprocess.check_output([exe, game / 'main']).decode('ascii').splitlines()
    assert len(actual) == len(expected)
    for i, (a, b) in enumerate(zip(expected, actual)):
        assert a == b, (i, next((j for j, pair in enumerate(zip(a, b)) if pair[0] != pair[1]), len(a)))
    print('41 campaign status replies match byte for byte.')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as root:
        game = Path(root)
        main = game / 'main'
        choices_test.fixture(main)
        for i in range(2):
            with zipfile.ZipFile(main / f'localized_english_iw{i:02}.iwd', 'w') as archive:
                rows = 'REFERENCE CHAPTER_1\r\nLANG_ENGLISH "First   \\ Chapter"\r\n' if not i else ''
                rows += f'REFERENCE movie_9\r\nLANG_ENGLISH ""Test" café ’ {i}"\r\n'
                archive.writestr('localizedstrings/menu.str', rows.encode('cp1252'))
        compare(sys.argv[1], game, game / 'fixture')
        original = subprocess.check_output([sys.argv[1], main])
        (main / 'localized_english_iw01.iwd').rename(main / 'Localized_ENGLISH_IW01.IWD')
        assert subprocess.check_output([sys.argv[1], main]) == original
        if len(sys.argv) > 2:
            compare(sys.argv[1], Path(sys.argv[2]), game / 'installed')
