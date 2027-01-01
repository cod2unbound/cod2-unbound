"""Check the launcher's packaging contract using disposable stand-in binaries."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools' / 'web'))
import pair_site
from check_release_input import check_reporting, game_rows


class PairedSite(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        base = Path(tmp.name)
        self.stock, self.cod2x, self.output = (base / name for name in ('original', 'extended', 'paired'))
        # The launcher's built page, as CMake configures it into each build.
        page = (Path(__file__).resolve().parents[2] / 'src/web/launcher/dist/index.html').read_text()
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
        for edition in ('stock', 'cod2x'):
            for name in ('game_start.js', 'game_page.js', 'mark.svg', 'wordmark.svg', 'wordmark-ink.svg'):
                self.assertEqual((self.output / edition / name).read_text(), name)
        page = (self.output / 'index.html').read_text()
        self.assertIn('data-layout="paired"', page)
        self.assertIn('data-edition=""', page)
        self.assertTrue((self.output / 'player_key.js').exists() and (self.output / 'stock/player_key.js').exists())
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

    def reject_report(self, src, file, route):
        data = b'\x00https://master.cod2x.me/api/telemetry/cod2x-' + route.encode()
        (src / file).write_bytes(data)
        if file in pair_site.HOME:
            (self.cod2x / file).write_bytes(data)
        with self.assertRaisesRegex(ValueError, 'native report'):
            self.pair()
        self.assertFalse(self.output.exists())

    def test_a_file_of_the_recording_reader_is_not_the_game(self):
        rows = [{'file': 'msg_mp.c', 'command': f'emcc -o CMakeFiles/{target}.dir/src/msg_mp.c.o -c msg_mp.c'}
                for target in ('demofacts', 'cod2')]
        rows += [{'file': 'q.c', 'output': f'CMakeFiles/{target}.dir/q.c.o'} for target in ('cod2', 'demofacts')]
        self.assertEqual(game_rows(rows), rows[1:3])

    def test_report_in_original_binary(self):
        self.reject_report(self.stock, 'cod2.wasm', 'errors')

    def test_report_in_optional_worker(self):
        self.reject_report(self.cod2x, 'cod2.worker.js', 'exceptions')

    def test_report_in_game_page(self):
        self.reject_report(self.cod2x, 'cod2.html', 'errors')

    def test_report_in_shared_launcher(self):
        self.reject_report(self.stock, 'home.js', 'exceptions')

    def test_native_uploader_excluded_before_link(self):
        db = [{'file': '/build/src/web/cod2x_script_http.c'}]
        check_reporting(self.cod2x, db, 'cod2x')
        db.append({'file': '/build/src/PC/qcommon/cod2x_report.c'})
        with self.assertRaisesRegex(ValueError, 'native report uploader'):
            check_reporting(self.cod2x, db, 'cod2x')


if __name__ == '__main__':
    unittest.main()
