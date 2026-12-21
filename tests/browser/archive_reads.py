"""Run with the project's Emscripten SDK, its populated cache and Node."""
from pathlib import Path
import random
import struct
import subprocess
import tempfile
import zipfile

root = Path(__file__).resolve().parents[2]
zlib = root / 'src/PC/zlib'
sources = ['adler32', 'infblock', 'infcodes', 'inffast', 'inflate', 'inftrees', 'infutil', 'zutil']
with tempfile.TemporaryDirectory() as work:
    folder = Path(work)
    data = random.Random(37).randbytes(720001)
    (folder / 'data.bin').write_bytes(data)
    good = folder / 'good.iwd'
    with zipfile.ZipFile(good, 'w') as archive:
        for i, size in enumerate([len(data), len(data), 7, 0, 900]):
            info = zipfile.ZipInfo(f'entry{i}')
            info.compress_type = zipfile.ZIP_DEFLATED if i in (1, 4) else zipfile.ZIP_STORED
            if i in (1, 2):
                info.extra = struct.pack('<HH', 42, 16) + bytes(16)
            archive.writestr(info, data[:size])
            # Only the local header contains these bytes.
            info.extra = b''
    raw = good.read_bytes()
    (folder / 'bad.iwd').write_bytes(b'FAIL' + raw[4:])
    subprocess.run([
        'emcc', '-O1', '-std=gnu99', '-DWEB_BUILD=1', '-DWEB_WASMFS', '-sWASMFS',
        '-pthread', '-sALLOW_MEMORY_GROWTH', '-Wl,--wrap=pread',
        '-I' + str(zlib), '-I' + str(root / 'src'), '-I' + str(root / 'src/headers'),
        '-I' + str(root / 'src/web/seams'), str(Path(__file__).with_suffix('.c').resolve()),
        *(str(zlib / (name + '.c')) for name in sources),
        '--embed-file', 'good.iwd', '--embed-file', 'bad.iwd', '--embed-file', 'data.bin',
        '-o', 'check.js',
    ], cwd=folder, check=True)
    subprocess.run(['node', 'check.js'], cwd=folder, check=True, timeout=30)
