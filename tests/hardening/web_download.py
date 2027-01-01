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
libcurl refuse ftp, as the Windows build's libcurl does. The engine's own file layer
(src/PC/qcommon/com_fileaccess.c) is linked in, so the download's file is created as the
game creates it.

The https cases use a second fault server that speaks TLS with a certificate made for
127.0.0.1 in the output folder; only the test program is told to trust it (libcurl's
CURLOPT_CAINFO in the test's own stand-in), nothing on the computer.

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

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.worker_limit import workers  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parent))
from web_fault_server import FaultServer  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
SOURCE = 'src/PC/qcommon/dl_main.c'
ACCESS = 'src/PC/qcommon/com_fileaccess.c'
PROJECTIONS = ['mac', 'windows']


def archive_bytes(seed, size, text=False):
    """A small game archive: a zip with one stored entry of random bytes, or of text (which
    a web server's compression makes much smaller; it makes random bytes a little larger)."""
    rng = random.Random(seed)
    path = Path(os.environ.get('TMPDIR', '/tmp')) / f'web_download_{os.getpid()}_{seed}.iwd'
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_STORED) as z:
        info = zipfile.ZipInfo('dl1022/filler.bin', date_time=(2026, 12, 18, 0, 0, 0))
        z.writestr(info, bytes(rng.choice(b'set the map line') if text and i % 4 else rng.getrandbits(8) & 127 if text
                               else rng.getrandbits(8) for i in range(size)))
    data = path.read_bytes()
    path.unlink()
    return data


def closed_port():
    with socket.socket() as s:
        s.bind(('127.0.0.1', 0))
        return s.getsockname()[1]


def certificate(out):
    """A self-signed certificate and key for 127.0.0.1, made on the spot."""
    cert, key = out / 'tls-cert.pem', out / 'tls-key.pem'
    if not cert.exists():
        subprocess.run(['/usr/bin/openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '2',
                        '-subj', '/CN=127.0.0.1', '-addext', 'subjectAltName=IP:127.0.0.1',
                        '-addext', 'extendedKeyUsage=serverAuth',
                        '-keyout', str(key), '-out', str(cert)], check=True, capture_output=True)
    return cert, key


