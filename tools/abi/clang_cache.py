"""Cache a Clang audit only after rechecking this invocation's inputs."""
from functools import lru_cache
import hashlib
import json
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


@lru_cache(maxsize=16384)
def file_digest(name, mtime_ns, ctime_ns, size):
    # Many translation units share the same SDK headers within a single run.
    return hashlib.sha256(name.read_bytes()).digest()


def digest(path):
    stat = path.stat()
    return file_digest(path, stat.st_mtime_ns, stat.st_ctime_ns, stat.st_size)


def cache_file(folder, command, directory, checker):
    """Hash both selected code and raw inputs, including generated files and the SDK.

    The preprocessor resolves the include search anew (including __has_include)
    and reports the compiler version with -v. Raw files also matter for locations
    and spelling. If we cannot identify all inputs, run the full audit uncached.
    """
    if folder is None:
        return None
    key = hashlib.sha256(json.dumps([command, directory, checker], default=str).encode())
    key.update(digest(Path(__file__)))
    with tempfile.TemporaryDirectory() as tmp:
        deps = Path(tmp) / 'inputs.d'
        proc = subprocess.run([*command, '-w', '-E', '-dD', '-CC', '-v', '-MD', '-MF', str(deps), '-MT', 'audit'],
                              cwd=directory, capture_output=True)
        if proc.returncode or not deps.is_file():
            return None
        key.update(proc.stdout)
        key.update(proc.stderr.replace(os.fsencode(deps), b'<depfile>'))
        try:
            names = deps.read_text().replace('\\\n', ' ')
            target, *inputs = shlex.split(names) if '\\' in names else names.split()
            if target != 'audit:' or not inputs:
                return None
            for name in inputs:
                path = Path(directory) / name.replace('$$', '$')
                key.update(os.fsencode(path))
                key.update(digest(path))
        except (OSError, ValueError):
            return None
    return folder / (key.hexdigest() + '.json')


def save(path, result):
    if path is not None:
        with tempfile.NamedTemporaryFile('w', dir=path.parent, delete=False) as temp:
            temp.write(json.dumps(result))
        os.replace(temp.name, path)
