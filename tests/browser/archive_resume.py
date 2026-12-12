"""Serve the WasmFS download fixture to a fresh local Chrome profile."""
import argparse
import functools
from http.server import ThreadingHTTPServer
from pathlib import Path
import queue
import subprocess
import sys
import tempfile
import threading

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/web'))
from check_browser import LoopbackSite, stop


def check(browser, build):
    result = queue.Queue()
    requests = []
    finished = threading.Event()
    archives = {name: b'PK' + bytes((i+marker) % 251 for i in range(2, 262144))
                for marker, name in enumerate(('/a/map.iwd', '/b/map.iwd'))}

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
            start = int(span[6:-1]) if span else 0
            self.send_response(206 if span else 200)
            self.send_header('ETag', '"map-v1"')
            self.send_header('Content-Length', str(len(data)-start))
            if span:
                self.send_header('Content-Range', f'bytes {start}-262143/262144')
            self.end_headers()
            interrupt = len(requests) == 1
            self.wfile.write(data[:131072] if interrupt else data[start:])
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
            message = result.get(timeout=30)
            assert message == 'verified', message
            assert requests[:2] == [('/a/map.iwd', None, None), ('/b/map.iwd', None, None)], requests
            assert len(requests) == 3 and requests[2][0] == '/a/map.iwd', requests
            _, span, tag = requests[2]
            assert span and span.startswith('bytes=') and tag == '"map-v1"', requests
            print('Download resumed and installed correctly', requests)
        finally:
            finished.set()
            stop(proc)
            server.shutdown()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('browser')
    parser.add_argument('build', type=Path)
    args = parser.parse_args()
    check(args.browser, args.build)
