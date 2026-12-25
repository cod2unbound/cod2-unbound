#!/usr/bin/python3
"""Loopback update feed and stand-in dedicated server for the launcher flow tests."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import shutil
import signal
import socket
import subprocess
import sys
import threading


def dedicated():
    port = int(sys.argv[sys.argv.index("net_port") + 1])
    parent = os.getppid()
    config = Path("main", sys.argv[sys.argv.index("+exec") + 1]).read_text()
    if "Birch Holdouts" in config:  # A server that does not stop when it is asked to.
        signal.signal(signal.SIGTERM, signal.SIG_IGN)
    players = b'0 8 "Juniper"\n3 12 "Linden"\n' if "Juniper Rifles" in config else b""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as server:
        server.bind(("127.0.0.1", port))
        server.settimeout(0.5)
        while os.getppid() == parent:
            try:
                packet, peer = server.recvfrom(1024)
            except socket.timeout:
                continue
            if packet.startswith(b"\xff\xff\xff\xffgetstatus"):
                server.sendto(
                    b'\xff\xff\xff\xffstatusResponse\n\\mapname\\mp_toujane\\sv_maxclients\\12\n'
                    + players, peer
                )


class Feed(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/releases.json":
            version = "9.0.0"
            github = f"https://github.com/cod2unbound/cod2-unbound/releases/download/v{version}/"
            assets = [
                {"name": file, "size": 1, "browser_download_url": github + file}
                for file in (f"CoD2-Unbound-{version}-macos-arm64.zip", "SHA256SUMS")
            ]
            body = json.dumps([{"tag_name": f"v{version}", "assets": assets}]).encode()
        elif self.path == "/news.json":
            body = b'{"items":[]}'
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def check(scratch, binary):
    game = Path(scratch) / "Fixture Game.app"
    server = game / "Contents/MacOS/cod2_macos_ded_stock"
    server.parent.mkdir(parents=True)
    shutil.copyfile(__file__, server)
    server.chmod(0o700)
    with ThreadingHTTPServer(("127.0.0.1", 0), Feed) as feed:
        thread = threading.Thread(target=feed.serve_forever)
        thread.start()
        try:
            subprocess.run([binary], check=True, timeout=120, env={
                **os.environ,
                "COD2_TEST_UPDATE_FEED": f"http://127.0.0.1:{feed.server_port}/",
                "COD2_TEST_HOSTING_GAME_BUNDLE": str(game),
            })
        finally:
            feed.shutdown()
            thread.join()


if __name__ == "__main__":
    if sys.argv[1] == "+set":
        dedicated()
    else:
        check(*sys.argv[1:])
