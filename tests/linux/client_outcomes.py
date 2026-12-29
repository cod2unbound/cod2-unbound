#!/usr/bin/env python3
"""Exercise the smoke check with private fake clients and no desktop."""
import io
import os
import select
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import client


class Outcomes(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def test_outcomes(self):
        for result, status in [(None, 0), (RuntimeError('test fault'), 1),
                               (client.UnsupportedGraphics('exit 255'), 77)]:
            with self.subTest(status=status), patch('sys.stdout', new_callable=io.StringIO) as output, \
                    patch.object(client, 'require_archives'), \
                    patch.object(client, 'exercise', side_effect=result), \
                    patch.object(sys, 'argv', ['client.py', sys.executable, sys.executable,
                                              '--data', str(self.root / 'data'),
                                              '--output', str(self.root / str(status))]):
                if not status:
                    client.main()
                    self.assertIn('PASS: menu, local map and loopback join', output.getvalue())
                else:
                    with self.assertRaises(SystemExit) as failure:
                        client.main()
                    if status == 77:
                        self.assertEqual(failure.exception.code, 77)
                        self.assertIn('SKIP: graphics chip or driver not supported', output.getvalue())
                    else:
                        self.assertTrue(str(failure.exception).startswith('FAIL:'))

    def test_startup(self):
        skip = "info:    Skipping: Device does not support required feature 'descriptorIndexing'"
        none = 'warn:  DXVK: No adapters found. Please check your device filter settings'
        for i, (message, refused) in enumerate([
            ('This graphics chip or driver lacks Vulkan features the game needs. Update your driver.', True),
            (skip + '\\n' + none, True), (skip, False), (none, False),
            ('--- Common Initialization Complete ---\\n' + skip + '\\n' + none, False),
            ('No video display is available.', False)
        ]):
            with self.subTest(message=message):
                binary = self.root / 'fake'
                binary.write_text('#!/bin/sh\nprintf "%b\\\\n" "' + message + '" >&2\nexit 255\n')
                binary.chmod(0o700)
                with self.assertRaises(RuntimeError) as failure:
                    with client.launch(binary, self.root / str(i), self.root / 'data', 29990, 'test'):
                        self.fail('unexpected startup')
                self.assertEqual(isinstance(failure.exception, client.UnsupportedGraphics), refused)

    def test_orphan_dialog(self):
        # The engine is already gone. Its child ignores TERM and holds a pipe open.
        script = 'trap "" TERM; sleep 60 & echo ready'
        with subprocess.Popen(['/bin/sh', '-c', script], start_new_session=True,
                              stdout=subprocess.PIPE) as parent:
            self.assertEqual(parent.stdout.readline(), b'ready\n')
            parent.wait(timeout=5)
            client.stop_group(parent)
            self.assertTrue(select.select([parent.stdout], [], [], 3)[0])
            self.assertEqual(parent.stdout.read(), b'')


if __name__ == '__main__':
    os.umask(0o077)
    unittest.main()
