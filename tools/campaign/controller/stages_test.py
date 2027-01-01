"""Compare order, pages and entity streams, including their binary separators."""
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import progress
import sweep


def bsp(body):
    header = bytearray(320)
    header[:8] = b'IBSP\x04\0\0\0'
    struct.pack_into('<ii', header, 8 + 37 * 8, len(body), len(header))
    return header + body


def fixture(main, invalid=None):
    main.mkdir(exist_ok=True)
    with zipfile.ZipFile(main / 'iw_00.iwd', 'w', compression=zipfile.ZIP_DEFLATED) as z:
        lines = ['// createMission(4,"skip")', '/* addLevel("ignored") */']
        names = ['movie_victory', 'credits']
        for i in range(10):
            names.append(f'movie_{i}')
            lines.append(f'createMission ( {9-i}, "movie_{i}" );')
            if i:
                lines.append(f'addPreReq( {i-1} );')
            for j in range(3 if i < 7 else 2):
                names.append(f'field_{i}_{j}')
                lines.append(f'addLevel( "{names[-1]}" );')
        if invalid == 'order':
            lines.append('addPreReq(9);')
        z.writestr('maps/_endmission.gsc', '\n'.join(lines))
        for name in names:
            body = b'{ "classname"\n"test" "id" "' + name.encode() + b'" }\n{}{"k" ""}\0'
            if name == 'credits' and invalid == 'nul':
                body = b'{"a" "b\0c"}'
            if name == 'credits' and invalid == 'missing':
                continue
            data = bsp(body)
            if name == 'credits' and invalid == 'offset':
                struct.pack_into('<i', data, 8 + 37 * 8 + 4, len(data))
            z.writestr(f'maps/{name}.d3dbsp', data)


def compare(exe, game):
    _, _, maps, stages, _ = progress.stock(game)
    actual = subprocess.check_output([exe, game / 'main']).decode().splitlines()
    assert len(actual) == len(stages)
    for row, s in zip(actual, stages):
        raw = sweep.read_member(maps[s.name], 192 * sweep.MIB)
        digest = hashlib.sha256(sweep.entity_input(raw)).hexdigest()
        expected = f'{s.name} {s.chapter} {s.level} {s.requires} {s.page} {digest}'
        assert row == expected, (row, expected)


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as root:
        game = Path(root)
        fixture(game / 'main')
        compare(sys.argv[1], game)
        for error in ('order', 'missing', 'offset', 'nul'):
            fixture(game / 'main', error)
            assert subprocess.run([sys.argv[1], game / 'main'], stdout=subprocess.DEVNULL).returncode == 2
    if len(sys.argv) > 2:
        compare(sys.argv[1], Path(sys.argv[2]))
    print('All 39 campaign stage and entity checks passed.')
