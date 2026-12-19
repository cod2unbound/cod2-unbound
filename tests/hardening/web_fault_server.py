#!/usr/bin/env python3
"""A web server on 127.0.0.1 that serves game files well or badly, for download tests.

The first part of a request's path names how the file is served; the rest names
the file: http://127.0.0.1:PORT/<mode>/<file>. Every mode answers a later
request for the same file as `whole` does, honouring a Range request tied to the
file's ETag with If-Range, unless the mode says otherwise.

  whole       the file, with Content-Length, ETag and Last-Modified
  slow        the same, at about 400 KB a second (long enough to see the download screen)
  cut         the first request is cut after half the file; later ones honour Range
  cutnorange  the first request is cut after half; later ones ignore Range and send it whole
  cutalways   every request is cut after half
  stall       the first request stops sending after half and keeps the connection open
  missing     404 Not Found
  forbidden   403 Forbidden
  page        200 OK with a web page instead of the file
  busy        503 Service Unavailable once, then the file
  change      the first request serves another version of the file (same size, another
              ETag) and is cut after half; later requests serve the real file, so a
              Range tied to the first version's ETag gets the whole new file
  nolength    the whole file without Content-Length (the end of the connection ends it)
  older       always the other version of the file (a game archive of the same size that is
              not the one the game server uses), as a host with an older copy would serve it
  secondmissing  files in main/ answer 404, the others are served whole (the second of two
              files a player needs is missing on the host)

Every request is recorded (mode, file, Range, If-Range, status, bytes sent). Used by
web_download.py (the shared download code, no game) and by the live game test.
Standard library only; nothing leaves 127.0.0.1.
"""
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import re
import threading
import time

MODES = ['whole', 'slow', 'cut', 'cutnorange', 'cutalways', 'stall', 'missing', 'forbidden',
         'page', 'busy', 'change', 'nolength', 'older', 'secondmissing']
PAGE = (b'<!DOCTYPE html>\n<html><head><title>Not here</title></head>'
        b'<body><p>This hosting account has no such file.</p></body></html>\n')
LAST_MODIFIED = 'Fri, 18 Dec 2026 10:00:00 GMT'


def etag(body):
    return '"' + hashlib.sha256(body).hexdigest()[:16] + '"'


