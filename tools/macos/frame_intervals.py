"""Compare the time spent in Present with client intervals on the same uptime clock."""
import csv
import math
import statistics


def match_presents(rows, trace):
    """Clip each call to the measured client intervals, even across a boundary."""
    spans = []
    previous = 0
    for line in trace:
        end, elapsed = map(int, line.split())
        if elapsed < 0 or end - elapsed < previous:
            raise ValueError('invalid or overlapping Present calls')
        previous = end
        spans.append((end - elapsed, end))
    start = int(rows[0]['stamp_ns']) - round(float(rows[0]['interval_ms']) * 1e6)
    index = 0
    ends = []
    for row in rows:
        stop = int(row['stamp_ns'])
        if stop <= start or stop - start != round(float(row['interval_ms']) * 1e6):
            raise ValueError('discontinuous client frame timestamps')
        total = 0
        while index < len(spans) and spans[index][0] < stop:
            begin, end = spans[index]
            if end > start:
                total += min(end, stop) - max(begin, start)
                if end <= stop:
                    ends.append(end)
            if end > stop:
                break
            index += 1
        row['present_ms'] = total / 1e6
        start = stop
    if len(ends) < 2:
        raise ValueError('no pair of Present returns during the client recording')
    return [(b - a) / 1e6 for a, b in zip(ends, ends[1:])]


def record_metal(folder, rows):
    with (folder / 'present.log').open() as stream:
        intervals = match_presents(rows, stream)
    with (folder / 'frames.csv.presented.csv').open('w', newline='') as stream:
        writer = csv.writer(stream)
        writer.writerow(['interval_ms'])
        writer.writerows((value,) for value in intervals)
    with (folder / 'client-and-present.csv').open('w', newline='') as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def long_frames(rows):
    # Report overlapping measurements next to each other. Sleep is part of
    # cap wait, and an event pump can be inside an SDL poll.
    fields = ['interval_ms', 'engine_ms', 'cpu_ms', 'cap_wait_ms', 'wait_overshoot_ms',
              'sleep_overshoot_ms', 'poll_ms', 'pump_ms', 'peep_ms', 'swap_ms', 'present_ms']
    fields = [key for key in fields if key in rows[0]]
    def sample(index):
        return dict(frame=index + 1, **{key: float(rows[index][key]) for key in fields})
    ordered = sorted(range(len(rows)), key=lambda index: float(rows[index]['interval_ms']), reverse=True)
    tail = ordered[:math.ceil(len(rows) / 100)]
    return dict(slowest=[sample(index) for index in ordered[:10]],
                slowest_percent_mean={key: statistics.mean(float(rows[i][key]) for i in tail) for key in fields})
