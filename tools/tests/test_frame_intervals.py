"""Synthetic client boundaries and Present calls, in monotonic nanoseconds."""
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from tools.macos.bench_state import snapshot
from tools.macos.frame_intervals import long_frames, match_presents


def frames():
    return [dict(stamp_ns=str(t * 1000000), interval_ms=str(ms), cpu_ms='1.5', cap_wait_ms='0.5')
            for t, ms in [(10, 3), (14, 4), (17, 3)]]


class FrameIntervals(unittest.TestCase):
    def test_partial_and_multiple_presents(self):
        rows = frames()
        result = match_presents(rows, ['5000000 1000', '6000000 1000', '8000000 2000000',
                                         '11000000 2000000', '14000000 500000', '18000000 2000000'])
        self.assertEqual(result, [3, 3])
        self.assertEqual([row['present_ms'] for row in rows], [2, 1.5, 1])
        slow = long_frames(rows)
        self.assertEqual(slow['slowest'][0]['frame'], 2)
        self.assertEqual(slow['slowest_percent_mean']['present_ms'], 1.5)

    def test_no_present_in_one_client_interval(self):
        rows = frames()
        self.assertEqual(match_presents(rows, ['7500000 100', '15000000 500']), [7.5])
        self.assertEqual(rows[1]['present_ms'], 0)

    def test_unrelated_or_incomplete_traces_fail(self):
        for trace in [[], ['1 1', '2 1'], ['7500000 1000', '7500050 100'], ['9000000 -1']]:
            with self.assertRaises(ValueError):
                match_presents(frames(), trace)
        rows = frames()
        rows[1]['stamp_ns'] = '14000001'
        with self.assertRaisesRegex(ValueError, 'discontinuous'):
            match_presents(rows, ['8000000 100', '12000000 500'])


class MachineState(unittest.TestCase):
    def test_denied_or_slow_observers_leave_unknown_state(self):
        for error in (PermissionError(), subprocess.TimeoutExpired('ioreg', 15)):
            with self.subTest(error=error), tempfile.TemporaryDirectory() as folder:
                with patch('tools.macos.bench_state.subprocess.run', side_effect=error):
                    self.assertIsNone(snapshot(Path(folder), 'before')['screen_locked'])
                for field in ('session', 'processes', 'display'):
                    report = Path(folder) / f'before-{field}.txt'
                    self.assertIn('unavailable', report.read_text())
