"""Check the launcher's packaging contract using disposable stand-in binaries."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools' / 'web'))
import pair_site


class PairedSite(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        base = Path(tmp.name)
        self.stock, self.cod2x, self.output = (base / name for name in ('original', 'extended', 'paired'))
        page = (Path(__file__).resolve().parents[2] / 'src/web/launcher/index.html').read_text()
        for src, label in ((self.stock, 'Original 1.3'), (self.cod2x, 'CoD2x')):
            src.mkdir()
            (src / 'index.html').write_text(page.replace('@WEB_EDITION@', label))
            for file in pair_site.HOME + pair_site.GAME:
                (src / file).write_text(file if file != 'cod2.wasm' else label)
            (src / 'game-data').mkdir()
            (src / 'game-data' / 'manifest.json').write_text('private fixture')
            (src / 'debug.log').write_text('private fixture')

    def pair(self):
        pair_site.pair(self.stock, self.cod2x, self.output)

    def test_isolated_targets(self):
        (self.cod2x / 'cod2.worker.js').write_text('worker')
        self.pair()
        self.assertIn('data-layout="paired"', (self.output / 'index.html').read_text())
        self.assertFalse((self.output / 'cod2.wasm').exists())
        self.assertFalse(list(self.output.rglob('debug.log')))
        self.assertFalse(list(self.output.rglob('game-data')))
        self.assertEqual((self.output / 'stock/cod2.wasm').read_text(), 'Original 1.3')
        self.assertEqual((self.output / 'cod2x/cod2.wasm').read_text(), 'CoD2x')
        self.assertTrue((self.output / 'cod2x/cod2.worker.js').exists())
        with self.assertRaises(FileExistsError):
            self.pair()

    def test_wrong_edition_or_mixed_sources(self):
        with self.assertRaises(ValueError):
            pair_site.pair(self.cod2x, self.stock, self.output)
        (self.stock / 'cod2.wasm').write_text('CoD2x')
        with self.assertRaises(ValueError):
            self.pair()
        (self.stock / 'cod2.wasm').write_text('Original 1.3')
        (self.cod2x / 'home.js').write_text('different')
        with self.assertRaises(ValueError):
            self.pair()
        self.assertFalse(self.output.exists())

    def test_missing_game(self):
        (self.stock / 'cod2.js').unlink()
        with self.assertRaises(ValueError):
            self.pair()
        self.assertFalse(self.output.exists())


if __name__ == '__main__':
    unittest.main()