# name: (mode, announced size: 'size' | 'size+1' | 'size-4096' | 0, environment, check, options)
# options: https (served over TLS), codx (CoD2x edition only), link (the download's file
# name is a link to another file before it starts), root (the game folder is elsewhere),
# text (the archive compresses well).
# A check returns a list of problems for the corrected code.
def cases(size):
    def done(r, requests=1):
        p = []
        if r['status'] != 'done':
            p.append(f"status {r['status']} ({r['reason']})")
        if r['file'] != 'present' or r.get('sha') != r['wanted']:
            p.append(f"file {r['file']} {r['size']} bytes, digest {'matches' if r.get('sha') == r['wanted'] else 'differs'}")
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

    def asked_whole(r, check):
        # After an unusable answer to the Range request: one request for the whole file.
        p = check(r)
        if len(r['requests']) == 3:
            second, third = r['requests'][1:]
            if not (second.get('range') or '').startswith('bytes=') or not second.get('if_range'):
                p.append(f"second request had Range {second.get('range')!r} and If-Range {second.get('if_range')!r}")
            if third.get('range') or third.get('if_range'):
                p.append(f"third request had Range {third.get('range')!r} and If-Range {third.get('if_range')!r}")
        return p

    def recovered(r):
        return asked_whole(r, lambda r: done(r, 3))

    def no_range(r, check):
        # A compressed transfer starts over: its bytes are not the file's bytes.
        return check(r) + [f"request with Range {x['range']!r}" for x in r['requests'] if x.get('range')]

    def wire(r, larger, check):
        sent = r['requests'][-1]['sent'] if r['requests'] else 0
        return check(r) + ([] if (sent > size) == larger else [f'{sent} bytes were sent for a file of {size}'])

    def stalled(r):
        p = resumed(r, 206)
        if int(r['milliseconds']) < 30000:
            p.append(f"ended after {r['milliseconds']} ms, before 30 seconds without data")
        return p

    def capped(r, reason, limit):
        p = failed(r, reason, 1, 10000)
        if int(r.get('largest', 0)) > limit:
            p.append(f"the file held {r['largest']} bytes, more than {limit}")
        return p

    def agent(r, name):
        return [] if all(x.get('agent') == name for x in r['requests']) else \
            [f"agents {[x.get('agent') for x in r['requests']]}, expected {name}"]

    def no_ftp(r, check):
        p = check(r)
        if r.get('ftp_connections'):
            p.append(f"{r['ftp_connections']} connections to the ftp address")
        return p

    def untouched(r, check):
        p = check(r)
        if r.get('victim') != 'unchanged':
            p.append(f"the file the link pointed to was {r.get('victim')}")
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
        # An answer to the Range request that is not surely the rest of the same file is never
        # used: the whole file is asked for once, without a Range (issue 1092).
        'cutnotag': ('cutnotag', 'size', {}, lambda r: resumed(r, 206)),
        'cutnowhere': ('cutnowhere', 'size', {}, recovered),
        'cutshifted': ('cutshifted', 'size', {}, recovered),
        'cutcapped': ('cutcapped', 'size', {}, recovered),
        'cutempty': ('cutempty', 'size', {}, recovered),
        'cutrefused': ('cutrefused', 'size', {}, recovered),
        'cutnowhere-nosize': ('cutnowhere', 0, {}, recovered),
        'cutrefused-nosize': ('cutrefused', 0, {}, recovered),
        'alwayspart': ('alwayspart', 'size', {}, lambda r: asked_whole(r, lambda r: failed(r, 'not a game file', 3))),
        'alwaysrefused': ('alwaysrefused', 'size', {},
                          lambda r: asked_whole(r, lambda r: failed(r, 'the web server answered with error 416', 3))),
        'wholecut': ('wholecut', 'size', {}, lambda r: asked_whole(r, lambda r: failed(r, 'the connection was cut', 3))),
        'partfirst': ('partfirst', 'size', {}, lambda r: failed(r, 'not a game file', 1)),
        'partfirst-nosize': ('partfirst', 0, {}, lambda r: failed(r, 'not a game file', 1)),
        # The rest of another version of the file is never joined to the part already there,
        # though its place and size are right (issue 1095).
        'cutswap': ('cutswap', 'size', {}, recovered),
        'cutswap-nosize': ('cutswap', 0, {}, recovered),
        'cutswapdate': ('cutswapdate', 'size', {}, recovered),
        'alwaysswap': ('alwaysswap', 'size', {}, lambda r: asked_whole(r, lambda r: failed(r, 'not a game file', 3))),
        'cutdateonly': ('cutdateonly', 'size', {}, lambda r: resumed(r, 206)),
        'cutsametag': ('cutsametag', 'size', {}, lambda r: resumed(r, 206)),
        'https-cutswap': ('cutswap', 'size', {}, recovered, {'https': True}),
        # A web server that compresses the file though nobody asked: the file is saved as it
        # is on the game server, and every size counts its own bytes (issue 1088).
        'gzip': ('gzip', 'size', {}, lambda r: wire(r, False, lambda r: done(r)), {'text': True}),
        'gziplarger': ('gzip', 'size', {}, lambda r: wire(r, True, lambda r: done(r))),
        'gzip-nosize': ('gzip', 0, {}, lambda r: done(r), {'text': True}),
        'gzipnolength': ('gzipnolength', 'size', {}, lambda r: done(r), {'text': True}),
        'gzipdrip': ('gzipdrip', 'size', {}, lambda r: done(r), {'text': True}),
        'gzipmembers': ('gzipmembers', 'size', {}, lambda r: done(r), {'text': True}),
        'gzipplain': ('gzipplain', 'size', {}, lambda r: done(r), {'text': True}),
        'gzipcut': ('gzipcut', 'size', {}, lambda r: no_range(r, lambda r: done(r, 2)), {'text': True}),
        'gziplargercut': ('gzipcut', 'size', {}, lambda r: no_range(r, lambda r: done(r, 2))),
        'gzipnolengthcut': ('gzipnolengthcut', 'size', {}, lambda r: no_range(r, lambda r: done(r, 2)), {'text': True}),
        'gzipnolengthcut-nosize': ('gzipnolengthcut', 0, {}, lambda r: no_range(r, lambda r: done(r, 2)), {'text': True}),
        'gzipcutalways': ('gzipcutalways', 'size', {}, lambda r: no_range(r, lambda r: failed(r, 'the connection was cut', 2)),
                          {'text': True}),
        'cutgziprange': ('cutgziprange', 'size', {}, recovered),
        'cutgzipwhole': ('cutgzipwhole', 'size', {}, lambda r: resumed(r, 200)),
        'gzippage': ('gzippage', 'size', {}, lambda r: capped(r, 'not a game file', 0)),
        'gzipwrongsize': ('gzip', 'size+1', {}, lambda r: failed(r, 'the file is not the size the server announced', 1)),
        'gzipoverlong': ('gzip', 'size-4096', {}, lambda r: capped(r, 'the file is not the size the server announced', size - 4096)),
        'gzipbomb': ('gzipbomb', 'size', {}, lambda r: capped(r, 'the file is not the size the server announced', size)),
        'gzipbomb-nospace': ('gzipbomb', 0, {'WEB_DL_DISK_FREE': '40000'},
                             lambda r: capped(r, 'not enough disk space', 1 << 20)),
        'gzipdamaged': ('gzipdamaged', 'size', {}, lambda r: failed(r, 'not a game file', 1)),
        'gziptail': ('gziptail', 'size', {}, lambda r: failed(r, 'not a game file', 1)),
        'gzipendless': ('gzipendless', 'size', {}, lambda r: capped(r, 'the file is not the size the server announced', 4)),
        'https-gzip': ('gzip', 'size', {}, lambda r: done(r), {'https': True, 'text': True}),
        'https-gzipcut': ('gzipcut', 'size', {}, lambda r: no_range(r, lambda r: done(r, 2)), {'https': True, 'text': True}),
        # Never more than the announced size, whatever the reply (issue 1054).
        'overlong': ('overlong', 'size', {}, lambda r: capped(r, 'the file is not the size the server announced', size)),
        'overlongearly': ('whole', 'size-4096', {}, lambda r: capped(r, 'the file is not the size the server announced', size - 4096)),
        'huge3': ('huge3', 0, {}, lambda r: failed(r, 'the file is too large to download', 1, 10000)),
        'huge5': ('huge5', 0, {}, lambda r: failed(r, 'the file is too large to download', 1, 10000)),
        # Every hop stays on http or https.
        'redirect': ('redirect', 'size', {}, lambda r: done(r, 2)),
        'redirftp': ('redirftp', 'size', {}, lambda r: no_ftp(r, lambda r: failed(r, 'this kind of address is not supported', 1, 5000))),
        'redirfile': ('redirfile', 'size', {}, lambda r: failed(r, 'this kind of address is not supported', 1, 5000)),
        # The download's file is made new, never written through a link.
        'link': ('whole', 'size', {}, lambda r: untouched(r, lambda r: done(r)), {'link': True}),
        'outside': ('whole', 'size', {}, lambda r: failed(r, 'the file could not be written', 0), {'root': True}),
        # An ordinary https address gets every protection the http one has.
        'https-whole': ('whole', 'size', {}, lambda r: done(r) + agent(r, 'CoD2 wwwdl'), {'https': True}),
        'https-cut': ('cut', 'size', {}, lambda r: resumed(r, 206), {'https': True}),
        'https-busy': ('busy', 'size', {}, lambda r: done(r, 2), {'https': True}),
        'https-stall': ('stall', 'size', {}, stalled, {'https': True}),
        'https-page': ('page', 'size', {}, lambda r: failed(r, 'not a game file', 1), {'https': True}),
        'https-missing': ('missing', 'size', {}, lambda r: failed(r, 'not found', 1), {'https': True}),
        'https-wrongsize': ('whole', 'size+1', {}, lambda r: failed(r, 'the file is not the size the server announced', 1),
                            {'https': True}),
        'https-nospace': ('whole', 'size', {'WEB_DL_DISK_FREE': '1000'}, lambda r: failed(r, 'not enough disk space', 0),
                          {'https': True}),
        'https-overlong': ('overlong', 'size', {}, lambda r: capped(r, 'the file is not the size the server announced', size),
                           {'https': True}),
        'https-redirftp': ('redirftp', 'size', {}, lambda r: no_ftp(r, lambda r: failed(r, 'this kind of address is not supported', 1, 5000)),
                           {'https': True}),
        # CoD2x's own zPAM download keeps CoD2x's rules, chosen by its caller's marker.
        'zpam-whole': ('whole', 0, {'WEB_DL_ZPAM': '1'}, lambda r: done(r) + agent(r, 'CoD2x'), {'https': True, 'codx': True}),
        # (CoD2x's own path leaves a failed file for its caller, CL_WWWDownload, to remove.)
        'zpam-redirftp': ('redirftp', 0, {'WEB_DL_ZPAM': '1'}, lambda r: no_ftp(r, lambda r: [] if r['status'] == 'failed' else [f"status {r['status']}"]),
                          {'https': True, 'codx': True}),
    }


