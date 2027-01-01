"""The embedded parser and the standalone menu worker see the same items."""
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import progress


def compare(exe, game, files, names):
    worker = Path(exe).resolve().parent
    expected = []
    for name in names:
        for menu, items in progress.menu(worker, files, name).items():
            for fields in items:
                expected.append('\t'.join([menu, *fields]) + '\n')
    actual = subprocess.check_output([exe, game / 'main', *names])
    assert expected and actual == ''.join(expected).encode('latin1')
    print(len(names), 'menus,', len(expected), 'actions', hashlib.sha256(actual).hexdigest())


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as root:
        game = Path(root)
        main = game / 'main'
        main.mkdir()
        archive = main / 'iw_00.iwd'
        with zipfile.ZipFile(archive, 'w') as z:
            z.writestr('ui/common.h', '#define LABEL "@MENU_YES"\n')
            z.writestr('ui/test.menu', '#include "ui/common.h"\n{ menuDef { name "sample" '
                       'itemDef { name "pick" text LABEL action { close sample ; } } } }\n')
            files = {f.filename: (archive, f) for f in z.infolist()}
        compare(sys.argv[1], game, files, ['ui/test.menu'] * 2)
        assert subprocess.run([sys.argv[1], main, 'ui/missing.menu']).returncode == 2
    if len(sys.argv) > 2:
        game = Path(sys.argv[2])
        files = progress.stock(game)[1]
        names = ['ui/main.menu', 'ui/victoryscreen.menu', 'ui/difficulty.menu',
                 'ui/mission_select/mission_select.menu']
        names.extend(f'ui/mission_select/mission_select_{i:02}.menu' for i in range(1, 11))
        names.extend(f'ui/scriptmenus/{name}.menu'
                     for name in ('invert_axis1', 'invert_axis2', 'moscow_skill', 'moscow_difficulty'))
        compare(sys.argv[1], game, files, names)
