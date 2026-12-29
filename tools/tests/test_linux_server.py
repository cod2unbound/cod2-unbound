"""Loopback safeguards for the dedicated server check."""

from pathlib import Path
import runpy
import socket
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch


SERVER = Path(__file__).resolve().parents[2] / 'tests/linux/server.py'


class ServerTest(unittest.TestCase):
    def test_occupied_port_stops_before_server_start(self):
        with tempfile.TemporaryDirectory() as root, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as busy:
            busy.bind(('127.0.0.1', 0))
            data = Path(root) / 'data'
            (data / 'main').mkdir(parents=True)
            (data / 'main/iw_00.iwd').touch()
            output = Path(root) / 'result'
            port = str(busy.getsockname()[1])
            result = subprocess.run(
                [sys.executable, '-B', str(SERVER), str(data / 'absent'), '--data', str(data),
                 '--output', str(output), '--port', port], capture_output=True, text=True, timeout=10)
            self.assertEqual(result.returncode, 2, result.stderr)
            self.assertIn(f'cannot bind 127.0.0.1:{port}', result.stderr)
            self.assertFalse(output.exists())

    def test_port_changed_during_startup(self):
        with patch.object(sys, 'path', sys.path.copy()):
            wait_for_bind = runpy.run_path(str(SERVER))['wait_for_bind']
        process = Mock()
        process.poll.return_value = None
        with tempfile.TemporaryDirectory() as root:
            log = Path(root) / 'console.log'
            log.write_text('Opening IP socket: 127.0.0.1:29707\nWARNING: UDP_OpenSocket: bind: busy\n'
                           'Opening IP socket: 127.0.0.1:29708\n--- Common Initialization Complete ---\n')
            with self.assertRaisesRegex(RuntimeError, 'did not bind'):
                wait_for_bind(process, log, 29707)
