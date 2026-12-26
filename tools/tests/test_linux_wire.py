"""Compare the impact types printed by MSG_ReadDeltaField on joining a server."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

WIRE = Path(__file__).resolve().parents[1] / "parity/wire.py"


class LinuxWireTests(unittest.TestCase):
    def compare(self, ours, original):
        with tempfile.TemporaryDirectory() as root:
            folders = [Path(root) / name for name in ("ours", "original")]
            for folder, fields in zip(folders, (ours, original)):
                folder.mkdir()
                (folder / "client.log").write_text(
                    "svc_gamestate\n1: eType:1\n------------------\nsvc_snapshot\n" + fields + "\n")
            return subprocess.run([sys.executable, str(WIRE), "compare", *folders],
                                  capture_output=True, text=True)

    def test_linux_impact_is_explained_but_still_reported(self):
        for kind in (192, 193):
            with self.subTest(kind=kind):
                result = self.compare(f"eType:{kind} surfType:2", "eType:191 surfType:2")
                self.assertEqual(result.returncode, 1, result.stderr)
                self.assertIn("shotgun", result.stdout)
                self.assertIn("findings: 1", result.stdout)

    def test_different_surface_is_not_just_an_impact_type(self):
        result = self.compare("eType:192 surfType:2", "eType:191 surfType:3")
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertNotIn("shotgun", result.stdout)
        self.assertIn("surfType:3", result.stdout)

    def test_duplicate_impact_is_not_random_spawn_data(self):
        result = self.compare("eType:192 eType:192", "eType:192")
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("findings: 1", result.stdout)

    def test_spawn_position_alone_is_still_ignored(self):
        result = self.compare("eType:1 origin[0]:4", "eType:1 origin[0]:8")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("random picks only: 1", result.stdout)
