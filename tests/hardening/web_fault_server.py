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
  overlong    the file and then 8 MB more, without Content-Length (a reply that would go on
              writing past the size the game server announced)
  huge3, huge5  Content-Length of 3 GB or 5 GB (past what the game's messages can carry),
              then the file's first bytes and the end of the connection
  cutnotag, cutnowhere, cutshifted, cutcapped, cutempty, cutrefused
              the first request is cut after half; one with a Range gets a 206 without the
              ETag (still a valid answer), a 206 without Content-Range, a 206 that starts at
              another byte, a 206 with only a part of the rest, a 206 with the right
              headers and no body, or 416; one without a Range gets the file whole
  alwayspart, alwaysrefused, wholecut
              the first request is cut after half and a Range gets a 206 without
              Content-Range (416 in alwaysrefused); the request without a Range that follows
              gets such a 206 again, 416 again, or the file cut after half
  cutswap, cutswapdate, alwaysswap
              the first request serves another version of the file (same size) and is cut
              after half; a Range gets a 206 with the rest of the real file under the real
              file's own ETag (its date only, in cutswapdate, which sends no ETag at all)
              although If-Range named the other version; a request without a Range gets
              the real file whole (that 206 again in alwaysswap)
  cutdateonly, cutsametag
              as cut, but the 206 carries only the same date, or the same ETag and another date
  partfirst   the first request, which asks for no Range, gets a 206 with the first half
  gzip, gzipnolength
              every answer is the file compressed, with Content-Encoding: gzip, although the
              client asked for no such thing; with the compressed length, or with none. A
              Range counts compressed bytes, as such servers count them
  gzipcut, gzipnolengthcut, gzipcutalways
              the same, with the first answer (every answer) cut after half
  cutgziprange, cutgzipwhole
              the first request gets the file as it is and is cut after half; one with a Range
              then gets a 206 with that range of the compressed file (cutgziprange) or the
              whole compressed file (cutgzipwhole); one without gets the whole compressed file
  gzipdrip    as gzip, its first 40 bytes one at a time
  gzipmembers as gzip, in two members, under the older name x-gzip
  gzipplain   says Content-Encoding: gzip but sends the file as it is
  gzippage    a web page, compressed
  gzipbomb    a compressed archive start and 64 MB of zeros after it
  gzipdamaged as gzip, with a wrong checksum at its end
  gziptail    as gzip, with other data after its end
  gzipendless a compressed start and then 8 MB of compressed data that holds nothing
  redirect    302 to the same file in `whole` mode at the same address (an allowed hop)
  redirftp    302 to an ftp:// address on 127.0.0.1 (FaultServer.ftp_port, a listener that
              only records connections): a hop to another kind of address
  redirfile   302 to a file:// address of a file in the test's own folder

