"""Small offline checks for the private page, without installed content."""
from http.client import HTTPConnection
from pathlib import Path
from tempfile import TemporaryDirectory
import threading
import unittest

from namespace import private_symbols
from serve import Page, ThreadingHTTPServer


class WindowTests(unittest.TestCase):
    def test_namespace(self):
        names = private_symbols('''script.c.o:
00001000 T SpMissionTick
00002000 T MissionBind
00003000 D scrVmPub
scr_main.c.o:
00000101 T Scr_Init
save_vm.c.o:
00001000 T SL_GetString
00002000 T SpArchiveThreads
com_math.c.o:
00001234 T AngleVectors
host.c.o:
00000100 T SpFreeze
''')
        self.assertEqual(list(names), ['scrVmPub', 'Scr_Init', 'SL_GetString'])

    def test_private_site(self):
        with TemporaryDirectory() as folder, ThreadingHTTPServer(('127.0.0.1', 0), Page) as server:
            server.folder = Path(folder)
            (server.folder/'window.html').write_bytes(b'test page')
            (server.folder/'current.sp').write_bytes(b'local profile')
            (server.folder/'campaign_client.wasm').symlink_to('current.sp')
            thread = threading.Thread(target=server.serve_forever)
            thread.start()
            self.addCleanup(thread.join)
            self.addCleanup(server.shutdown)
            with self.subTest('only the test page'):
                client = HTTPConnection('127.0.0.1', server.server_port, timeout=3)
                client.request('GET', '/')
                response = client.getresponse()
                self.assertEqual(response.status, 200)
                self.assertEqual(response.read(), b'test page')
                self.assertEqual(response.getheader('Cross-Origin-Opener-Policy'), 'same-origin')
                self.assertEqual(response.getheader('Cross-Origin-Embedder-Policy'), 'require-corp')
                self.assertIn("connect-src 'self'", response.getheader('Content-Security-Policy'))
                client.close()
            for name in ('/current.sp', '/campaign_client.wasm', '/../current.sp', '/main/iw_00.iwd'):
                client.request('GET', name)
                self.assertEqual(client.getresponse().status, 404)
                client.close()
            client.request('GET', '/', headers={'Host': 'other.invalid'})
            self.assertEqual(client.getresponse().status, 403)
            client.close()
            server.shutdown()


if __name__ == '__main__':
    unittest.main()
