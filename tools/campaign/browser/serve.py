"""Loopback only. Serve the private build, never a directory or game files."""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import shutil

FILES = {'window.html', 'window.js', 'client.html', 'client.js',
         'campaign_client.js', 'campaign_client.wasm'}
TYPES = {'.js': 'text/javascript', '.html': 'text/html', '.wasm': 'application/wasm'}


class Page(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.headers.get('Host') != f'127.0.0.1:{self.server.server_port}':
            return self.send_error(403)
        name = 'window.html' if self.path == '/' else self.path[1:]
        if name not in FILES:
            return self.send_error(404)
        file = self.server.folder/name
        if not file.is_file() or file.is_symlink():
            return self.send_error(404)
        with file.open('rb') as data:
            self.send_response(200)
            self.send_header('Content-Length', str(file.stat().st_size))
            self.send_header('Content-Type', TYPES[file.suffix])
            self.send_header('Cache-Control', 'no-store')
            self.send_header('Cross-Origin-Opener-Policy', 'same-origin')
            self.send_header('Cross-Origin-Embedder-Policy', 'require-corp')
            self.send_header('Cross-Origin-Resource-Policy', 'same-origin')
            self.send_header('Content-Security-Policy',
                             "default-src 'none'; script-src 'self' 'wasm-unsafe-eval'; "
                             "worker-src 'self' blob:; frame-src 'self'; frame-ancestors 'self'; "
                             "connect-src 'self'; style-src 'unsafe-inline'; base-uri 'none'")
            self.end_headers()
            shutil.copyfileobj(data, self.wfile)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--port', type=int, default=18763)
    args = parser.parse_args()
    with ThreadingHTTPServer(('127.0.0.1', args.port), Page) as server:
        server.folder = args.folder.resolve()
        print(f'http://127.0.0.1:{server.server_port}/', flush=True)
        server.serve_forever()
