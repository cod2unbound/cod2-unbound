#!/usr/bin/env python3
"""Check a Linux client's windowed to desktop fullscreen round trip.

Run on a private xvfb-run display or headless Weston with loopback-only networking.
Use a clean read-only data directory. Screenshots and logs stay in the private output.
"""

import argparse
import os
from pathlib import Path
import re
import signal
import socket
import subprocess
import sys
import time

from client import launch
from tools.game_data import require_archives


def check_x11(pid, width, height):
    # Limit the search to the client we just started. A video restart can replace
    # the window, so do not reuse an XID across transitions.
    result = subprocess.run(
        ['xdotool', 'search', '--all', '--onlyvisible', '--pid', str(pid), '--name', '.*',
         'getwindowgeometry', '--shell', '%@'],
        capture_output=True, text=True, timeout=5)
    sizes = re.findall(r'^WIDTH=(\d+)\nHEIGHT=(\d+)$', result.stdout, re.MULTILINE)
    if result.returncode or (str(width), str(height)) not in sizes:
        raise RuntimeError(f'expected visible X11 window {width}x{height} for child {pid}, got {sizes} ({result.stderr.strip()})')
    print(f'PASS: X11 reports a visible {width}x{height} client window', flush=True)


def last_state(log, offset):
    with log.open('rb') as stream:
        stream.seek(offset)
        states = re.findall(rb'Linux window: driver=[^\r\n]+(?=[\r\n])', stream.read())
    return states[-1].decode(errors='replace') if states else None


def check_frame(client, offset, driver, scale, desktop, label, fullscreen):
    mode = 'borderless' if fullscreen else 'windowed'
    width, height = desktop if fullscreen else (640 // scale, 480 // scale)
    expected = (f'Linux window: driver={driver} mode={mode} logical={width}x{height} '
                f'pixels={width * scale}x{height * scale} render=640x480')
    # A compositor may configure the surface asynchronously. The final state
    # must also hold after a real readback, not just during a resize.
    deadline = time.monotonic() + 90
    while True:
        actual = last_state(client.log, offset)
        if client.process.poll() is not None:
            raise RuntimeError(f'client exited during {label} with {client.process.returncode}')
        if actual == expected:
            break
        if time.monotonic() >= deadline:
            raise TimeoutError(f'{label} expected {expected}, got {actual}')
        time.sleep(0.25)
    time.sleep(2)
    client.picture(label)
    actual = last_state(client.log, offset)
    if actual != expected:
        raise RuntimeError(f'{label} changed during readback from {expected} to {actual}')
    if driver == 'x11':
        check_x11(client.process.pid, width * scale, height * scale)
    print(f'PASS: {label} {actual}', flush=True)


def exercise(binary, out, data, port, driver, scale, desktop):
    os.environ.update(SDL_VIDEO_DRIVER=driver, SDL_VIDEODRIVER=driver)
    if driver == 'wayland':
        os.environ.pop('DISPLAY', None)
    with launch(binary, out / 'client', data, port, 'windowtest') as client:
        check_frame(client, 0, driver, scale, desktop, 'initial', False)
        # r_fullscreen is latched. vid_restart is permitted in the menu but
        # not while running a listen server. Keep one process for both changes.
        for value, label in ((1, 'fullscreen'), (0, 'restored')):
            offset = client.log.stat().st_size
            client.send(f'set r_borderless 1; set r_fullscreen {value}; vid_restart')
            check_frame(client, offset, driver, scale, desktop, label, bool(value))
        client.quit()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('--data', type=Path, required=True, help='game folder containing main/')
    parser.add_argument('--output', type=Path, required=True, help='new private directory')
    parser.add_argument('--port', type=int, default=29709)
    parser.add_argument('--driver', choices=('x11', 'wayland'), required=True)
    parser.add_argument('--desktop', default='1280x720', help='logical desktop width x height')
    parser.add_argument('--scale', type=int, choices=(1, 2), default=1, help='pixels per logical unit')
    args = parser.parse_args()
    binary, data, out = args.binary.resolve(), args.data.resolve(), args.output.resolve()
    if not binary.is_file() or not os.access(binary, os.X_OK):
        parser.error(f'not an executable file: {binary}')
    if any(ch in str(path) for path in (data, out) for ch in '"+;\n\r'):
        parser.error('game paths cannot contain quotes, plus signs, semicolons or newlines')
    if out.exists() or args.output.is_symlink() or data in out.parents:
        parser.error('output must be a new directory outside the data folder')
    if not 1024 < args.port < 65536:
        parser.error('port must be between 1025 and 65535')
    if not re.fullmatch(r'[1-9]\d{0,4}x[1-9]\d{0,4}', args.desktop):
        parser.error('expected --desktop WIDTHxHEIGHT')
    desktop = tuple(map(int, args.desktop.split('x')))
    if desktop[0] * args.scale <= 640 or desktop[1] * args.scale <= 480:
        parser.error('use a desktop larger than the 640x480 game window')
    if args.driver == 'x11' and not os.environ.get('DISPLAY'):
        parser.error('run under xvfb-run with a private X11 display')
    if args.driver == 'wayland' and not os.environ.get('WAYLAND_DISPLAY'):
        parser.error('set WAYLAND_DISPLAY for a private compositor')
    require_archives(data / 'main', 'iw_00.iwd')
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        try:
            probe.bind(('127.0.0.1', args.port))
        except OSError as error:
            parser.error(f'cannot bind 127.0.0.1:{args.port}: {error}')
    os.umask(0o077)
    out.mkdir(mode=0o700, parents=True)
    print(f'Private logs and screenshots in {out}', flush=True)
    try:
        exercise(binary, out, data, args.port, args.driver, args.scale, desktop)
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        raise SystemExit(f'FAIL: {error}, see private logs in {out}') from None


if __name__ == '__main__':
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(128 + signal.SIGTERM))
    main()
