"""Synthetic console receipts test the probe, independently of any client."""
from pathlib import Path
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tests/cod2x'))
import movie_packs as probe  # noqa: E402


def receipt(*absent):
    return [("couldn't exec " if stage in absent else "execing ") + f'movieprobe_{stage}.cfg'
            for stage in probe.STAGES]


class MoviePacks(unittest.TestCase):
    def test_only_the_archive_provides_markers(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / 'probe'
            probe.prepare(root, 'first', 'second')
            with zipfile.ZipFile(root / 'movie/movieprobe.iwd') as archive:
                self.assertIsNone(archive.testzip())
                self.assertEqual(archive.namelist(), [f'movieprobe_{s}.cfg' for s in probe.STAGES])
            self.assertFalse(list((root / 'main').glob('movieprobe*')))
            self.assertTrue((root / 'main/probe_next.cfg').read_text().startswith('exec movieprobe_next.cfg\n'))
            self.assertIn('demo second\n', (root / 'main/probe_next.cfg').read_text())
            self.assertIn('wait 45\n', (root / 'main/probe_next2.cfg').read_text())
            with self.assertRaises(FileExistsError):
                probe.prepare(root, 'first', 'second')
            with self.assertRaises(ValueError):
                probe.prepare(root, 'first;quit', 'second')

    def test_end_is_measured_independently_of_disconnect(self):
        clean = ('before', 'clean', 'disconnected')
        kept = probe.observations(receipt(*clean))
        for stage in ('next', 'next2', 'menu'):
            removed = probe.observations(receipt(*clean, stage))
            self.assertNotEqual(kept, removed)
            self.assertFalse(removed[stage])

    def test_reject_incomplete_or_unmounted_runs(self):
        rows = receipt('before', 'clean', 'disconnected')
        for bad in (rows[:-1], rows[::-1], rows * 2, receipt(*probe.STAGES),
                    receipt('before', 'clean'), receipt('clean', 'disconnected')):
            with self.assertRaises(ValueError):
                probe.observations(bad)
