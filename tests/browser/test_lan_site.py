"""Exercise the local LAN site without a game install or network peer."""
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest

from aiohttp import web
from aiohttp.test_utils import TestClient, TestServer

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/web'))
import lan_site
from pair_site import GAME, HOME


class LanSite(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        self.args = SimpleNamespace(join_site=root, host_site=None, invite=[], local_cod2x_identity=None, download_base=None,
                                    list_server=[('192.168.1.5', 28993)],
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
        guest = lan_site.prepare(self.args)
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
                    self.assertIn("script-src 'self' blob: 'wasm-unsafe-eval';", response.headers['Content-Security-Policy'])
            for path in ('/debug.log', '/stock/', '/cod2x/cod2.worker.js'):
                async with client.get(path) as response:
                    self.assertEqual(response.status, 404)

    def test_guest_mentions_native_option_only_when_needed(self):
        help_text = lan_site.prepare(self.args).links
        self.assertIn('--local-cod2x-identity', help_text)
        self.assertIn('CoD2x', help_text)
        self.args.local_cod2x_identity = 'test-helper'
        configured = lan_site.prepare(self.args).links
        self.assertNotIn('--local-cod2x-identity', configured)
        self.assertNotIn('test-helper', configured)
        self.assertEqual(configured.splitlines(), help_text.splitlines()[:2])

    def host(self):
        self.args.host_site, self.args.join_site = self.args.join_site, None
        self.args.list_server = []
        self.args.host_bind = '192.168.1.5'
        self.args.host_port = 28993
        self.args.invite = ['192.168.1.6', '192.168.1.7']

    def test_host_links(self):
        self.host()
        host = lan_site.prepare(self.args)
        self.assertIn('http://127.0.0.1:18745/?relay=ws://127.0.0.1:18745/route'
                      '&hostRelay=ws://127.0.0.1:18745/host#home', host.links)
        self.assertIn('connect 192.168.1.5:28993', host.links)
        self.assertEqual(host.invited, {'192.168.1.6', '192.168.1.7'})

    def test_guest_accepts_the_host_directory_with_or_without_the_last_slash(self):
        for base in ('http://192.168.1.5:18836', 'https://maps.example.test/League/CoD2'):
            for ending in ('', '/'):
                with self.subTest(base=base, ending=ending):
                    self.args.download_base = base + ending
                    guest = lan_site.prepare(self.args)
                    self.assertEqual(self.args.download_base, base + '/')
                    self.assertNotIn(base, guest.links)

    def test_host_prints_the_matching_download_settings_only_when_requested(self):
        self.host()
        self.assertNotIn('sv_www', lan_site.prepare(self.args).links)
        base = 'http://192.168.1.5:18836/custom'
        for ending in ('', '/', '///'):
            self.args.download_base = base + ending
            lines = lan_site.prepare(self.args).links.splitlines()
            self.assertIn('connect 192.168.1.5:28993', lines)
            self.assertIn('/set sv_allowDownload 1', lines)
            self.assertIn('/set sv_wwwDownload 1', lines)
            self.assertIn('/set sv_wwwBaseURL "' + base + '"', lines)
            self.assertIn('/set sv_wwwDlDisconnected 0', lines)
            self.assertIn('--download-base ' + base + '/', lines)
            self.assertEqual(self.args.download_base, base + '/')

    def test_host_prints_only_directory_addresses_suitable_for_the_game_console(self):
        self.host()
        for value in ('file:///maps', 'http://', 'http://example.test:70000/', 'http://host/mod?x=1',
                      'https://host/name#part', 'http://user@host/', 'http://host/a b',
                      'http://host/a;b', 'http://host/"', 'http://host/maps' + chr(10), 'http://host/' + 'a' * 200):
            self.args.download_base = value
            with self.subTest(value=value), self.assertRaises(ValueError):
                lan_site.prepare(self.args)

    def test_host_requires_local_listener_and_invited_players(self):
        self.host()
        for changes in (dict(bind='0.0.0.0'), dict(host_bind='0.0.0.0'), dict(host_port=None),
                        dict(host_port=65536), dict(invite=[]), dict(invite=['192.0.2.1']),
                        dict(list_server=[('192.168.1.8', 28993)])):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                lan_site.prepare(SimpleNamespace(**(vars(self.args) | changes)))

    def test_require_both_editions(self):
        (self.args.join_site / 'cod2x/cod2.wasm').unlink()
        with self.assertRaisesRegex(ValueError, 'cod2x/cod2.wasm'):
            lan_site.prepare(self.args)

    def test_one_invited_lan_server_only(self):
        for changes in (dict(bind='0.0.0.0'), dict(host_port=28993), dict(master=[('example.test', 1)]),
                        dict(list_server=[]), dict(list_server=self.args.list_server * 2),
                        dict(list_server=[('192.0.2.1', 28993)])):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                lan_site.prepare(SimpleNamespace(**(vars(self.args) | changes)))


if __name__ == '__main__':
    unittest.main()
