"""Loopback and private profile safeguards for the Linux client check."""

from contextlib import redirect_stderr
from io import StringIO
import os
from pathlib import Path
import runpy
import socket
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch


CLIENT = Path(__file__).resolve().parents[2] / 'tests/linux/client.py'


class ClientTest(unittest.TestCase):
    def setUp(self):
        with patch.object(sys, 'path', [str(CLIENT.parent), *sys.path]), patch.dict(sys.modules):
            sys.modules.pop('server', None)
            self.client = runpy.run_path(str(CLIENT))
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.data = self.root / 'data'
        (self.data / 'main').mkdir(parents=True)
        (self.data / 'main/iw_00.iwd').touch()

    def check_rejected(self, data, output, message):
        args = [str(CLIENT), sys.executable, sys.executable, '--data', str(data),
                '--output', str(output), '--port', '29707']
        errors = StringIO()
        with patch.object(sys, 'argv', args), redirect_stderr(errors), patch.object(os, 'umask'), \
                patch.object(subprocess, 'Popen', side_effect=AssertionError('unexpected launch')), \
                self.assertRaises(SystemExit) as result:
            self.client['main']()
        self.assertEqual(result.exception.code, 2, errors.getvalue())
        self.assertIn(message, errors.getvalue())
        self.assertFalse(output.exists())

    def test_either_occupied_port_stops_before_output(self):
        for busy in (29707, 29708):
            with self.subTest(port=busy), patch.object(socket, 'socket') as probe:
                bind = probe.return_value.__enter__.return_value.bind
                bind.side_effect = [None] * (busy - 29707) + [OSError('busy')]
                self.check_rejected(self.data, self.root / 'result', f'cannot bind 127.0.0.1:{busy}')
                self.assertEqual([call.args[0] for call in bind.call_args_list],
                                 [('127.0.0.1', port) for port in range(29707, busy + 1)])

    def test_unsafe_paths_stop_before_port_check(self):
        with patch.object(socket, 'socket', side_effect=AssertionError('unexpected socket')):
            self.check_rejected(self.data, self.data / 'result', 'outside the data folder')
            self.check_rejected(self.data, self.root / 'result+quit', 'game paths cannot contain')
            self.check_rejected(self.root / 'bad;data', self.root / 'result', 'game paths cannot contain')

    def test_synthetic_profile_and_loopback_override_inherited_settings(self):
        folder = self.root / 'session'
        home = folder / 'home'
        expected = dict(HOME=str(home), CFFIXED_USER_HOME=str(home),
                        XDG_CACHE_HOME=str(home / '.cache'), XDG_CONFIG_HOME=str(home / '.config'),
                        XDG_DATA_HOME=str(home / '.local/share'), DXVK_LOG_PATH=str(folder),
                        COD2_SETUP_NONINTERACTIVE='1', COD2_SETUP_GAME_DIR=str(self.data),
                        COD2_SETUP_CD_KEY=self.client['TEST_KEY'],
                        COD2X_TEST_SERVICE_URL='http://127.0.0.1:9',
                        COD2X_TEST_UPDATER_ADDRESS='127.0.0.1:9',
                        COD2X_TEST_UPDATER_URL='http://127.0.0.1:9/api/updater/check')
        with patch.object(os, 'environ', dict.fromkeys(expected, 'inherited')):
            env = self.client['environment'](folder, self.data)
        self.assertEqual({name: env[name] for name in expected}, expected)
        self.assertTrue((home / '.cod2/preferences').is_file())
