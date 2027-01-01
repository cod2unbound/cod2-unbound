"""Check the campaign catalogue against ZIP central directories without extracting assets."""
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zipfile


def compare(exe, main, keys):
    digest = hashlib.sha256()
    expected = {}
    for path in sorted(main.glob('iw_[0-9][0-9].iwd')):
        digest.update(path.name.lower().encode('ascii'))
        with zipfile.ZipFile(path) as archive:
            for info in archive.infolist():
                key = info.filename.lower().replace('\\', '/')
                digest.update(key.encode() + b'\0' + struct.pack('<IQ', info.CRC, info.file_size))
                if key in keys:
                    expected[key] = hashlib.sha256(archive.read(info)).hexdigest()
    lines = subprocess.check_output([exe, main, *keys]).decode('ascii').splitlines()
    assert lines == [digest.hexdigest(), *(expected[k] for k in keys)], lines


def reject(*args):
    result = subprocess.run(args, stdout=subprocess.DEVNULL, check=False)
    assert result.returncode == 2, result


def check(exe):
    with tempfile.TemporaryDirectory() as root:
        main = Path(root) / 'Game folder'
        main.mkdir()
        reject(exe, main)
        with zipfile.ZipFile(main / 'iw_00.iwd', 'w') as archive:
            archive.writestr('maps\\Test.gsc', b'old')
            archive.writestr('metadata.bin', b'unrelated')
            archive.writestr('directory/', b'')
            archive.writestr('maps/plain.gsc', b'abc' * 32768)
        path = main / 'iw_02.iwd'
        with zipfile.ZipFile(path, 'w', compression=zipfile.ZIP_DEFLATED) as archive:
            archive.writestr('maps/test.gsc', b'new\0data' * 32768)
            archive.writestr('maps/empty.gsc', b'')
        for other in ['mod.iwd', 'iw_123.iwd', 'iw_xy.iwd']:
            (main / other).write_bytes(b'ignored')
        keys = ['maps/test.gsc', 'maps/empty.gsc', 'maps/plain.gsc', 'maps/test.gsc']
        compare(exe, main, keys)
        original = subprocess.check_output([exe, main, *keys])
        upper = main / 'IW_00.IWD'
        (main / 'iw_00.iwd').rename(upper)
        assert subprocess.check_output([exe, main, *keys]) == original
        upper.rename(main / 'iw_00.iwd')
        reject(exe, main, 'maps/missing.gsc')
        raw = bytearray((main / 'iw_00.iwd').read_bytes())
        raw[raw.index(b'abcabc')] ^= 1
        (main / 'iw_00.iwd').write_bytes(raw)
        reject(exe, main, 'maps/plain.gsc')
        path.write_bytes(b'broken')
        reject(exe, main)


if __name__ == '__main__':
    check(sys.argv[1])
    if len(sys.argv) > 2:
        compare(sys.argv[1], Path(sys.argv[2]) / 'main',
                ['maps/_endmission.gsc', 'maps/moscow.d3dbsp', 'maps/credits.d3dbsp'])
    print('Campaign archive checks passed.')
