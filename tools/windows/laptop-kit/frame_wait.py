"""Check the Windows kit's raw performance-counter intervals, including simulation steps."""
import argparse
from collections import Counter, defaultdict
import csv
import re
from pathlib import Path
import sys

CAPS = (60, 125, 250, 333)
SAMPLES = 1000


def compare(rows, frequency):
    if frequency <= 0 or next(rows, None) != ["cap", "block", "wait", "interval_qpc_ticks"]:
        raise ValueError("Invalid counter frequency or trace header")
    failures = []
    for cap in CAPS:
        target = 1000 // cap
        widths = []
        for block, variant in enumerate("ABBA", 1):
            label = f"{cap} block {block} {variant}"
            times = []
            for _ in range(SAMPLES):
                row = next(rows, [])
                if len(row) != 4 or row[:3] != [str(cap), str(block), variant] or int(row[3]) <= 0:
                    raise ValueError(f"{label}: missing, out-of-order or invalid interval")
                times.append(1000 * int(row[3]) / frequency)
            times.sort()
            low, median, high = (times[(SAMPLES - 1) * p // 100] for p in (5, 50, 95))
            widths.append(high - low)
            print(f"{label}: p05={low:.5f} p50={median:.5f} p95={high:.5f} spread={high-low:.5f} ms")
            if low < target - 0.20 or high > target + 0.20:
                failures.append(f"{label}: outside {target} +/- 0.20 ms")
        # Require both candidate blocks to stay close to the noisier control.
        # An unstable reference already failed the absolute limit above.
        if max(widths[1:3]) > max(widths[0], widths[3]) + 0.10:
            failures.append(f"{cap}: candidate spread grew by more than 0.10 ms")
    if next(rows, None) is not None:
        raise ValueError("Unexpected intervals after the last block")
    return failures


def read_steps(stream, header):
    """Read the earlier ABC and current ACD experiments without mixing the arms."""
    phase = " D=" in header
    order = "ACDDCA" if phase else "ABCCBA"
    match = re.fullmatch(r"A=v0\.6\.3 B=[a-f0-9]{40}\+qpc C=[a-f0-9]{40}\+ticks QPC_Hz=([1-9][0-9]*)", header)
    if phase:
        match = re.fullmatch(r"A=v0\.6\.3 C=[a-f0-9]{40}\+ticks D=[a-f0-9]{40}\+phase QPC_Hz=([1-9][0-9]*)", header)
    if not match:
        raise ValueError("Missing timer revisions or counter frequency")
    print(header)
    frequency = int(match[1])
    blocks = {}
    power = set()
    for load in (0, 1):
        for cap in CAPS:
            for block, variant in enumerate(order, 1):
                line = stream.readline().strip()
                label = f"{load} {cap} {block} {variant}"
                sample = re.fullmatch(rf"CAP {label} thread_pct=([0-9]+\.[0-9]+) "
                                      r"power=(AC|battery|unknown)/(AC|battery|unknown)", line)
                if not sample:
                    raise ValueError(f"Missing thread or power reading for {label}")
                blocks[load, cap, block, variant] = sample[1]
                power.update(sample.groups()[1:])
    rows = csv.reader(stream)
    if next(rows, []) != ["load", "cap", "block", "wait", "interval_qpc_ticks", "step_ms"]:
        raise ValueError("Missing step trace")
    print("Power", sorted(power))
    failures = [] if len(power) == 1 else ["Power changed during the comparison"]
    histograms = defaultdict(Counter)
    intervals = defaultdict(list)
    for (load, cap, block, variant), cpu in blocks.items():
        key = load, cap, variant
        prefix = [str(load), str(cap), str(block), variant]
        times, steps = [], Counter()
        for _ in range(SAMPLES):
            row = next(rows, [])
            if len(row) != 6 or row[:4] != prefix or int(row[4]) <= 0 or int(row[5]) < 0:
                raise ValueError(f"Missing or invalid step in {prefix}")
            times.append(1000 * int(row[4]) / frequency)
            steps[int(row[5])] += 1
        histograms[key].update(steps)
        intervals[key].extend(times)
        times.sort()
        print(f"load={load} {cap} {block} {variant} thread={cpu}% steps={dict(sorted(steps.items()))} "
              f"mean={sum(times)/SAMPLES:.4f} p99={times[-11]:.4f} p99.9={times[-2]:.4f} max={times[-1]:.4f} ms")
    if next(rows, None) is not None:
        raise ValueError("Unexpected intervals after the last block")
    for load in (0, 1):
        for cap in CAPS:
            label = f"load={load} {cap}"
            if phase:
                target = 1000 // cap
                totals = 2 * SAMPLES
                exact, p99 = {}, {}
                for arm in "ACD":
                    steps = histograms[load, cap, arm]
                    exact[arm] = steps[target]
                    p99[arm] = sorted(intervals[load, cap, arm])[totals * 99 // 100 - 1]
                    if min(steps) < target:
                        failures.append(f"{label} {arm}: frame taken before the target tick")
                print(f"{label} exact/{totals}={exact} p99 ms={p99}")
                if (exact["A"] - exact["D"]) * 1000 > 3 * totals:
                    failures.append(f"{label}: D lost more than 3 exact steps per thousand against A")
                if p99["D"] > p99["A"] + 0.10:
                    failures.append(f"{label}: D p99 grew by more than 0.10 ms against A")
                continue
            if histograms[load, cap, "A"] != histograms[load, cap, "C"]:
                failures.append(f"{label}: different engine step histograms for A and C")
            for variant in "AC":
                samples = sorted(intervals[load, cap, variant])
                if samples[99] < 1000 // cap - 0.20 or samples[1899] > 1000 // cap + 0.20:
                    failures.append(f"{label} {variant}: intervals outside the 0.20 ms band")
    return failures


def read_check(stream):
    """Read the single text file from the experimental PowerShell check."""
    if not re.fullmatch(r"Windows build [0-9]+", stream.readline().strip()):
        raise ValueError("Missing Windows build")
    header = stream.readline().strip()
    if " C=" in header:
        return read_steps(stream, header)
    match = re.fullmatch(r"A=v0\.6\.3 B=[a-f0-9]{40}\+qpc QPC_Hz=([1-9][0-9]*)", header)
    if not match:
        raise ValueError("Expected the QPC candidate and counter frequency")
    print(header)
    for cap in CAPS:
        cpu = {"A": [], "B": []}
        for block, variant in enumerate("ABBA", 1):
            line = stream.readline().strip()
            sample = re.fullmatch(rf"CAP {cap} {block} {variant} thread_pct=([0-9]+\.[0-9]+)", line)
            if not sample:
                raise ValueError("Missing or out-of-order thread time")
            cpu[variant].append(float(sample[1]))
        print(f"{cap} thread %: A={cpu['A']} B={cpu['B']}")
    return compare(csv.reader(stream), int(match[1]))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path)
    parser.add_argument("frequency", type=int, nargs="?", help="QPC_Hz for a raw intervals.csv")
    args = parser.parse_args()
    with args.trace.open(encoding="ascii", newline="") as stream:
        try:
            errors = read_check(stream) if args.frequency is None else compare(csv.reader(stream), args.frequency)
        except (ValueError, csv.Error) as error:
            print(f"Invalid frame wait trace: {error}")
            sys.exit(1)
    for error in errors:
        print(f"FAIL {error}")
    if errors:
        sys.exit(1)
    print("PASS Windows frame wait at 60, 125, 250 and 333")
