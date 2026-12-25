"""Serve the WasmFS download fixture to a fresh local Chrome profile."""
import argparse
import functools
from http.server import ThreadingHTTPServer
import io
from pathlib import Path
import queue
import subprocess
import sys
import tempfile
import threading
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/web'))
from check_browser import LoopbackSite, stop


def archive(marker):
    """An archive with one stored file, 262144 bytes in all, as write_archive() in archive_resume.c."""
    data = io.BytesIO()
    with zipfile.ZipFile(data, 'w') as file:
        file.writestr(zipfile.ZipInfo('a'), bytes((i + marker) % 251 for i in range(31, 262144 - 69)))
    assert len(data.getvalue()) == 262144
    return data.getvalue()


def check(browser, build, ignore_range=False, omit_tag=False, fallback=False, split_range=False, streamed=False):
    result = queue.Queue()
    requests = []
    finished = threading.Event()
    archives = {name: archive(marker) for marker, name in enumerate(('/a/map.iwd', '/b/map.iwd'))}

    class Site(LoopbackSite):
        def do_POST(self):
            message = self.rfile.read(int(self.headers['Content-Length'])).decode()
            self.send_response(204)
            self.end_headers()
            if message.startswith(('verified', 'error', 'abort', 'failed', 'rejection', 'Assertion')):
                result.put(message)
            else:
                print(message)

        def do_GET(self):
            if self.path not in archives:
                return super().do_GET()
            span = self.headers.get('Range')
            data = archives[self.path]
            requests.append((self.path, span, self.headers.get('If-Range')))
            if fallback and span:
                self.send_error(404)
                return
            partial = span and not ignore_range
            start = int(span[6:-1]) if partial else 0
            end = min(start + 49152, len(data)) if partial and split_range else len(data)
            self.send_response(206 if partial else 200)
            if not (omit_tag and partial):
                self.send_header('ETag', '"map-v1"')
            # The first response supplies a known size. A later full reply
            # can still identify the same file by its strong ETag alone.
            if not (streamed and (self.path == '/b/map.iwd' or (span and ignore_range))):
                self.send_header('Content-Length', str(end-start))
            if partial:
                self.send_header('Content-Range', f'bytes {start}-{end-1}/{len(data)}')
            self.end_headers()
            if ignore_range and len(requests) == 3:
                # The host sends the whole file, but the connection drops
                # before the reply reaches the prefix saved by the first page.
                self.wfile.write(data[:1024])
                self.close_connection = True
                return
            interrupt = len(requests) == 1
            self.wfile.write(data[:131072] if interrupt else data[start:end])
            self.wfile.flush()
            if interrupt:
                finished.wait(30)

    handler = functools.partial(Site, directory=build)
    with ThreadingHTTPServer(('127.0.0.1', 0), handler) as server, tempfile.TemporaryDirectory() as profile:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        proc = subprocess.Popen([browser, '--headless=new', '--no-first-run', '--disable-background-networking',
                                 '--disable-sync', '--use-mock-keychain', '--user-data-dir=' + profile,
                                 f'http://127.0.0.1:{server.server_port}/archive_resume.html'],
                                start_new_session=True)
        try:
            if fallback:
                assert result.get(timeout=30) == 'failed -404'
            message = result.get(timeout=30)
            assert message == 'verified', message
            assert requests[:2] == [('/a/map.iwd', None, None), ('/b/map.iwd', None, None)], requests
            if split_range:
                assert requests[2:] == [('/a/map.iwd', f'bytes={i}-', '"map-v1"')
                                        for i in range(131072, 262144, 49152)], requests
            else:
                assert len(requests) == (4 if ignore_range or omit_tag else 3), requests
            assert requests[2][0] == '/a/map.iwd', requests
            _, span, tag = requests[2]
            assert span and span.startswith('bytes=') and tag == '"map-v1"', requests
            if ignore_range:
                assert int(span[6:-1]) > 1024 and requests[3] == requests[2], requests
            if omit_tag:
                assert requests[3] == ('/a/map.iwd', None, None), requests
            print('Game fallback released the partial' if fallback else 'Download resumed and installed correctly', requests)
        finally:
            finished.set()
            stop(proc)
            server.shutdown()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('browser')
    parser.add_argument('build', type=Path)
    parser.add_argument('--streamed', action='store_true',
                        help='omit Content-Length for the second server and full replies to Range')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--omit-tag', action='store_true',
                      help='omit the ETag on a partial reply and require a complete retry')
    mode.add_argument('--ignore-range', action='store_true',
                      help='interrupt a full reply and verify the retry keeps the original offset')
    mode.add_argument('--split-range', action='store_true',
                      help='serve the saved map tail in several consecutive partial responses')
    mode.add_argument('--fallback', action='store_true',
                      help='return HTTP 404 on resume and install the archive over the game connection')
    args = parser.parse_args()
    check(args.browser, args.build, args.ignore_range, args.omit_tag, args.fallback, args.split_range, args.streamed)
