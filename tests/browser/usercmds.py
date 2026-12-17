#!/usr/bin/env python3
"""Round-trip game inputs using the browser's compiled message code and data."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

from entity_events import ROOT, compile_object, link


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path, help='CMake build with compile_commands.json')
    args = parser.parse_args()
    database = json.loads((args.build / 'compile_commands.json').read_text())
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp)
        msg = 'src/PC/qcommon/msg_mp.c'
        data = 'build/web_gen/data.c'
        compile_object(database, data, ROOT / data, out / 'data.o')
        compile_object(database, msg, ROOT / msg, out / 'msg.o')
        cmd = compile_object(database, msg, ROOT / 'tests/browser/usercmds.c', out / 'test.o')
        link(cmd, out, 'usercmds.js', 'test.o', 'msg.o', 'data.o')
        subprocess.run(['node', 'usercmds.js'], cwd=out, check=True)


if __name__ == '__main__':
    main()
