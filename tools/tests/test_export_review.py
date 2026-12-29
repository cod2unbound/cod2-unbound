"""Names to review after resolving an export's edition and app guards."""
import importlib.util
from pathlib import Path
import re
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

    def test_renderer_in_both_profiles(self):
        for path in ("tests/check.py", "src/client.c"):
            for name in ("Metal", "MetalFX", "d3d9metal"):
                self.assertTrue(export.review_line(path, "// " + name, []))
            self.assertFalse(export.review_line(path, "metallic", []))
            self.assertFalse(export.review_line(path, "WOOD = 21, METAL = 13", []))
