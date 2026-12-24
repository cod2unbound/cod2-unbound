"""Compare what the browser's data files start with to the Mac's.

  python3 tests/browser/start_values.py

The browser has data files of its own (build/web_gen), the Mac and Windows
have others (build/lp64_gen). A value that is empty only in the browser's is
no error for any compiler: once the number of items was, and the first weapon
on the ground ended the game. This names every value that starts with
something on the Mac and with nothing in the browser. It needs clang or emcc
as a preprocessor.
"""
from pathlib import Path
import re
import shutil
import subprocess
import sys

root = Path(__file__).resolve().parents[2]
# Empty in the browser's data files on purpose.
ELSEWHERE = {
    'controller_names': 'src/web/seams/bg_animation_mp has its own',
    'g_encoder_samplerate': 'set when the voice chat opens, src/web/seams/win_voice',
}


def value(text, start):
    """The initializer that begins here, up to its semicolon."""
    end = re.compile(r'(?:"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[^;"\'])*').match(text, start)
    return end[0]


def something(initial):
    """Whether an initializer sets anything but zeros."""
    initial = re.sub(r'\[\d+\]\s*=|\.\w+\s*=', '', initial)  # which member, not what
    initial = re.sub(r'\(\s*(?:const\s+|unsigned\s+|struct\s+)*\w+[\s*]*\)', '', initial)  # a cast
    initial = re.sub(r'\bNULL\b|\b0x0+\b|""', '', initial)
    return bool(re.search(r'[1-9"&]|\'[^\\]|\b[A-Za-z_]\w+', initial))


def mac():
    compiler = shutil.which('clang') or shutil.which('emcc') or sys.exit('start_values.py: needs clang or emcc')
    found = {}
    for name in ('literals_native.c', 'data_native.c'):
        text = subprocess.run([compiler, '-E', '-P', '-DCOD2_X64=1',
                               '-U__SIZEOF_POINTER__', '-D__SIZEOF_POINTER__=8', *(f'-I{root / folder}' for folder in (
            'build/lp64_gen', 'src', 'src/headers')), str(root / 'build/lp64_gen' / name)],
            capture_output=True, text=True, check=True).stdout
        for match in re.finditer(r'__asm__\s*\(((?:"[^"]*"|\s)+)\)[^;{=]*=\s*', text):
            found[''.join(re.findall(r'"([^"]*)"', match[1])).lstrip('_')] = value(text, match.end())
    return found


def browser():
    found = {}
    for path in sorted((root / 'build/web_gen').glob('*.c')):
        text = re.sub(r'/\*.*?\*/', '', path.read_text(errors='replace'), flags=re.S)
        text = re.sub(r'^BSSINT\b', 'int', text, flags=re.M)
        for match in re.finditer(r'^(?!extern|typedef|return|#)[\w \t*]+?\b(\w+)\s*(?:\[[^\]]*\]\s*)*'
                                 r'(?:__attribute__\(\([^\n]*?\)\)\s*)?(=\s*|;)', text, re.M):
            found[match[1]] = value(text, match.end()) if match[2] != ';' else ''
    return found


ours, theirs = browser(), mac()
both = [name for name, initial in theirs.items() if name in ours and something(initial)]
if len(both) < 20 or 'bg_numItems' not in both:
    sys.exit(f'start_values.py: found only {len(both)} values to compare, so it no longer reads the data files')
empty = {name for name in both if not something(ours[name])}
for name in sorted(empty - set(ELSEWHERE)):
    print(f'{name} starts with {theirs[name][:60]!r} on the Mac and with nothing in the browser')
for name in sorted(set(ELSEWHERE) - empty):
    print(f'{name} is no longer empty in the browser: take it off the list in start_values.py')
if empty != set(ELSEWHERE):
    sys.exit(1)
print(f'{len(both)} values start with something on the Mac, and in the browser too')
