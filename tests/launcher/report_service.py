#!/usr/bin/env python3
"""A stand-in for the report service on 127.0.0.1. The first part of a path says how it answers; nothing leaves the computer.

report_service.py <file for the address> <file for what was asked>
"""
import http.server
import json
import sys

asked = []
opened = {}


class Service(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def answer(self, status, body, headers=()):
        data = body if isinstance(body, bytes) else json.dumps(body).encode()
        self.send_response(status)
        for name, value in headers:
            self.send_header(name, value)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def note(self, body=None):
        asked.append({"method": self.command, "path": self.path, "headers": {name.lower(): value for name, value in self.headers.items()}, "body": body})
        with open(sys.argv[2], "w", encoding="utf-8") as file:
            json.dump(asked, file)

    def do_GET(self):
        self.note()
        how = self.path.strip("/").split("/")[0].split("?")[0]
        opened[how] = opened.get(how, 0) + 1
        if how == "search":
            self.answer(200, {"items": [{"number": number, "title": f"Loading stops {number}", "html_url": "https://other.example/"} for number in (5, 6, 7, 8)]})
        elif how == "closed":
            self.answer(503, {"error": "off"})
        elif how == "moved":
            self.answer(302, b"", [("Location", "/sent")])
        else:
            self.answer(200, {"open": True, "ticket": f"t.{opened[how]}"}, [("Set-Cookie", "seen=1")])

    def do_POST(self):
        how = self.path.strip("/")
        self.note(json.loads(self.rfile.read(int(self.headers["Content-Length"]))))
        answers = {
            "sent": (201, {"number": 1234, "url": "https://other.example/"}), "hour": (429, {"error": "limit", "scope": "hour"}),
            "network": (429, {"error": "limit", "scope": "network"}), "day": (429, {"error": "limit", "scope": "day"}),
            "switched": (503, {"error": "off"}), "busy": (503, {"error": "unavailable"}), "broken": (502, b"<html>"),
            "invalid": (400, {"error": "invalid"}), "forbidden": (403, {"error": "forbidden"}), "odd": (201, {"number": "x"}),
            "late": (400, {"error": "ticket"}) if opened[how] < 2 else (201, {"number": 7}), "never": (400, {"error": "ticket"}),
        }
        self.answer(*answers[how])


with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Service) as server:
    with open(sys.argv[1], "w", encoding="utf-8") as file:
        file.write(f"http://127.0.0.1:{server.server_port}")
    server.serve_forever()
