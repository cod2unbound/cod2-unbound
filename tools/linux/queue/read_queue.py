"""Validate the Linux input and presentation trace, with all times in ms."""
import argparse
from collections import Counter
import csv
import json
import math
from pathlib import Path
import re
import statistics


def check(ok, reason):
    if not ok:
        raise ValueError(reason)


def p50_p95(values):
    data = sorted(values)
    return [round(data[math.ceil(len(data) * q / 100) - 1], 4) for q in (50, 95)]


def verify_driver(log, sync, limit):
    modes = re.findall(r'Present mode:\s*(?:VK_PRESENT_MODE_)?(\w+)', log, re.I)
    expected = 'FIFO' if sync else 'MAILBOX'
    check(modes and modes[-1].upper().removesuffix('_KHR') == expected,
          f'expected {expected}, reported {modes}')
    settings = re.findall(r'd3d9\.maxFrameLatency\s*=\s*(\S+)', log)
    check((settings and set(settings) == {'1'}) if limit else not settings,
          'DXVK did not confirm the requested frame latency')


def analyse(rows, frequency, sent, physical, driver):
    check(frequency > 0 and len(rows) >= 150, 'missing clock or too few frames')
    factor = 1000 / frequency
    last = 0
    motions = []
    for r in rows:
        watch, poll, cmd, built, view, begin, end, age, events, dx, dy, raw, changed, turned, before, depth = r
        check(last < cmd <= built <= view <= begin <= end, 'unpaired command, view or Present')
        check(0 <= depth <= before < 16, 'invalid outstanding draw count')
        if events:
            check(events > 0 and 0 < watch <= poll <= cmd and raw == 1, 'invalid motion or capture')
            if not physical:
                expected = 64 if len(motions) % 2 == 0 else -64
                check((events, dx, dy, changed, turned) == (1, expected, 0, 1, 1), 'unconfirmed turn')
            motions.append(r)
        else:
            check(not any((watch, poll, age, dx, dy, raw, changed, turned)), 'unexpected motion')
        last = end
    check((last - rows[0][2]) * factor >= 14500, 'short run')
    check(len(motions) >= 15, 'too few motions')
    # A final push may have been queued after the last poll.
    check(sent == 0 if physical else 45 <= len(motions) <= sent <= len(motions) + 1,
          'missing or duplicated movement')
    def elapsed(start, end):
        return p50_p95((r[end] - r[start]) * factor for r in motions)
    periods = [(b[6] - a[6]) * factor for a, b in zip(rows, rows[1:])]
    # XI2 server time is not necessarily on the SDL clock. Neither that time
    # nor a stale or future timestamp can serve as an input latency estimate.
    valid = (not physical or driver == 'wayland') and all(
        (r[1] - r[0]) * factor - 1 <= r[7] <= 1000 for r in motions)
    return dict(frames=len(rows), events=sum(r[8] for r in motions), motion_frames=len(motions),
                mean_frame_ms=round(statistics.mean(periods), 4), frame_ms=p50_p95(periods),
                sdl_age_at_poll_ms=p50_p95(r[7] for r in motions) if valid else None,
                watch_to_poll_ms=elapsed(0, 1), watch_to_present_ms=elapsed(0, 5),
                poll_to_present_ms=elapsed(1, 5), watch_to_return_ms=elapsed(0, 6),
                present_ms=p50_p95((r[6] - r[5]) * factor for r in rows),
                outstanding_at_input=dict(Counter(r[14] for r in rows)),
                outstanding_at_present=dict(Counter(r[15] for r in rows)))


def read(folder, driver, sync, limit, physical, smoke=False):
    with (folder / 'queue.csv').open(encoding='ascii', newline='') as stream:
        data = csv.reader(stream)
        status, backend, *numbers = next(data)
        check(status == 'OK' and backend == driver, f'{status}, driver {backend}')
        hz, n, width, height, cap, swap, gpu, scaled, integer, manual, sent = map(int, numbers)
        rows = [list(map(int, row)) for row in data]
    check(n == len(rows) and hz > 0 and (cap, swap, gpu) == (250, sync, 3), 'wrong frame settings')
    check((scaled, integer, manual) == (0, 1, physical), 'wrong SDL input settings')
    check((width, height) == ((640, 480) if smoke else (1920, 1080)), 'wrong size')
    if smoke:
        motions = [r for r in rows if r[8]]
        check(5 <= len(motions) <= sent <= len(motions) + 1 and
              all(r[11:14] == [1, 1, 1] for r in motions), 'unconfirmed smoke test turns')
        return dict(smoke=True, frames=n)
    verify_driver((folder / 'driver.txt').read_text(), sync, limit)
    return analyse(rows, hz, sent, physical, driver)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--physical', action='store_true')
    args = parser.parse_args()
    driver = args.folder.name.split('-')[1]
    cases = sorted(args.folder.glob('[0-9][0-9]-*'))
    check(len(cases) == (1 if args.physical else 8), 'incomplete comparison')
    for case in cases:
        _, mode, limit = case.name.split('-')
        print(case.name, json.dumps(read(case, driver, int(mode == 'fifo'), int(limit == 'one'), args.physical)))
