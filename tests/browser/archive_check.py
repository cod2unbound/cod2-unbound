"""Run with the project's Emscripten SDK, its populated cache and Node. With a path to an archive
it also prints how long the check of that one takes."""
from pathlib import Path
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile

root = Path(__file__).resolve().parents[2]
zlib = root / 'src/PC/zlib'
sources = ['adler32', 'infblock', 'infcodes', 'inffast', 'inflate', 'inftrees', 'infutil', 'zutil', 'unzip']
with tempfile.TemporaryDirectory() as work:
    folder = Path(work)
    noise = random.Random(37)
    text = bytes(noise.choices(b'maps/mp/ {}\n', k=300001))
    with zipfile.ZipFile(folder / 'good.iwd', 'w') as archive:
        for name, data, kind in (('packed', text, zipfile.ZIP_DEFLATED), ('empty', b'', zipfile.ZIP_STORED),
                                 ('stored', noise.randbytes(200003), zipfile.ZIP_STORED)):
            archive.writestr(zipfile.ZipInfo(name), data, kind)
        packed, _, stored = archive.infolist()
    good = (folder / 'good.iwd').read_bytes()

    def changed(name, *places):
        data = bytearray(good)
        for place, value in places:
            data[place:place + len(value)] = value
        (folder / name).write_bytes(data)

    at = packed.header_offset + 30 + len('packed') + packed.compress_size // 2
    changed('packed.iwd', (at, bytes([good[at] ^ 1])))
    at = stored.header_offset + 30 + len('stored') + 1000
    changed('stored.iwd', (at, bytes([good[at] ^ 1])))
    # Both headers claim more bytes than are stored: the game's reader would never come to the end.
    listed = good.rindex(b'PK\1\2')
    more = struct.pack('<I', stored.file_size + 5)
    changed('endless.iwd', (stored.header_offset + 22, more), (listed + 24, more))
    (folder / 'short.iwd').write_bytes(good[:-100])
    (folder / 'page.iwd').write_bytes(b'<!doctype html><title>Not found</title>')
    subprocess.run([
        'emcc', '-O2', '-flto', '-std=gnu99', '-DWEB_BUILD=1', '-DCOD2_FEATURE_WWW_DOWNLOAD=1',
        '-sNODERAWFS', '-sALLOW_MEMORY_GROWTH', '-I' + str(zlib), '-I' + str(root / 'src'),
        '-I' + str(root / 'src/headers'), '-I' + str(root / 'src/web/seams'),
        str(Path(__file__).with_suffix('.c').resolve()), str(root / 'src/web/web_download.c'),
        *(str(zlib / (name + '.c')) for name in sources), '-o', 'check.js',
    ], cwd=folder, check=True)
    subprocess.run(['node', 'check.js'], cwd=folder, check=True, timeout=30)
    if len(sys.argv) > 1:
        shutil.copyfile(sys.argv[1], folder / 'timed.tmp')
        subprocess.run(['node', 'check.js', 'timed.tmp'], cwd=folder, check=True, timeout=60)
