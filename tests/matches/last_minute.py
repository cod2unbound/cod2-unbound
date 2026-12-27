#!/usr/bin/env python3
"""The record of the last minute: what it holds, what it never holds, and what its code may call."""
import argparse
from pathlib import Path
import json
import re
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compile-commands', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
parser.add_argument('--cost', action='store_true', help='only measure what a frame costs, three times')
args = parser.parse_args()
output = args.output.resolve()
if ROOT == output or ROOT in output.parents:
    parser.error('--output must be outside the checkout')
shutil.rmtree(output, ignore_errors=True)
output.mkdir(parents=True)
rows = json.loads(args.compile_commands.read_text())
entry = next(row for row in rows if row['file'].endswith('/src/PC/client_mp/cl_main_mp.c')
             and 'cod2_macos.dir' in (row.get('command') or ' '.join(row['arguments'])))
old_root = entry['file'][:-len('/src/PC/client_mp/cl_main_mp.c')]
flags, skip = [], False
for part in entry.get('arguments') or shlex.split(entry['command']):
    if skip:
        skip = False
    elif part in ('-o', '-MF', '-MT', '-MQ'):
        skip = True
    elif part not in ('-c', '-MD', '-MMD', '-DNDEBUG', entry['file']):
        flags.append(part.replace(old_root, str(ROOT)))
edition = 'cod2x' if any('COD2_CODX=1' in flag for flag in flags) else 'original'
source, test = ROOT / 'src/PC/qcommon/last_minute.c', ROOT / 'tests/matches/last_minute.c'


def build(name, *extra):
    subprocess.run([*flags, '-UNDEBUG', *extra, str(test), '-o', str(output / name)], cwd=ROOT, check=True)
    return output / name


def play(program, case):
    home = output / f'home-{case}'
    home.mkdir()
    result = subprocess.run([str(program), case, str(home)], capture_output=True, text=True)
    files = sorted((home / 'logs').glob('*'))
    assert all(re.fullmatch(r'last-minute-[1-5]\.log', file.name) for file in files), files
    assert all(file.stat().st_mode & 0o777 == 0o600 and file.stat().st_size < 48 * 1024 for file in files)
    texts = [file.read_text('ascii') for file in files]
    for text in texts:
        check(text)
    return result, files, texts


NUMBER, TIME = r'-?\d+', r'\d+\.\d{3}'
STATE = '(?:disconnected|cinematic|logo|connecting|challenging|connected|loading|primed|active|playing-recording)'
REASON = '(?:' + '|'.join(sorted(set(re.findall(r'", "([a-z-]+)"\}', source.read_text())))) + ')'
TOP = [r'The last minute of the game, form 1', f'edition {edition}', r'started \d{4}-\d\d-\d\d \d\d:\d\d:\d\d UTC']
# Rewritten while the game goes on, so a freeze can find one of them unfinished and leaves it out.
NOW = re.compile(f'state {STATE} since {TIME}|last frame {TIME}')
LINE = re.compile(f'{TIME} (?:' + '|'.join([
    f'state {STATE}(?: load={NUMBER})?', 'map load', 'download (?:game|web)', f'download end bytes={NUMBER} of={NUMBER}',
    f'slow-frames count={NUMBER} longest={NUMBER}(?: window=(?:shown|hidden))?', f'players joined={NUMBER} left={NUMBER} now={NUMBER}',
    f'connection seconds={TIME} snapshots={NUMBER} rate={NUMBER}\\.\\d late={NUMBER} dropped={NUMBER} clock={NUMBER}(?: ping={NUMBER})? players={NUMBER}',
    f'error (?:fatal|drop|server|disconnect|script|text) reason={REASON}']) + ')')


def check(text):
    """Every line is one of the forms above: fixed words and numbers, so there is no room for anything else."""
    lines = text.split('\n')
    assert lines.pop() == ''
    for form, line in zip(TOP, lines):
        assert re.fullmatch(form, line), line
    for index, line in enumerate(lines[len(TOP):], len(TOP)):
        assert LINE.fullmatch(line) or index < len(TOP) + 2 and NOW.fullmatch(line) or (line in ('crash', 'freeze') and index == len(lines) - 1), repr(line)
    for word in ('telling', '192.0.2', '28960', '86D3', '/Users', 'TORN'):
        assert word.lower() not in text.lower(), word


if args.cost:
    print(subprocess.check_output([str(build('cost')), 'cost', str(output)], text=True), end='')
    raise SystemExit(0)

# In a frame it waits for nobody and asks for no memory; in a crash handler it formats nothing.
subprocess.run([*flags, '-c', str(source), '-o', str(output / 'last_minute.o')], cwd=ROOT, check=True)
imports = {line.split()[-1].lstrip('_') for line in subprocess.check_output(['nm', '-u', str(output / 'last_minute.o')], text=True).split('\n') if line.strip()}
engine = {'Sys_Milliseconds', 'MatchSummary_Window', 'cl', 'clientConnections', 'cls', 'legacyHacks', 'fs_homepath'}
start = {'time', 'gmtime', 'strftime', 'open', 'openat', 'mkdirat', 'fstatat'}  # openat and the next three at an error too
plain = {'write', 'close', 'memcpy', 'memset', 'bzero', 'strlen', 'strncmp', 'stack_chk_fail', 'stack_chk_guard', 'memcpy_chk', 'memset_chk'}
assert imports <= engine | start | plain, imports - engine - start - plain
print('PASS: no lock, no memory and no formatting is asked for')

program = build('last-minute', '-fsanitize=address,undefined', '-fno-sanitize-recover=all')
result, files, texts = play(program, 'evening')
assert result.returncode == 0, result.stderr
assert len(files) == 5
newest = max(texts, key=lambda text: float(re.search(r'last frame (\S+)', text)[1]))
assert 'error server reason=other' in newest and 'slow-frames count=3 longest=250' in newest
times = [float(line.split()[0]) for line in newest.split('\n')[len(TOP) + 2:] if line]
assert times == sorted(times) and times[-1] - times[0] <= 60, 'more than a minute'
rows = re.findall(r'connection seconds=(\S+) snapshots=(\d+) rate=(\S+) late=(\d+) dropped=(\d+) clock=(\S+) ping=40', newest)
assert len(rows) >= 5 and all(rate == '20.0' and late in '123' and dropped == '4' and clock == '4' for _, _, rate, late, dropped, clock in rows[1:-1]), rows
print('PASS: an evening with telling words keeps five files of one minute each, and none of the words')

result, files, texts = play(program, 'crash')
assert result.returncode == -11 and len(files) == 1 and texts[0].endswith('\ncrash\n'), (result.returncode, result.stderr[-500:])
result, files, texts = play(program, 'reasons')
assert result.returncode == 0 and re.findall(r'error (.*)', texts[-1]) == [
    'server reason=kicked', 'drop reason=server-silent', 'drop reason=missing-file', 'script reason=script-runtime', 'drop reason=download']
result, files, texts = play(program, 'quit')
assert result.returncode == 0 and not files, "the player's own end was written down"
print('PASS: a crash, the known reasons, and nothing for a player who leaves')

result, files, texts = play(build('torn', '-O2'), 'torn')
assert result.returncode == 0 and len(files) == 5 and all(text.endswith('\nfreeze\n') for text in texts)
print('PASS: no torn line while the game goes on')