class FaultServer:
    def __init__(self, files, port=0, other_versions=None):
        """files: {name: bytes}; other_versions: {name: bytes} served first by `change`."""
        self.files = dict(files)
        self.other = dict(other_versions or {})
        self.requests = []
        self.seen = {}
        self.lock = threading.Lock()
        self.release = threading.Event()
        server = self

        class Handler(BaseHTTPRequestHandler):
            protocol_version = 'HTTP/1.1'

            def log_message(self, *args):
                pass

            def do_GET(self):
                server.answer(self)

        class Server(ThreadingHTTPServer):
            request_queue_size = 64

        self.httpd = Server(('127.0.0.1', port), Handler)
        self.httpd.daemon_threads = True
        self.port = self.httpd.server_address[1]
        self.thread = threading.Thread(target=self.httpd.serve_forever, daemon=True)

    def url(self, mode, name=''):
        return f'http://127.0.0.1:{self.port}/{mode}/{name}' if name else f'http://127.0.0.1:{self.port}/{mode}'

    def __enter__(self):
        self.thread.start()
        return self

    def __exit__(self, *exc):
        self.stop()

    def stop(self):
        self.release.set()
        self.httpd.shutdown()
        self.httpd.server_close()

    def reset(self):
        with self.lock:
            self.requests.clear()
            self.seen.clear()

    def log(self):
        with self.lock:
            return [dict(r) for r in self.requests]

    def answer(self, handler):
        match = re.match(r'^/([a-z]+)/(.+)$', handler.path)
        record = {'time': time.time(), 'path': handler.path, 'range': handler.headers.get('Range'),
                  'if_range': handler.headers.get('If-Range'),
                  'agent': handler.headers.get('User-Agent'), 'status': None, 'sent': 0}
        with self.lock:
            self.requests.append(record)
            key = handler.path
            count = self.seen.get(key, 0)
            self.seen[key] = count + 1
        if not match or match[1] not in MODES or match[2] not in self.files:
            return self.send(handler, record, 404, b'not found\n', 'text/plain')
        mode, name = match[1], match[2]
        record['mode'] = mode
        first = count == 0
        body = self.files[name]
        if mode == 'missing':
            return self.send(handler, record, 404, b'<html><body>404</body></html>\n', 'text/html')
        if mode == 'forbidden':
            return self.send(handler, record, 403, b'<html><body>403</body></html>\n', 'text/html')
        if mode == 'page':
            return self.send(handler, record, 200, PAGE, 'text/html')
        if mode == 'busy' and first:
            return self.send(handler, record, 503, b'<html><body>busy</body></html>\n', 'text/html')
        if mode == 'secondmissing' and name.startswith('main/'):
            return self.send(handler, record, 404, b'<html><body>404</body></html>\n', 'text/html')
        if (mode == 'change' and first) or mode == 'older':
            body = self.other.get(name) or bytes(b ^ 0x5a for b in body)
        honour_range = not (mode == 'cutnorange')
        start = 0
        wanted = handler.headers.get('Range')
        if wanted and honour_range:
            r = re.match(r'^bytes=(\d+)-$', wanted)
            if_range = handler.headers.get('If-Range')
            if r and (not if_range or if_range == etag(body) or if_range == LAST_MODIFIED):
                start = int(r[1])
        cut = (mode in ('cut', 'cutnorange', 'change', 'stall') and first) or mode == 'cutalways'
        part = body[start:]
        status = 206 if start else 200
        headers = {'Content-Type': 'application/octet-stream', 'ETag': etag(body),
                   'Last-Modified': LAST_MODIFIED, 'Accept-Ranges': 'none' if not honour_range else 'bytes'}
        if mode != 'nolength':
            headers['Content-Length'] = str(len(part))
        if start:
            headers['Content-Range'] = f'bytes {start}-{len(body) - 1}/{len(body)}'
        record.update(status=status, start=start, total=len(body))
        handler.send_response(status)
        for k, v in headers.items():
            handler.send_header(k, v)
        handler.send_header('Connection', 'close')
        handler.end_headers()
        handler.close_connection = True
        limit = len(part) // 2 if cut else len(part)
        try:
            sent = 0
            step = 16384
            while sent < limit:
                chunk = part[sent:min(limit, sent + step)]
                handler.wfile.write(chunk)
                handler.wfile.flush()
                sent += len(chunk)
                record['sent'] = sent
                if mode == 'slow':
                    time.sleep(step / 400000)
            if mode == 'stall' and first:
                record['stalled'] = True
                # Keep the connection open with no data until the test ends or 120 s pass.
                self.release.wait(120)
        except (BrokenPipeError, ConnectionResetError, OSError):
            record['client_closed'] = True
        if cut:
            record['cut'] = True

    def send(self, handler, record, status, body, kind):
        record.update(status=status)
        handler.send_response(status)
        handler.send_header('Content-Type', kind)
        handler.send_header('Content-Length', str(len(body)))
        handler.send_header('Connection', 'close')
        handler.end_headers()
        handler.close_connection = True
        try:
            handler.wfile.write(body)
            record['sent'] = len(body)
        except OSError:
            record['client_closed'] = True


if __name__ == '__main__':
    import argparse
    import sys
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--port', type=int, default=0)
    parser.add_argument('--file', action='append', default=[], help='name=path, served as <mode>/<name>')
    parser.add_argument('--log', help='write the request log here (JSON lines) when stopped')
    args = parser.parse_args()
    files = {}
    for spec in args.file:
        name, _, path = spec.partition('=')
        files[name] = open(path, 'rb').read()
    with FaultServer(files, args.port) as s:
        print(json.dumps({'port': s.port}), flush=True)
        try:
            sys.stdin.read()
        finally:
            if args.log:
                with open(args.log, 'w') as f:
                    for r in s.log():
                        f.write(json.dumps(r) + '\n')
