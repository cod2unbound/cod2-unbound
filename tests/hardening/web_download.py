#!/usr/bin/env python3
"""The shared web download code against a web server that misbehaves on purpose.

Compiles src/PC/qcommon/dl_main.c with the engine's own flags from a configured
COD2_X64 build (Original or CoD2x, by the build's flags), links it with the Mac's
libcurl and small stand-ins (web_download.c), and downloads one game archive per
case from web_fault_server.py on 127.0.0.1. Each case checks what the player's
game does: the file arrives whole and correct, or the download fails with a plain
reason, quickly where it should, and leaves no partial file behind.

The code is compiled twice: as the Mac and Linux builds compile it (with libcurl's
own header), and as the Windows build compiles it (its own libcurl declarations,
no Mac-only parts), still run here against the Mac's libcurl. The `ftp` case makes
libcurl refuse ftp, as the Windows build's libcurl does.

  python3 -B tests/hardening/web_download.py --build build-macos
  python3 -B tests/hardening/web_download.py --build build-macos --baseline <commit>

--baseline compiles dl_main.c from an older commit to show which cases fail there.
Cases with a stall take about 30 seconds each; they run side by side.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import random
import re
import shlex
import socket
import subprocess
import sys
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from web_fault_server import FaultServer  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
SOURCE = 'src/PC/qcommon/dl_main.c'
PROJECTIONS = ['mac', 'windows']


def archive_bytes(seed, size):
    """A small game archive: a zip with one stored entry of random bytes."""
    rng = random.Random(seed)
    path = Path(os.environ.get('TMPDIR', '/tmp')) / f'web_download_{os.getpid()}_{seed}.iwd'
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_STORED) as z:
        info = zipfile.ZipInfo('dl1022/filler.bin', date_time=(2026, 12, 18, 0, 0, 0))
        z.writestr(info, bytes(rng.getrandbits(8) for _ in range(size)))
    data = path.read_bytes()
    path.unlink()
    return data


def closed_port():
    with socket.socket() as s:
        s.bind(('127.0.0.1', 0))
        return s.getsockname()[1]


# name: (mode, announced size: 'size' | 'size+1' | 0, environment, check)
# A check returns a list of problems for the corrected code.
def cases(size, real_sha):
    def done(r, requests=1):
        p = []
        if r['status'] != 'done':
            p.append(f"status {r['status']} ({r['reason']})")
        if r['file'] != 'present' or r.get('sha') != real_sha:
            p.append(f"file {r['file']} {r['size']} bytes, digest {'matches' if r.get('sha') == real_sha else 'differs'}")
        if len(r['requests']) != requests:
            p.append(f"{len(r['requests'])} requests, expected {requests}")
        return p

    def failed(r, reason, requests=None, quick=None):
        p = []
        if r['status'] != 'failed' and not (r['began'] == '0' and r['status'] == 'failed'):
            p.append(f"status {r['status']}, expected failed")
        if r['reason'] != reason:
            p.append(f"reason '{r['reason']}', expected '{reason}'")
        if r['file'] != 'absent':
            p.append(f"a {r['size']}-byte file was left behind")
        if requests is not None and len(r['requests']) != requests:
            p.append(f"{len(r['requests'])} requests, expected {requests}")
        if quick is not None and int(r['milliseconds']) > quick:
            p.append(f"took {r['milliseconds']} ms, expected under {quick}")
        return p

    def resumed(r, status):
        p = done(r, 2)
        if len(r['requests']) == 2:
            second = r['requests'][1]
            if not (second.get('range') or '').startswith('bytes=') or not second.get('if_range'):
                p.append(f"second request had Range {second.get('range')!r} and If-Range {second.get('if_range')!r}")
            if second.get('status') != status:
                p.append(f"second answer {second.get('status')}, expected {status}")
        return p

    def stalled(r):
        p = resumed(r, 206)
        if int(r['milliseconds']) < 30000:
            p.append(f"ended after {r['milliseconds']} ms, before 30 seconds without data")
        return p

    return {
        'whole': ('whole', 'size', {}, lambda r: done(r)),
        'nolength': ('nolength', 'size', {}, lambda r: done(r)),
        'cut': ('cut', 'size', {}, lambda r: resumed(r, 206)),
        'cutnorange': ('cutnorange', 'size', {}, lambda r: resumed(r, 200)),
        'change': ('change', 'size', {}, lambda r: resumed(r, 200)),
        'busy': ('busy', 'size', {}, lambda r: done(r, 2)),
        'stall': ('stall', 'size', {}, stalled),
        'cutalways': ('cutalways', 'size', {}, lambda r: failed(r, 'the connection was cut', 2)),
        'missing': ('missing', 'size', {}, lambda r: failed(r, 'not found', 1)),
        'forbidden': ('forbidden', 'size', {}, lambda r: failed(r, 'the web server refused it', 1)),
        'page': ('page', 'size', {}, lambda r: failed(r, 'not a game file', 1)),
        'wrongsize': ('whole', 'size+1', {}, lambda r: failed(r, 'the file is not the size the server announced', 1)),
        'refused': ('refused', 'size', {}, lambda r: failed(r, 'the address did not answer', 0, 5000)),
        'ftp': ('ftp', 'size', {'WEB_DL_NO_FTP': '1'},
                lambda r: failed(r, 'this kind of address is not supported', 0, 2000)),
        'nospace': ('whole', 'size', {'WEB_DL_DISK_FREE': '1000'}, lambda r: failed(r, 'not enough disk space', 0)),
        'nospacelate': ('whole', 0, {'WEB_DL_DISK_FREE': '1000'}, lambda r: failed(r, 'not enough disk space', 1)),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--build', type=Path, required=True, help='a configured COD2_X64 build directory')
    parser.add_argument('--baseline', help='compile dl_main.c from this local git commit')
    parser.add_argument('--case', action='append', help='run only these cases')
    parser.add_argument('--projection', action='append', choices=PROJECTIONS)
    parser.add_argument('--output', type=Path, help='folder for objects, files and the result (default: in the build)')
    args = parser.parse_args()

    entries = json.loads((args.build / 'compile_commands.json').read_text())
    entry = next(e for e in entries if e['file'].endswith('/' + SOURCE))
    flags = shlex.split(entry['command'])
    flags = flags[:flags.index('-o')]
    old_root = entry['file'][:-len('/' + SOURCE)]
    flags = [f.replace(old_root, str(ROOT)) for f in flags if f not in ('-DNDEBUG', '-c')]
    flags += ['-UNDEBUG', '-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-w']
    codx = '-DCOD2_CODX=1' in flags
    label = ('codx' if codx else 'stock') + ('-baseline-' + args.baseline[:8] if args.baseline else '')
    out = (args.output or args.build / 'web-download-test').resolve() / label
    out.mkdir(parents=True, exist_ok=True)

    text = (subprocess.check_output(['git', 'show', f'{args.baseline}:{SOURCE}'], cwd=ROOT, text=True)
            if args.baseline else (ROOT / SOURCE).read_text())
    driver = out / 'driver.o'
    subprocess.run([*flags, '-c', str(ROOT / 'tests/hardening/web_download.c'), '-o', str(driver)],
                   cwd=ROOT, check=True)
    programs = {}
    for projection in args.projection or PROJECTIONS:
        source = text
        if projection == 'windows':
            # What the Windows build compiles: its own libcurl declarations and no Mac-only part.
            source = source.replace('#if (defined(__APPLE__) || defined(__linux__)) && defined(COD2_X64)', '#if 0')
            source = source.replace('#if defined(__APPLE__) && defined(COD2_X64)', '#if 0')
        obj = out / f'dl_main_{projection}.o'
        subprocess.run([*flags, '-Dcurl_easy_init=test_curl_easy_init', '-iquote', str(ROOT / 'src/PC/qcommon'),
                        '-x', 'c', '-c', '-', '-o', str(obj)], input=source, text=True, cwd=ROOT, check=True)
        exe = out / f'web_download_{projection}'
        subprocess.run(['clang', '-fsanitize=address,undefined', '-Wl,-U,_DL_FailureReason', str(driver), str(obj),
                        '-lcurl', '-o', str(exe)],
                       check=True)
        programs[projection] = exe

    size = 600 * 1024
    real = archive_bytes(1022, size)
    other = archive_bytes(1023, size)
    assert len(real) == len(other)
    real_sha = hashlib.sha256(real).hexdigest()
    table = cases(len(real), real_sha)
    chosen = args.case or list(table)
    files = {}
    others = {}
    for projection in programs:
        for name in chosen:
            files[f'{projection}-{name}.iwd'] = real
            others[f'{projection}-{name}.iwd'] = other

    results = {}
    with FaultServer(files, other_versions=others) as server:
        def run(projection, name):
            mode, announced, env, _ = table[name]
            file = f'{projection}-{name}.iwd'
            local = out / 'files' / f'{file}.tmp'
            local.parent.mkdir(exist_ok=True)
            if local.exists():
                local.unlink()
            if mode == 'refused':
                url = f'http://127.0.0.1:{closed_port()}/{file}'
            elif mode == 'ftp':
                url = f'ftp://127.0.0.1:{closed_port()}/{file}'
            else:
                url = server.url(mode, file)
            announce = {'size': len(real), 'size+1': len(real) + 1}.get(announced, 0)
            environ = {k: v for k, v in os.environ.items() if not k.startswith('WEB_DL_')}
            environ.update(env)
            environ.setdefault('ASAN_OPTIONS', 'detect_leaks=0')
            done = subprocess.run([str(programs[projection]), url, str(local), str(announce), '75'],
                                  capture_output=True, text=True, env=environ, timeout=120)
            line = next((x for x in done.stdout.splitlines() if x.startswith('RESULT ')), '')
            result = dict(re.findall(r'(\w+)=((?:(?! \w+=).)*)', line[len('RESULT '):]))
            result.setdefault('status', 'no result')
            result.setdefault('reason', '')
            result.setdefault('file', '?')
            result.setdefault('size', '-1')
            result.setdefault('began', '?')
            result.setdefault('milliseconds', '0')
            if result['file'] == 'present':
                result['sha'] = hashlib.sha256(local.read_bytes()).hexdigest()
            result['requests'] = [r for r in server.log() if r['path'].endswith('/' + file)]
            result['console'] = [x for x in done.stdout.splitlines() if x.startswith('engine')]
            result['exit'] = done.returncode
            if done.returncode:
                result['stderr'] = done.stderr[-3000:]
            return projection, name, result

        with ThreadPoolExecutor(max_workers=8) as pool:
            for projection, name, result in pool.map(lambda job: run(*job),
                                                     [(p, n) for p in programs for n in chosen]):
                problems = table[name][3](result)
                if result['exit']:
                    problems.append(f"exit {result['exit']}: {result.get('stderr', '')[-400:]}")
                result['problems'] = problems
                results[f'{projection} {name}'] = result
                print(f"{'PASS' if not problems else 'FAIL'} {projection:7} {name:11} {result['status']:11} "
                      f"{result['milliseconds']:>6} ms  {len(result['requests'])} requests  "
                      f"reason '{result['reason']}'" + (f"  -- {'; '.join(problems)}" if problems else ''),
                      flush=True)
    (out / 'result.json').write_text(json.dumps(results, indent=2, default=str) + '\n')
    failures = sum(1 for r in results.values() if r['problems'])
    print(f'{label}: {len(results) - failures} of {len(results)} cases pass ({out / "result.json"})')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
