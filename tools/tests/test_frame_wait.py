"""Regression cases for the laptop kit's independent frame-wait gate."""
import contextlib
import io
import csv
from pathlib import Path
import runpy
import unittest

kit = Path(__file__).resolve().parents[1] / "windows/laptop-kit"
compare = runpy.run_path(str(kit / "frame_wait.py"))["compare"]


def trace(old=50, candidate=50, shift=0):
    yield ["cap", "block", "wait", "interval_qpc_ticks"]
    for cap in (60, 125, 250, 333):
        for block, variant in enumerate("ABBA", 1):
            for i in range(1000):
                ticks = (1000 // cap) * 10000
                if cap == 125:
                    jitter = candidate if block == 2 else old
                    ticks += shift + (-jitter if i < 100 else jitter if i >= 900 else 0)
                yield [str(cap), str(block), variant, str(ticks)]


class FrameWaitTests(unittest.TestCase):
    def check_trace(self, rows):
        with contextlib.redirect_stdout(io.StringIO()):
            return compare(rows, 10_000_000)

    def test_single_file_identifies_candidate_and_checks_all_blocks(self):
        check = runpy.run_path(str(kit / "frame_wait.py"))["read_check"]
        stream = io.StringIO()
        print("Windows build 19045", file=stream)
        print(f"A=v0.6.3 B={'a' * 40}+qpc QPC_Hz=10000000", file=stream)
        for cap in (60, 125, 250, 333):
            for block, variant in enumerate("ABBA", 1):
                print(f"CAP {cap} {block} {variant} thread_pct=20.000", file=stream)
        csv.writer(stream).writerows(trace())
        text = stream.getvalue()
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(check(io.StringIO(text)), [])
            for invalid in [text.replace("+qpc", ""), text.replace("125 2 B", "125 2 A"), text[:-28]]:
                with self.assertRaises(ValueError):
                    check(io.StringIO(invalid))

    def test_even(self):
        self.assertEqual(self.check_trace(trace()), [])

    def test_same_median_but_wide_tails(self):
        for ticks in (6000, 9000):
            errors = self.check_trace(trace(candidate=ticks))
            self.assertIn("125 block 2 B: outside 8 +/- 0.20 ms", errors)
            self.assertEqual(len(errors), 2)

    def test_growth_within_absolute_limit(self):
        errors = self.check_trace(trace(candidate=1000))
        self.assertEqual(errors, ["125: candidate spread grew by more than 0.10 ms"])

    def test_noisy_reference_or_wrong_budget_cannot_pass(self):
        self.assertTrue(self.check_trace(trace(old=8000, candidate=8000)))
        self.assertTrue(self.check_trace(trace(shift=10000)))

    def test_reject_incomplete_reordered_or_extra_rows(self):
        rows = list(trace())
        for bad in (rows[:-1], rows + rows[-1:], rows[:1] + rows[1001:], rows[1:]):
            with self.assertRaises(ValueError):
                self.check_trace(iter(bad))

    def test_timing_steps_require_both_loads_and_report_drift(self):
        check = runpy.run_path(str(kit / "frame_wait.py"))["read_check"]
        stream = io.StringIO()
        print("Windows build 19045", file=stream)
        print(f"A=v0.6.3 B={'a' * 40}+qpc C={'b' * 40}+ticks QPC_Hz=10000000", file=stream)
        rows = []
        for load in (0, 1):
            for cap in (60, 125, 250, 333):
                for block, variant in enumerate("ABCCBA", 1):
                    print(f"CAP {load} {cap} {block} {variant} thread_pct=20.000 power=AC/AC", file=stream)
                    step = 1000 // cap
                    rows.extend([[load, cap, block, variant, step * 10000, step]] * 1000)
        print("load,cap,block,wait,interval_qpc_ticks,step_ms", file=stream)
        csv.writer(stream).writerows(rows)
        text = stream.getvalue()
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(check(io.StringIO(text)), [])
            for invalid in [text.replace("+ticks", ""), text.replace("1 125 3 C", "1 125 3 B"),
                            text[:-28], text + "extra", text.replace("0,250,1,A,40000,4", "0,250,1,A,0,4", 1)]:
                with self.assertRaises(ValueError):
                    check(io.StringIO(invalid))
            for step in (2, 4):
                bad = text.replace("1,333,4,C,30000,3", f"1,333,4,C,30000,{step}", 1)
                self.assertTrue(check(io.StringIO(bad)))
            self.assertTrue(check(io.StringIO(text.replace("power=AC/AC", "power=AC/battery", 1))))

    def test_phase_trial_allows_three_more_late_steps_per_thousand(self):
        check = runpy.run_path(str(kit / "frame_wait.py"))["read_check"]
        stream = io.StringIO()
        print("Windows build 19045", file=stream)
        print(f"A=v0.6.3 C={'c' * 40}+ticks D={'d' * 40}+phase QPC_Hz=10000000", file=stream)
        rows = []
        for load in (0, 1):
            for cap in (60, 125, 250, 333):
                for block, variant in enumerate("ACDDCA", 1):
                    print(f"CAP {load} {cap} {block} {variant} thread_pct=10.000 power=battery/battery", file=stream)
                    step = 1000 // cap
                    rows.extend([[load, cap, block, variant, step * 10000, step]] * 1000)
        print("load,cap,block,wait,interval_qpc_ticks,step_ms", file=stream)
        csv.writer(stream).writerows(rows)
        text = stream.getvalue()
        row = "1,333,4,D,30000,3"
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(check(io.StringIO(text.replace(row, "1,333,4,D,40000,4", 6))), [])
            self.assertTrue(check(io.StringIO(text.replace(row, "1,333,4,D,40000,4", 7))))
            self.assertTrue(check(io.StringIO(text.replace(row, "1,333,4,D,30000,2", 1))))
            self.assertTrue(check(io.StringIO(text.replace(row, "1,333,4,D,35000,3", 21))))
