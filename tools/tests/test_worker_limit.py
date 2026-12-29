import os
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from worker_limit import workers


class WorkerLimit(unittest.TestCase):
    def test_limit_is_a_ceiling(self):
        with patch.dict(os.environ, {}, clear=True):
            self.assertEqual(workers(4), 4)
            os.environ['COD2_TEST_JOBS'] = '2'
            self.assertEqual(workers(4), 2)
            self.assertEqual(workers(1), 1)
            os.environ['COD2_TEST_JOBS'] = '1'
            self.assertEqual(workers(12), 1)

    def test_bad_limit_cannot_silently_disable_work(self):
        for bad in ('', '0', '-1', 'many'):
            with self.subTest(bad=bad), patch.dict(os.environ, COD2_TEST_JOBS=bad):
                with self.assertRaisesRegex(ValueError, 'COD2_TEST_JOBS'):
                    workers(4)
        with self.assertRaises(ValueError):
            workers(0)
