"""Names to review after resolving an export's edition and app guards."""
import importlib.util
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("source_export", Path(__file__).parents[1] / "export/export.py")
export = importlib.util.module_from_spec(spec)
spec.loader.exec_module(export)


class ExportReview(unittest.TestCase):
    def test_edition_comment_only_in_plain_engine(self):
        patterns = [re.compile(s) for s in export.sections("forbidden.txt")["plain engine code"]]
        line = "/* CoD2x only */"
        self.assertTrue(export.review_line("src/client.c", line, patterns))
        self.assertFalse(export.review_line("src/client.c", line, []))
        self.assertFalse(export.review_line("tests/client.c", line, patterns))
        self.assertFalse(export.review_line("src/client.c", export.without_comments(line), patterns))

    def test_home_paths_in_unexported_text(self):
        rules = export.sections("forbidden.txt")
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            subprocess.run(["git", "init", "-q", folder], check=True)
            (root / "docs").mkdir()
            report = root / "docs/server.md"
            report.write_text("Use ~/Games or /Users/" + "you/Games.\n")
            subprocess.run(["git", "-C", folder, "add", "docs/server.md"], check=True)
            self.assertEqual(list(export.personal_paths(root, rules)), [])
            report.write_text("Private logs\n/Users/" + "example-person/work\n")
            self.assertEqual(list(export.personal_paths(root, rules)),
                             ["docs/server.md:2: personal home path"])

    def test_renderer_in_both_profiles(self):
        for path in ("tests/check.py", "src/client.c"):
            for name in ("Metal", "MetalFX", "d3d9metal"):
                self.assertTrue(export.review_line(path, "// " + name, []))
            self.assertFalse(export.review_line(path, "metallic", []))
            self.assertFalse(export.review_line(path, "WOOD = 21, METAL = 13", []))
