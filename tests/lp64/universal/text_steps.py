#!/usr/bin/env python3
"""Run the functions that step a fixed number of characters into a text.

tools/abi/raw-offsets.json approves those steps ("skip the eight characters of
players/"). This test is the evidence: it takes the production functions, gives
them texts in heap blocks of exactly their size, and lets AddressSanitizer catch
a step that is too long. A step that is too short gives a wrong answer.
"""
import argparse
import json
import os
from pathlib import Path
import re
import shlex
import subprocess

ROOT = Path(__file__).resolve().parents[3]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compile-db', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--replace', nargs=2, action='append', default=[], metavar=('TEXT', 'BY'),
               help='change the extracted source, to see the test fail')
a = p.parse_args()
out = a.output.resolve()
out.mkdir(parents=True, exist_ok=True)
rows = [row for row in json.loads(a.compile_db.read_text())
        if 'cod2_macos.dir' in (row.get('command') or ' '.join(row['arguments']))]


def flags(path):
    row = next(row for row in rows if row['file'].endswith('/' + path))
    words = row.get('arguments') or shlex.split(row['command'])
    root = row['file'][:-len('/' + path)]
    return [word.replace(root, str(ROOT)) for word in words[:words.index('-o')] if word not in ('-DNDEBUG', '-c')]


def functions(path, *names):
    source = subprocess.run([*flags(path), '-E', '-P', str(ROOT / path)], cwd=ROOT,
                            capture_output=True, text=True, check=True).stdout
    result = ''
    for name in names:
        start = re.search(r'^[^\n;]*\b' + name + r'\([^;{]*\)\s*\{', source, re.M)
        if not start:
            raise SystemExit(f'{name} is missing in {path}')
        end = re.compile(r'^\}', re.M).search(source, start.start()).end()
        result += source[start.start():end] + '\n'
    return result


codx = '-DCOD2_CODX=1' in flags('src/PC/qcommon/files.c')
text = functions('src/PC/universal/q_shared.c', 'Info_NextPair')
text += functions('src/PC/client_mp/cl_parse_mp.c', 'CL_SystemInfoFromCommand')
text += functions('src/PC/botlib/l_precomp.c', 'PC_IsTokenPasteOperator', 'PC_MergeTokenPaste',
                  'PC_CollapseIncludePathSeparators')
text += functions('src/PC/universal/com_files.c', 'FS_IsSavedConfig')
text += functions('src/PC/qcommon/dl_main.c', 'DL_Number', 'DL_HeaderCb')
text += functions('src/PC/qcommon/net_hardening.c', 'NetHardening_Lower', 'NetHardening_EndsWith', 'NetHardening_ValidDownloadName')
if codx:
    text += functions('src/PC/server_mp/cod2x_zpam.c', 'ZPAM_Version', 'SV_Cod2xZpamManagedDownload')
    text += functions('src/PC/qcommon/cod2x_url.c', 'Cod2x_ParseURL')
else:
    text += functions('src/PC/qcommon/files.c', 'FS_iwIwd')
for old, new in a.replace:
    if text.count(old) != 1:
        raise SystemExit(f'{old!r} occurs {text.count(old)} times')
    text = text.replace(old, new)
(out / 'text_steps_source.h').write_text(text)
exe = out / 'text_steps'
subprocess.run([*flags('src/PC/qcommon/files.c'), '-UNDEBUG', '-w', '-I' + str(out),
                '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-fno-omit-frame-pointer',
                str(ROOT / 'tests/lp64/universal/text_steps.c'), '-o', str(exe)], cwd=ROOT, check=True)
raise SystemExit(subprocess.run([str(exe)], env={**os.environ, 'ASAN_OPTIONS': 'symbolize=0'}).returncode != 0)