def large_downloads(programs, out):
    """Repeat the 169.84 MiB transfer without a public server or a copy of the map."""
    from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
    import tempfile
    import threading

    size, stop = 178090148, 142826537  # 169.84 and 136.21 MiB on the download screen
    tag = '"large-test-1"'

    def digest(path):
        result = hashlib.sha256()
        with path.open('rb') as data:
            for chunk in iter(lambda: data.read(256 * 1024), b''):
                result.update(chunk)
        return result.hexdigest()

    def one(exe, mode, root, source, expected):
        requests = []
        resumed = threading.Event()
        finished = threading.Event()

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, *args):
                pass

            def do_GET(self):
                offset = self.headers.get('Range')
                requests.append((offset, self.headers.get('If-Range')))
                begin = stop if offset else 0
                end = size if offset or mode == 'whole' else stop
                self.send_response(206 if offset else 200)
                self.send_header('Content-Length', str(size - begin))
                self.send_header('Content-Type', 'application/octet-stream')
                self.send_header('ETag', tag)
                if offset:
                    resumed.set()
                    self.send_header('Content-Range', f'bytes {stop}-{size - 1}/{size}')
                self.end_headers()
                if offset and mode == 'abandoned':
                    finished.wait(45)
                    return
                with source.open('rb') as data:
                    data.seek(begin)
                    while data.tell() < end:
                        self.wfile.write(data.read(min(end - data.tell(), 256 * 1024)))
                    if end == stop and mode == 'pause':
                        resumed.wait(16)
                        for chunk in iter(lambda: data.read(256 * 1024), b''):
                            self.wfile.write(chunk)
                    if end == stop and mode in ('timeout', 'abandoned'):
                        resumed.wait(45)
                    # In the cut case the connection closes here, short of Content-Length.

        output = root / 'large.iwd.tmp'
        with ThreadingHTTPServer(('127.0.0.1', 0), Handler) as server:
            thread = threading.Thread(target=server.serve_forever)
            thread.start()
            try:
                url = f'http://127.0.0.1:{server.server_port}/large.iwd'
                env = {k: v for k, v in os.environ.items() if not k.startswith('WEB_DL_')}
                env.update(WEB_DL_WATCH=str(stop), no_proxy='127.0.0.1', NO_PROXY='127.0.0.1')
                env.setdefault('ASAN_OPTIONS', 'detect_leaks=0')
                result = subprocess.run([exe, url, output, str(size), '90'], text=True, capture_output=True,
                                        env=env, timeout=100, check=True)
            finally:
                resumed.set()
                finished.set()
                server.shutdown()
                thread.join()
        print(f'{exe.name} {mode} {requests}', result.stdout, sep='\n', flush=True)
        assert not result.stderr, result.stderr
        wanted = [(None, None)]
        if mode in ('cut', 'timeout', 'abandoned'):
            wanted.append((f'bytes={stop}-', tag))
        assert requests == wanted, requests
        if mode in ('pause', 'timeout', 'abandoned'):
            calls, ms = map(int, re.search(r'WATCH calls=(\d+) ms=(\d+)', result.stdout).groups())
            assert calls > 100 and ms >= (15000 if mode == 'pause' else 29000), (calls, ms)
        if mode == 'abandoned':
            assert 'status=failed ' in result.stdout and 'reason=no data for 30 seconds' in result.stdout
            assert 'in_progress=0 ' in result.stdout and not output.exists()
            assert 60000 <= ms < 75000, ms
            print(f'PASS {exe.name} returned failure to client after {ms} ms', flush=True)
            return
        assert 'status=done ' in result.stdout and f'count={size} ' in result.stdout
        assert output.stat().st_size == size and digest(output) == expected
        output.unlink()
        print(f'PASS {exe.name} {mode}: {size} bytes, sha256 {expected}', flush=True)

    with tempfile.TemporaryDirectory(dir=out) as folder:
        root = Path(folder)
        source = root / 'source.iwd'
        # One stored entry. Measure the ZIP headers first, then stream the payload.
        name = 'large/data.bin'
        with zipfile.ZipFile(source, 'w') as archive:
            archive.writestr(name, b'')
        remaining = size - source.stat().st_size
        chunk = bytes(range(256)) * 1024
        with zipfile.ZipFile(source, 'w') as archive, archive.open(zipfile.ZipInfo(name), 'w') as data:
            while remaining:
                n = min(len(chunk), remaining)
                data.write(chunk[:n])
                remaining -= n
        assert source.stat().st_size == size
        expected = digest(source)
        for exe in programs.values():
            for mode in ('whole', 'pause', 'cut', 'timeout', 'abandoned'):
                one(exe, mode, root, source, expected)
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--build', type=Path, required=True, help='a configured COD2_X64 build directory')
    parser.add_argument('--baseline', help='compile dl_main.c from this local git commit')
    parser.add_argument('--large', action='store_true', help='169.84 MiB whole, paused, cut and timed out')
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

    size = 600 * 1024
    real = archive_bytes(1022, size)
    other = archive_bytes(1023, size)
    compressed = archive_bytes(1024, size, text=True)
    assert len(real) == len(other) == len(compressed)
    table = cases(len(real))
    for name in args.case or []:
        if name not in table:
            parser.error(f'unknown case: {name}')
    chosen = [n for n in (args.case or list(table))
              if codx or not (table[n][4] if len(table[n]) > 4 else {}).get('codx')]
    if not chosen:
        parser.error(f'no cases selected for {label}')
    if args.case and len(chosen) != len(args.case):
        parser.error(f'case unavailable for {label}: ' + ', '.join(n for n in args.case if n not in chosen))

    text = (subprocess.check_output(['git', 'show', f'{args.baseline}:{SOURCE}'], cwd=ROOT, text=True)
            if args.baseline else (ROOT / SOURCE).read_text())
    driver = out / 'driver.o'
    subprocess.run([*flags, '-c', str(ROOT / 'tests/hardening/web_download.c'), '-o', str(driver)],
                   cwd=ROOT, check=True)
    access_text = (subprocess.check_output(['git', 'show', f'{args.baseline}:{ACCESS}'], cwd=ROOT, text=True)
                   if args.baseline else (ROOT / ACCESS).read_text())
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
        access = out / 'com_fileaccess.o'
        subprocess.run([*flags, '-iquote', str(ROOT / 'src/PC/qcommon'), '-x', 'c', '-c', '-', '-o', str(access)],
                       input=access_text, text=True, cwd=ROOT, check=True)
        exe = out / f'web_download_{projection}'
        subprocess.run(['clang', '-fsanitize=address,undefined', '-Wl,-U,_DL_FailureReason',
                        '-Wl,-U,_DL_Cod2xExpectZip', str(driver), str(obj), str(access),
                        '-framework', 'CoreFoundation', '-lcurl', '-lz', '-o', str(exe)],
                       check=True)
        programs[projection] = exe

    if args.large:
        return large_downloads(programs, out)
    cert, key = certificate(out)
    victim_bytes = b'a file of the player\'s own, outside the download\n'
    outside = out / 'elsewhere'
    outside.mkdir(exist_ok=True)
    files = {}
    others = {}
    for projection in programs:
        for name in chosen:
            files[f'{projection}-{name}.iwd'] = compressed if (table[name][4] if len(table[name]) > 4 else {}).get('text') else real
            others[f'{projection}-{name}.iwd'] = other

    results = {}
    target = outside / 'redirect-target.txt'
    target.write_bytes(victim_bytes)
    with FaultServer(files, other_versions=others, file_target=target) as plain, \
            FaultServer(files, other_versions=others, tls=(cert, key), file_target=target) as secure:
        def run(projection, name):
            mode, announced, env, _ = table[name][:4]
            options = table[name][4] if len(table[name]) > 4 else {}
            server = secure if options.get('https') else plain
            file = f'{projection}-{name}.iwd'
            local = out / 'files' / f'{file}.tmp'
            local.parent.mkdir(exist_ok=True)
            if local.exists() or local.is_symlink():
                local.unlink()
            victim = outside / f'{projection}-{name}.own'
            if options.get('link'):
                victim.write_bytes(victim_bytes)
                local.symlink_to(victim)
            if mode == 'refused':
                url = f'http://127.0.0.1:{closed_port()}/{file}'
            elif mode == 'ftp':
                url = f'ftp://127.0.0.1:{closed_port()}/{file}'
            else:
                url = server.url(mode, file)
            announce = {'size': len(real), 'size+1': len(real) + 1, 'size-4096': len(real) - 4096}.get(announced, 0)
            environ = {k: v for k, v in os.environ.items() if not k.startswith('WEB_DL_')}
            environ.update(env)
            environ['WEB_DL_CA'] = str(cert)
            if options.get('root'):
                # The game's folder is another one: the download's file is outside it.
                environ['WEB_DL_ROOT'] = str(outside)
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
            result.setdefault('largest', '0')
            if result['file'] == 'present':
                result['sha'] = hashlib.sha256(local.read_bytes()).hexdigest()
            result['wanted'] = hashlib.sha256(files[file]).hexdigest()
            if options.get('link'):
                result['victim'] = 'unchanged' if victim.read_bytes() == victim_bytes else 'overwritten'
            result['requests'] = [r for r in server.log() if r['path'].endswith('/' + file)]
            if mode in ('redirect',):
                result['requests'] = [r for r in server.log() if r['path'].endswith('/' + file)]
            result['ftp_connections'] = server.ftp_connections if mode == 'redirftp' else 0
            result['console'] = [x for x in done.stdout.splitlines() if x.startswith('engine')]
            result['exit'] = done.returncode
            if done.returncode:
                result['stderr'] = done.stderr[-3000:]
            return projection, name, result

        # Start the 30-second timeouts first so short cases can fill the other slots.
        jobs = [(p, n) for p in programs for n in chosen]
        jobs.sort(key=lambda job: table[job[1]][0] != 'stall')
        with ThreadPoolExecutor(max_workers=workers(8)) as pool:
            for projection, name, result in pool.map(lambda job: run(*job), jobs):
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
