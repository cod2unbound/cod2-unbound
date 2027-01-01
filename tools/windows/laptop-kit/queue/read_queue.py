"""Read the four private D3D9 runs. Durations are in ms, never scanout estimates."""
import argparse
from collections import Counter
import csv
import json
import math
from pathlib import Path
import statistics


def check(ok, message):
    if not ok:
        raise ValueError(message)


def percentiles(values):
    ordered = sorted(values)
    return [round(ordered[math.ceil(len(ordered) * p / 100) - 1], 4) for p in (50, 95)]


def analyse(rows, frequency):
    check(frequency > 0, 'missing QPC frequency')
    blocks = [[] for _ in range(4)]
    last = -1
    end = 0
    for r in rows:
        block, due, sample, cmd, view, begin, returned, before, depth, issued, changed, turned, w, h, focus = r
        check(block in (last, last + 1) and 0 <= block < 4, 'wrong block order')
        check(end < sample <= cmd <= view <= begin <= returned, 'out of order or overlapping frames')
        check(0 <= due <= sample, 'invalid event')
        check(0 <= depth <= before < 16 and issued == 1, 'invalid query count')
        check(block in (0, 3) or depth == 0, 'unfinished draw after drain')
        check((w, h) == (1920, 1080) and focus == 1, 'wrong backbuffer or lost focus')
        check(changed == turned == int(bool(due)), 'motion did not turn the camera in its frame')
        blocks[block].append(r)
        last, end = block, returned
    factor = 1000 / frequency
    for frames in blocks:
        check(len(frames) >= 100 and (frames[-1][6] - frames[0][6]) * factor >= 8500,
              'short or missing block')
        check(sum(bool(r[1]) for r in frames) >= 15, 'too few motions')
        for prev, curr in zip(frames, frames[1:]):
            check(not curr[1] or curr[1] > prev[2], 'motion predates previous sample')
    result = {}
    for name, pair in [('A', (0, 3)), ('B', (1, 2))]:
        frames = [r for i in pair for r in blocks[i]]
        motions = [r for r in frames if r[1]]
        periods = [(b[6] - a[6]) * factor for i in pair for a, b in zip(blocks[i], blocks[i][1:])]
        def elapsed(column, start=1):
            return percentiles([(r[column] - r[start]) * factor for r in motions])
        result[name] = dict(frames=len(frames), motions=len(motions),
                            mean_ms=round(statistics.mean(periods), 4), frame_ms=percentiles(periods),
                            input_to_sample_ms=elapsed(2), input_to_present_ms=elapsed(5),
                            input_to_return_ms=elapsed(6), sample_to_present_ms=elapsed(5, 2),
                            unfinished_before_input=dict(Counter(r[7] for r in frames)),
                            unfinished_at_present=dict(Counter(r[8] for r in frames)))
    return result


def read(folder, mode, cap):
    with (folder / f'{mode}-{cap}' / 'queue.csv').open(encoding='ascii', newline='') as stream:
        data = csv.reader(stream)
        status, frequency, count, actual_cap, full, sync = next(data)
        check(status == 'OK' and int(actual_cap) == cap and int(full) == int(mode == 'full')
              and int(sync) == 3, 'wrong run parameters or failed probe')
        rows = [list(map(int, row)) for row in data]
        check(int(count) == len(rows), 'incomplete trace')
        return analyse(rows, int(frequency))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    folder = parser.parse_args().folder
    for mode in ('window', 'full'):
        for cap in (250, 40):
            print(mode, cap, json.dumps(read(folder, mode, cap)))
