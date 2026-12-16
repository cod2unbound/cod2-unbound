"""Exercise the local guest site without a game install or network peer."""
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest

from aiohttp import web
from aiohttp.test_utils import TestClient, TestServer

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/web'))
import lan_guest
from pair_site import GAME, HOME


class GuestSite(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        self.args = SimpleNamespace(join_site=root, list_server=[('192.168.1.5', 28993)],
                                    server=None, master=[], host_port=None, bind='127.0.0.1', listen=18745)
        for name in ('index.html', *HOME, 'debug.log'):
            (root / name).write_bytes(name.encode())
        for edition in ('stock', 'cod2x'):
            dest = root / edition
            dest.mkdir()
            for name in GAME:
                (dest / name).write_bytes(edition.encode())
        (root / 'stock/cod2.worker.js').write_bytes(b'worker')

    async def test_paired_site(self):
        guest = lan_guest.prepare(self.args)
        self.assertEqual(self.args.origin, 'http://127.0.0.1:18745')
        launcher = self.args.origin + '/?relay=ws://127.0.0.1:18745/route'
        self.assertIn(launcher + '#home', guest.links)
        self.assertIn(launcher + '#join=192.168.1.5:28993', guest.links)
        app = web.Application()
        app.add_routes(guest.routes)
        async with TestClient(TestServer(app)) as client:
            for path, data, mime in [
                ('/', 'index.html', 'text/html'), ('/home.js', 'home.js', 'text/javascript'),
                ('/stock/cod2.worker.js', 'worker', 'text/javascript'),
                ('/stock/cod2.wasm', 'stock', 'application/wasm'),
                ('/cod2x/cod2.wasm', 'cod2x', 'application/wasm'),
            ]:
                async with client.get(path) as response:
                    self.assertEqual(response.status, 200)
                    self.assertEqual(await response.read(), data.encode())
                    self.assertEqual(response.content_type, mime)
                    self.assertEqual(response.headers['Cross-Origin-Opener-Policy'], 'same-origin')
                    self.assertEqual(response.headers['Cross-Origin-Embedder-Policy'], 'require-corp')
            for path in ('/debug.log', '/stock/', '/cod2x/cod2.worker.js'):
                async with client.get(path) as response:
                    self.assertEqual(response.status, 404)

    def test_require_both_editions(self):
        (self.args.join_site / 'cod2x/cod2.wasm').unlink()
        with self.assertRaisesRegex(ValueError, 'cod2x/cod2.wasm'):
            lan_guest.prepare(self.args)

    def test_one_invited_lan_server_only(self):
        for changes in (dict(bind='0.0.0.0'), dict(host_port=28993), dict(master=[('example.test', 1)]),
                        dict(list_server=[]), dict(list_server=self.args.list_server * 2),
                        dict(list_server=[('192.0.2.1', 28993)])):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                lan_guest.prepare(SimpleNamespace(**(vars(self.args) | changes)))


if __name__ == '__main__':
    unittest.main()
