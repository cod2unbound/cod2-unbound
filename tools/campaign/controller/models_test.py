"""Compare stock animation events, camera keys and attachment transforms."""
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import sweep


def compare(exe, game):
    files = sweep.catalogue(sweep.require_archives(game / 'main'))
    data = sweep.model_tags(files)
    actual = subprocess.check_output([exe, game / 'main'])
    if actual != data:
        pos = next((i for i, (a, b) in enumerate(zip(data, actual)) if a != b),
                   min(len(data), len(actual)))
        raise AssertionError(f'Animation stream differs at byte {pos}, expected {len(data)}, got {len(actual)}')
    print('Animations and model tags', len(data), hashlib.sha256(actual).hexdigest())


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as root:
        game = Path(root)
        main = game / 'main'
        main.mkdir()
        with zipfile.ZipFile(main / 'iw_00.iwd', 'w') as archive:
            header = struct.pack('<HHHBh', 14, 3, 2, 2, 20)
            motion = struct.pack('<HhHfff', 1, 1200, 1, 1, 2, 3)
            names = b'\0\1tag_view_cam\0tag_guy_feet\0'
            tracks = struct.pack('<HBBhhHHH', 2, 0, 2, -4000, 8000, 0, 0, 0)
            clip = header + motion + names + tracks + b'\x01step\0\x02\0'
            archive.writestr('xanim/move', clip)
            archive.writestr('xmodel/crate', b'\x14' + bytes(30) + b'box\0')
            archive.writestr('xmodelparts/box', struct.pack('<HHHB3f3h', 20, 1, 1, 0, 1, 2, 3, 4, 5, 6)
                             + b'base\0fixture\0')
        compare(sys.argv[1], game)
        with zipfile.ZipFile(main / 'iw_01.iwd', 'w') as archive:
            archive.writestr('xanim/move', clip[:-2])
        assert subprocess.run([sys.argv[1], main], stdout=subprocess.DEVNULL).returncode == 2
    if len(sys.argv) > 2:
        compare(sys.argv[1], Path(sys.argv[2]))
