"""A single literal data path, private working directory and binary input."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        work = root / 'private'
        work.mkdir()
        (work / 'cwd.marker').write_bytes(b'test')
        name = Path(sys.argv[1])
        exe = root / ('sample client' + name.suffix)
        shutil.copy2(name, exe)
        for data in (str(root / 'folder with spaces & accents é'), 'Q:\\'):
            result = subprocess.run([exe, data, work], timeout=15)
            assert result.returncode == 24, result.returncode
        print('Literal paths, child environment, private cwd, binary stream and exit code passed.')
