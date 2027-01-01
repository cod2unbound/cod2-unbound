"""Check the SDL window pixels against an independent Core Graphics decode."""
import hashlib
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]


class CampaignIcon(unittest.TestCase):
    def test_launcher_marks(self):
        for size, digest in (
            (48, "7099efcbe72105f67cd57eb6782261aa43ec0ed56ce66a73a4e1b07176d2f5b5"),
            (372, "330d554aa1be7789da6c9c4f29821aa2dbc6cad103b885e3f9cfae2a3a9a60cb"),
        ):
            with self.subTest(size=size), tempfile.TemporaryDirectory() as directory:
                source = ROOT / f"dotnet/CoD2Unbound.Windows/Assets/mark-{size}.png"
                header = Path(directory) / "icon.h"
                subprocess.run([sys.executable, "-B", ROOT / "tools/campaign/window_icon.py",
                                source, header], check=True)
                text = header.read_text()
                self.assertIn(f"#define SP_ICON_SIZE {size}\n", text)
                pixels = bytes(map(int, re.findall(r"\d+", text.split("{", 1)[1])))
                self.assertEqual(len(pixels), size * size * 4)
                self.assertEqual(hashlib.sha256(pixels).hexdigest(), digest)
