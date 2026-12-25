"""Lifecycle checks for the macOS Safari acceptance runner."""
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/web"))
import check_safari_workers as guard


class SafariWorkers(unittest.TestCase):
    def setUp(self):
        self.users = self.enterContext(patch.object(guard, "archive_users", return_value=set()))
        self.ps = self.enterContext(patch.object(guard, "snapshot"))
        self.enterContext(patch.object(guard.time, "sleep"))

    def test_only_content_processes_and_launch_times(self):
        rows = """   22 Thu Dec 10 14:02:24 2026 0:01.13 /System/Library/WebKit/com.apple.WebKit.WebContent
   33 Wed Dec 16 11:25:56 2026 0:00.01 /Applications/Safari.app/Contents/MacOS/Safari
   45 Wed Dec 16 11:26:37 2026 0:00.02 /System/Library/WebKit/com.apple.WebKit.Networking
   46 Wed Dec 16 11:26:37 2026 0:00.04 /System/Library/WebKit/com.apple.WebKit.WebContent.CaptivePortal
"""
        self.assertEqual(guard.content_processes(rows),
                         {(22, "Thu Dec 10 14:02:24 2026"): "0:01.13",
                          (46, "Wed Dec 16 11:26:37 2026"): "0:00.04"})

    def test_idle_spare_and_unrelated_session_can_remain(self):
        old = {(1, "before"): "1"}
        spare = {(2, "during"): "0"}
        game = {(3, "during"): "2"}
        self.ps.side_effect = [old, old | game | spare, old | spare, spare]
        self.users.side_effect = [{3}, set(), set()]
        with guard.watch_workers(quiet=0) as check:
            check.sample()
        self.assertEqual(check.owners, set(game))

    def test_reused_pid_on_exception_is_reported_without_signalling_it(self):
        self.ps.side_effect = [{(1, "before"): "1"}, {(1, "after"): "0"}]
        with self.assertRaisesRegex(RuntimeError, "still running") as error:
            with guard.watch_workers(grace=0):
                raise TimeoutError("load")
        self.assertIsInstance(error.exception.__context__, TimeoutError)

    def test_idle_archive_worker_must_exit_even_if_previously_in_pool(self):
        self.ps.return_value = {(2, "before"): "1"}
        self.users.side_effect = [{2}, set()]
        with self.assertRaisesRegex(RuntimeError, "still running"):
            with guard.watch_workers(grace=0) as check:
                check.sample()

    def test_other_busy_process_delays_completion_until_idle(self):
        self.ps.side_effect = [{}, {(2, "game"): "1"}, {(3, "other"): "1"},
                               {(3, "other"): "2"}, {(3, "other"): "2"}]
        self.users.side_effect = [{2}, set(), set(), set()]
        with guard.watch_workers(quiet=0) as check:
            check.sample()
        self.assertEqual(self.ps.call_count, 5)

    def test_original_failure_survives_clean_exit(self):
        self.ps.side_effect = [{}, {(2, "during"): "1"}, {}]
        self.users.side_effect = [{2}, set()]
        with self.assertRaisesRegex(TimeoutError, "load"):
            with guard.watch_workers() as check:
                check.sample()
                raise TimeoutError("load")


if __name__ == "__main__":
    unittest.main()
