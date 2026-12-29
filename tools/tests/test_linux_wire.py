"""Compare the impact types printed by MSG_ReadDeltaField on joining a server."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

WIRE = Path(__file__).resolve().parents[1] / "parity/wire.py"


class LinuxWireTests(unittest.TestCase):
    def compare(self, ours, original, origins=(0, 0)):
        with tempfile.TemporaryDirectory() as root:
            folders = [Path(root) / name for name in ("ours", "original")]
            for folder, fields, origin in zip(folders, (ours, original), origins):
                folder.mkdir()
                (folder / "client.log").write_text(
                    "  0:svc_gamestate\n  7: #0   eType:1  10:END OF MESSAGE\n"
                    "------------------\n  0:svc_snapshot\n"
                    f" 11: playerstate commandTime:123 origin[0]:{origin}  16:packet entities\n"
                    f" 18: #0   {fields}  57:packet clients\n 58:END OF MESSAGE\n")
            return subprocess.run([sys.executable, "-B", str(WIRE), "compare", *folders],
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
        result = self.compare("eType:192  25: #0   eType:192", "eType:192")
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("findings: 1", result.stdout)

    def test_impact_coordinates_are_compared_even_beside_a_player(self):
        for kind in (191, 192, 193):
            with self.subTest(kind=kind):
                shot = f"eType:1  31: #0   pos.trBase[0]:{{}} eType:{kind} surfType:2"
                result = self.compare(shot.format(4), shot.format(8))
                self.assertEqual(result.returncode, 1, result.stderr)
                self.assertIn("pos.trBase[0]:8", result.stdout)
                self.assertNotIn("shotgun", result.stdout)

    def test_fractional_delta_is_compared(self):
        result = self.compare("pos.trDelta[0]:-1.250000", "pos.trDelta[0]:-1.750000")
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("pos.trDelta[0]:-1.750000", result.stdout)

    def test_spawn_position_alone_is_still_ignored(self):
        result = self.compare("eType:1", "eType:1", origins=(4, 8))
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("random picks only: 1", result.stdout)

    def test_entity_markers_do_not_identify_a_delta(self):
        result = self.compare("eType:1  31: #0   eType:192", "eType:1  32: #123 eType:192")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("identical: 1", result.stdout)

    def test_player_trajectory_is_separate_from_impact(self):
        shot = "pos.trBase[0]:{} eType:1  31: #0   pos.trBase[0]:4 eType:192 surfType:2"
        result = self.compare(shot.format(4), shot.format(8))
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("random picks only: 1", result.stdout)
