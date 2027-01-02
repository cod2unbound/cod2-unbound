"""Offline checks for the Linux laptop reader."""
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from read_queue import analyse, verify_driver
from run import run, settings


def rows():
    for i in range(1500):
        at = 100000 + 10 * i
        event = i > 0 and not i % 25
        dx = (64 if i % 50 else -64) if event else 0
        yield [at - 4 if event else 0, at - 2 if event else 0,
               at, at + 1, at + 2, at + 3, at + 4, 2 if event else 0,
               int(event), dx, 0, int(event), int(event), int(event), 1, 0]


class QueueTest(unittest.TestCase):
    def test_map_reaches_original_command_parser(self):
        with tempfile.TemporaryDirectory() as folder:
            command = settings(Path(folder), Path('/game'), 29011, 0, False)
            self.assertEqual(command[-2:], ['+devmap', 'mp_toujane'])
            # Original counts the text before the first plus as line one.
            self.assertLessEqual(1 + ' '.join(command).count('+'), 32)

    def test_client_services_stay_on_loopback(self):
        # Stop at the launch boundary. No installed game or Linux session is needed.
        with tempfile.TemporaryDirectory() as folder, patch('run.offline'), \
                patch('run.subprocess.Popen', side_effect=OSError('mock launch')) as launch:
            with self.assertRaisesRegex(OSError, 'mock launch'):
                run(Path(folder) / 'trial', Path('/game'), 'wayland', 0, 0, False, False)
            launch.assert_called_once()
            env = launch.call_args.kwargs['env']
            self.assertEqual(env['COD2X_TEST_SERVICE_URL'], 'http://127.0.0.1:9')
            self.assertEqual(env['COD2X_TEST_UPDATER_ADDRESS'], '127.0.0.1:9')
            self.assertEqual(env['COD2X_TEST_UPDATER_URL'], 'http://127.0.0.1:9/api/updater/check')

    def test_intervals(self):
        r = analyse(list(rows()), 1000, 59, False, 'wayland')
        self.assertEqual(r['watch_to_present_ms'], [7, 7])
        self.assertEqual(r['poll_to_present_ms'], [5, 5])
        self.assertEqual(r['mean_frame_ms'], 10)
        self.assertEqual(r['sdl_age_at_poll_ms'], [2, 2])

    def test_invalid_watch_time_turn_raw_and_draw_count(self):
        for column, value in [(0, 999999), (1, 0), (9, -64), (11, 0), (12, 0), (13, 0), (15, 2)]:
            data = list(rows())
            data[25][column] = value
            with self.subTest(column=column), self.assertRaises(ValueError):
                analyse(data, 1000, 59, False, 'x11')

    def test_missing_movements_and_tail(self):
        for data, sent in [(list(rows()), 63), (list(rows())[:100], 59)]:
            with self.assertRaises(ValueError):
                analyse(data, 1000, sent, False, 'wayland')

    def test_clock_mismatch_does_not_become_latency(self):
        data = list(rows())
        data[25][7] = 90000
        for driver in ['x11', 'wayland']:
            r = analyse(data, 1000, 0, True, driver)
            self.assertIsNone(r['sdl_age_at_poll_ms'])
            self.assertEqual(r['watch_to_present_ms'], [7, 7])

    def test_confirm_actual_swapchain(self):
        text = 'info:  Present mode: VK_PRESENT_MODE_MAILBOX_KHR\n'
        verify_driver(text, 0, 0)
        verify_driver(text + 'info:  d3d9.maxFrameLatency = 1\n', 0, 1)
        for log, sync, limit in [(text, 1, 0), (text, 0, 1), ('', 0, 0),
                                 (text + 'info:  d3d9.maxFrameLatency = 1\n', 0, 0)]:
            with self.assertRaises(ValueError):
                verify_driver(log, sync, limit)


if __name__ == '__main__':
    unittest.main()
