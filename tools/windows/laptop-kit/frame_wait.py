"""Check the Windows kit's raw performance-counter intervals, in ABBA order."""
import argparse
import csv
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


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path)
    parser.add_argument("frequency", type=int, help="QPC_Hz from this run")
    args = parser.parse_args()
    with args.trace.open(encoding="ascii", newline="") as stream:
        try:
            errors = compare(csv.reader(stream), args.frequency)
        except (ValueError, csv.Error) as error:
            print(f"Invalid frame wait trace: {error}")
            sys.exit(1)
    for error in errors:
        print(f"FAIL {error}")
    if errors:
        sys.exit(1)
    print("PASS Windows frame wait at 60, 125, 250 and 333")