With tls=(certificate, key) the server speaks https with that pair (made by the test for
127.0.0.1; only the test's download program trusts it).

Every request is recorded (mode, file, Range, If-Range, status, bytes sent). Used by
web_download.py (the shared download code, no game) and by the live game test.
Standard library only; nothing leaves 127.0.0.1.
"""
import gzip
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import re
import socket
import ssl
import threading
import time
import zlib

MODES = ['whole', 'slow', 'cut', 'cutnorange', 'cutalways', 'stall', 'missing', 'forbidden',
         'page', 'busy', 'change', 'nolength', 'older', 'secondmissing', 'overlong', 'huge3', 'huge5',
         'redirect', 'redirftp', 'redirfile', 'cutnotag', 'cutnowhere', 'cutshifted', 'cutcapped', 'cutempty',
         'cutrefused', 'alwayspart', 'alwaysrefused', 'wholecut', 'partfirst',
         'cutswap', 'cutswapdate', 'alwaysswap', 'cutdateonly', 'cutsametag',
         'gzip', 'gzipnolength', 'gzipcut', 'gzipnolengthcut', 'gzipcutalways', 'cutgziprange', 'cutgzipwhole',
         'gzipdrip', 'gzipmembers', 'gzipplain', 'gzippage', 'gzipbomb', 'gzipdamaged', 'gziptail', 'gzipendless']
# The first answer of these is cut after half the file.
CUT_FIRST = {'cut', 'cutnorange', 'change', 'stall', 'cutnotag', 'cutnowhere', 'cutshifted', 'cutcapped', 'cutempty',
             'cutrefused', 'alwayspart', 'alwaysrefused', 'wholecut', 'cutswap', 'cutswapdate', 'alwaysswap',
             'cutdateonly', 'cutsametag', 'gzipcut', 'gzipnolengthcut', 'cutgziprange', 'cutgzipwhole'}
# The first answer of these is the other version of the file.
OTHER_FIRST = {'change', 'cutswap', 'cutswapdate', 'alwaysswap'}
PAGE = (b'<!DOCTYPE html>\n<html><head><title>Not here</title></head>'
        b'<body><p>This hosting account has no such file.</p></body></html>\n')
LAST_MODIFIED = 'Fri, 18 Dec 2026 10:00:00 GMT'
OTHER_MODIFIED = 'Thu, 17 Dec 2026 10:00:00 GMT'


def compressed(mode, body):
    """What the gzip modes send for the file."""
    if mode == 'gzipplain':
        return body
    if mode == 'gzippage':
        return gzip.compress(PAGE)
    if mode == 'gzipbomb':
        return gzip.compress(body[:4] + bytes(64 * 1024 * 1024))
    if mode == 'gzipmembers':
        return gzip.compress(body[:100000]) + gzip.compress(body[100000:])
    if mode == 'gzipendless':
        # A stored block without data is five bytes that decode to nothing.
        start = zlib.compressobj(wbits=31)
        return start.compress(body[:4]) + start.flush(zlib.Z_SYNC_FLUSH) + b'\0\0\0\xff\xff' * (8 * 1024 * 1024 // 5)
    data = gzip.compress(body)
    if mode == 'gzipdamaged':
        data = data[:-8] + bytes(b ^ 0xff for b in data[-8:-4]) + data[-4:]
    if mode == 'gziptail':
        data += b'something else'
    return data


def etag(body):
    return '"' + hashlib.sha256(body).hexdigest()[:16] + '"'


class FaultServer:
    def __init__(self, files, port=0, other_versions=None, tls=None, file_target=None):
        """files: {name: bytes}; other_versions: {name: bytes} served first by `change`;
        tls: (certificate path, key path) for https; file_target: the path `redirfile` names."""
        self.files = dict(files)
        self.other = dict(other_versions or {})
        self.requests = []
        self.seen = {}
        self.lock = threading.Lock()
        self.release = threading.Event()
        self.scheme = 'https' if tls else 'http'
        self.file_target = file_target
        self.ftp_connections = 0
        self.ftp = socket.socket()
        self.ftp.bind(('127.0.0.1', 0))
        self.ftp.listen(8)
        self.ftp.settimeout(0.2)
        self.ftp_port = self.ftp.getsockname()[1]
        context = None
        if tls:
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            context.load_cert_chain(*tls)
        server = self

        class Handler(BaseHTTPRequestHandler):
            protocol_version = 'HTTP/1.1'

            def log_message(self, *args):
                pass

            def do_GET(self):
                server.answer(self)

        class Server(ThreadingHTTPServer):
            request_queue_size = 64

            def finish_request(self, request, client_address):
                # The TLS handshake runs in the request's own thread.
                if context:
                    try:
                        request = context.wrap_socket(request, server_side=True)
                    except (ssl.SSLError, OSError):
                        return
                super().finish_request(request, client_address)

            def handle_error(self, request, client_address):
                pass

        self.httpd = Server(('127.0.0.1', port), Handler)
        self.httpd.daemon_threads = True
        self.port = self.httpd.server_address[1]
        self.thread = threading.Thread(target=self.httpd.serve_forever, daemon=True)
        self.ftp_thread = threading.Thread(target=self.watch_ftp, daemon=True)

    def url(self, mode, name=''):
        base = f'{self.scheme}://127.0.0.1:{self.port}/{mode}'
        return f'{base}/{name}' if name else base

    def watch_ftp(self):
        while not self.release.is_set():
            try:
                connection, _ = self.ftp.accept()
            except (socket.timeout, OSError):
                continue
            with self.lock:
                self.ftp_connections += 1
            connection.close()

    def __enter__(self):
        self.thread.start()
        self.ftp_thread.start()
        return self

    def __exit__(self, *exc):
        self.stop()

    def stop(self):
        self.release.set()
        self.httpd.shutdown()
        self.httpd.server_close()
        self.ftp.close()

    def reset(self):
        with self.lock:
            self.requests.clear()
            self.seen.clear()
            self.ftp_connections = 0

    def log(self):
        with self.lock:
            return [dict(r) for r in self.requests]

    def answer(self, handler):
        match = re.match(r'^/([a-z0-9]+)/(.+)$', handler.path)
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
        if mode in ('redirect', 'redirftp', 'redirfile'):
            target = {'redirect': self.url('whole', name),
                      'redirftp': f'ftp://127.0.0.1:{self.ftp_port}/{name}',
                      'redirfile': f'file://{self.file_target}'}[mode]
            return self.send(handler, record, 302, b'moved\n', 'text/plain', {'Location': target})
        if mode in ('huge3', 'huge5'):
            record.update(status=200)
            handler.send_response(200)
            handler.send_header('Content-Type', 'application/octet-stream')
            handler.send_header('Content-Length', str(3_000_000_000 if mode == 'huge3' else 5_000_000_000))
            handler.send_header('Connection', 'close')
            handler.end_headers()
            handler.close_connection = True
            try:
                handler.wfile.write(body[:65536])
                handler.wfile.flush()
                record['sent'] = 65536
            except OSError:
                record['client_closed'] = True
            return
        if (mode in OTHER_FIRST and first) or mode == 'older':
            body = self.other.get(name) or bytes(b ^ 0x5a for b in body)
        coded = mode.startswith('gzip') or (mode in ('cutgziprange', 'cutgzipwhole') and not first)
        if coded:
            body = compressed(mode, body)
        honour_range = mode not in ('cutnorange', 'cutgzipwhole')
        start = 0
        wanted = handler.headers.get('Range')
        if wanted and honour_range:
            r = re.match(r'^bytes=(\d+)-$', wanted)
            if_range = handler.headers.get('If-Range')
            if r and (mode in ('cutgziprange', 'cutswap', 'cutswapdate', 'alwaysswap') or not if_range or if_range == etag(body) or if_range == LAST_MODIFIED):
                start = int(r[1])
        if (start and mode == 'cutrefused') or (not first and mode == 'alwaysrefused'):
            return self.send(handler, record, 416, b'', 'text/plain', {'Content-Range': f'bytes */{len(body)}'})
        if mode in ('alwayspart', 'alwaysswap') and not first:
            start = len(body) // 2
        cut = (mode in CUT_FIRST and first) or mode in ('cutalways', 'gzipcutalways') or (mode == 'wholecut' and not start)
        if start and mode == 'cutshifted':
            start += 1
        part = body[start:]
        if start and mode == 'cutcapped':
            part = part[:len(part) // 2]
        if start and mode == 'cutempty':
            part = b''
        if mode == 'partfirst':
            part = body[:len(body) // 2]
        status = 206 if start or mode == 'partfirst' else 200
        headers = {'Content-Type': 'application/octet-stream', 'ETag': etag(body),
                   'Last-Modified': LAST_MODIFIED, 'Accept-Ranges': 'none' if not honour_range else 'bytes'}
        if coded:
            headers['Content-Encoding'] = 'x-gzip' if mode == 'gzipmembers' else 'gzip'
        if mode not in ('nolength', 'overlong', 'gzipnolength', 'gzipnolengthcut'):
            headers['Content-Length'] = str(len(part))
        if start or mode == 'partfirst':
            last = len(body) if mode == 'cutempty' else start + len(part)
            headers['Content-Range'] = f'bytes {start}-{last - 1}/{len(body)}'
        if start and mode == 'cutnotag':
            del headers['ETag'], headers['Last-Modified']
        if mode in OTHER_FIRST - {'change'} and first or start and mode == 'cutsametag':
            headers['Last-Modified'] = OTHER_MODIFIED
        if mode == 'cutswapdate' or start and mode == 'cutdateonly':
            del headers['ETag']
        if start and mode in ('cutnowhere', 'alwayspart', 'wholecut'):
            del headers['Content-Range']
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
            if mode == 'gzipdrip':
                handler.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                for sent in range(1, 41):
                    handler.wfile.write(part[sent - 1:sent])
                    handler.wfile.flush()
                    time.sleep(0.01)
            while sent < limit:
                chunk = part[sent:min(limit, sent + step)]
                handler.wfile.write(chunk)
                handler.wfile.flush()
                sent += len(chunk)
                record['sent'] = sent
                if mode == 'slow':
                    time.sleep(step / 400000)
            if mode == 'overlong':
                extra = bytes(step)
                for _ in range(8 * 1024 * 1024 // step):
                    handler.wfile.write(extra)
                    sent += step
                    record['sent'] = sent
            if mode == 'stall' and first:
                record['stalled'] = True
                # Keep the connection open with no data until the test ends or 120 s pass.
                self.release.wait(120)
        except (BrokenPipeError, ConnectionResetError, OSError):
            record['client_closed'] = True
        if cut:
            record['cut'] = True

    def send(self, handler, record, status, body, kind, extra=None):
        record.update(status=status)
        handler.send_response(status)
        for key, value in (extra or {}).items():
            handler.send_header(key, value)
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
