"""Exercise the no-data and broken-helper results without any licensed inputs."""

from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import zipfile


ROOT = Path(__file__).resolve().parents[2]


class GameDataTests(unittest.TestCase):
    def test_missing_game_data_and_missing_tool_are_distinct(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            data = root / "main"
            tool = root / "missing-parser"
            command = [sys.executable, "-B", ROOT / "tools/macos-port/check_fx.py", data,
                       root / "report", "--parser", tool]
            absent = subprocess.run(command, capture_output=True, text=True)
            self.assertEqual((absent.returncode, absent.stdout), (77, "SKIP: no game data\n"))
            data.mkdir()
            with zipfile.ZipFile(data / "iw_00.iwd", "w") as game:
                game.writestr("fx/sample.efx", "synthetic effect")
            broken = subprocess.run(command, capture_output=True, text=True)
            self.assertEqual(broken.returncode, 127)
            self.assertIn(f"FX parser not found: {tool}", broken.stderr)
            self.assertEqual(broken.stdout, "")
