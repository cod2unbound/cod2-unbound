"""Check the exact bytes that follow a mission's entity block."""
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import sweep


def compare(exe, game):
    files = sweep.catalogue(sweep.require_archives(game / 'main'))
    data = sweep.load_scripts(files, combat=True)
    fight = Path(sweep.__file__).with_name('fight.gsc').read_bytes()
    actual = subprocess.check_output([exe, game / 'main'], input=fight)
    if actual != data:
        pos = next((i for i, (a, b) in enumerate(zip(data, actual)) if a != b),
                   min(len(data), len(actual)))
        raise AssertionError(f'Campaign stream differs at byte {pos}, expected {len(data)}, got {len(actual)}')
    print('Campaign records and sources', len(data), hashlib.sha256(actual).hexdigest())


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as root:
        game = Path(root)
        main = game / 'main'
        main.mkdir()
        with zipfile.ZipFile(main / 'iw_00.iwd', 'w') as archive:
            archive.writestr('maps/mp/test.gsc', b'bad() {}')
            archive.writestr('maps/util.gsc', b'obsolete() {}')
            archive.writestr('maps/extra.gsc', b'run() { shared(); } // ignored()\n')
            archive.writestr('radiant/keys.txt', b' String KEY\r\n/* int skip */float amount\nvector XYZ')
            archive.writestr('maps/scene.gsc', br"""#include maps\util
                sample() { name = "exported() \" more"; util::ignored(); }""")
        with zipfile.ZipFile(main / 'iw_01.iwd', 'w') as archive:
            archive.writestr('maps/UTIL.gsc', b'exported(a, b) {} shared() {} ignored() {}')
        compare(sys.argv[1], game)
        with zipfile.ZipFile(main / 'iw_02.iwd', 'w', zipfile.ZIP_DEFLATED) as archive:
            archive.writestr('maps/huge.gsc', bytes(4 * sweep.MIB + 1))
        assert subprocess.run([sys.argv[1], main], input=b'fixture', stdout=subprocess.DEVNULL).returncode == 2
    if len(sys.argv) > 2:
        compare(sys.argv[1], Path(sys.argv[2]))
