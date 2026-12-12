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
    data = b'PK' + bytes(i % 251 for i in range(2, 262144))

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
            if self.path != '/map.iwd':
                return super().do_GET()
            span = self.headers.get('Range')
            requests.append((span, self.headers.get('If-Range')))
            start = int(span[6:-1]) if span else 0
            self.send_response(206 if span else 200)
            self.send_header('ETag', '"map-v1"')
            self.send_header('Content-Length', str(len(data)-start))
            if span:
                self.send_header('Content-Range', f'bytes {start}-262143/262144')
            self.end_headers()
            self.wfile.write(data[start:] if span else data[:131072])
            self.wfile.flush()
            if not span:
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
            assert len(requests) == 2 and requests[0] == (None, None), requests
            span, tag = requests[1]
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
