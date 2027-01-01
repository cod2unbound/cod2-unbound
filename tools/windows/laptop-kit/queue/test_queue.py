import importlib.util
import unittest
from pathlib import Path

p = Path(__file__).with_name('read_queue.py')
spec = importlib.util.spec_from_file_location('read_queue', p)
reader = importlib.util.module_from_spec(spec)
spec.loader.exec_module(reader)


def trace():
    rows = []
    tick = 0
    for block in range(4):
        for frame in range(1000):
            tick += 10000
            motion = frame % 20 == 5
            rows.append([block, tick - 3000 if motion else 0, tick, tick + 10, tick + 400,
                         tick + 1000, tick + 2000, 1, 0 if block in (1, 2) else 1,
                         1, int(motion), int(motion), 1920, 1080, 1])
    return rows


class QueueTest(unittest.TestCase):
    def test_paired(self):
        result = reader.analyse(trace(), 1000000)
        self.assertEqual(result['A']['mean_ms'], 10)
        self.assertEqual(result['B']['input_to_present_ms'], [4, 4])
        self.assertEqual(result['B']['input_to_return_ms'], [5, 5])
        self.assertEqual(result['A']['unfinished_at_present'], {1: 2000})
        self.assertEqual(result['B']['unfinished_at_present'], {0: 2000})

    def test_reject_ambiguous_evidence(self):
        for field, value in [(0, 2), (1, 500000), (3, 10), (6, 9), (8, -1), (10, 0), (11, 0), (12, 800), (14, 0)]:
            with self.subTest(field=field):
                rows = trace()
                rows[5][field] = value
                with self.assertRaises(ValueError):
                    reader.analyse(rows, 1000000)

    def test_requires_full_pair(self):
        with self.assertRaises(ValueError):
            reader.analyse(trace()[:-1000], 1000000)

    def test_rejects_missing_block_samples(self):
        with self.assertRaises(ValueError):
            reader.analyse(trace()[:3005], 1000000)


if __name__ == '__main__':
    unittest.main()
