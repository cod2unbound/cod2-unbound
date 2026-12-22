"""Authored metadata/config fixtures only. No network or player corpus."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


class GeneratorTests(unittest.TestCase):
    def setUp(self):
        self.scratch = tempfile.TemporaryDirectory(prefix="directory-tool-", dir=os.environ.get("TMPDIR"))
        self.root = Path(self.scratch.name)
        self.entries = self.root / "entries"
        self.entries.mkdir()

    def tearDown(self):
        self.scratch.cleanup()

    def run_generator(self, success=True):
        command = ["python3", str(Path(__file__).with_name("generate.py")), "--root", str(self.root),
                   "--base-url", "https://fixtures.invalid/", "--revision", "1", "--audit-binary", os.environ["COD2_DIRECTORY_AUDIT"]]
        result = subprocess.run(command, capture_output=True, text=True)
        self.assertEqual(result.returncode == 0, success, result.stderr)
        return result

    def fixture(self):
        folder = self.entries / "synthetic"
        folder.mkdir()
        (folder / "config.cfg").write_bytes(b'seta sensitivity "4"\r\nbind w "+forward"\r\n')
        metadata = dict(player="Authored synthetic fixture", era="test", feel="Test only",
                        story="No real player and no real page.", styleTags=["fixture"], credit="Test author",
                        sourceURL="https://fixtures.invalid/source", platform="windows",
                        facts=dict(sensitivity="4"), featured=True,
                        provenance=dict(publishedBy="fixtures.invalid", retrievedAt="2026-10-09",
                                        attribution="listed", changes="Nothing was left out."))
        (folder / "entry.json").write_text(json.dumps(metadata))
        return folder, metadata

    def test_empty_is_honest(self):
        self.run_generator()
        self.assertEqual(json.loads((self.root / "index.json").read_bytes())["entries"], [])
        self.assertFalse((self.root / "index.sig").exists())
        self.assertIn("No entries yet", (self.root / "INDEX.md").read_text())

    def test_exact_bytes_and_real_classifier(self):
        folder, _ = self.fixture()
        original = (folder / "config.cfg").read_bytes()
        self.run_generator()
        index = json.loads((self.root / "index.json").read_bytes())
        self.assertEqual(index["entries"][0]["sha256"], hashlib.sha256(original).hexdigest())
        self.assertEqual(index["entries"][0]["byteCount"], len(original))
        self.assertEqual((folder / "config.cfg").read_bytes(), original)
        review = json.loads((self.root / "review.json").read_bytes())
        self.assertEqual(review["synthetic"]["stock"]["blocked"], 0)
        self.assertGreater(review["synthetic"]["stock"]["safe"], 0)

    def test_source_credit_and_schema_required(self):
        folder, metadata = self.fixture()
        for change in [dict(provenance={}), dict(credit=""), dict(extra="unsupported"), dict(featured=False), dict(facts=dict(dpi="800")),
                       dict(sourceURL="http://fixtures.invalid/source"),
                       dict(provenance=dict(metadata["provenance"], attribution="approved")),
                       dict(provenance=dict(metadata["provenance"], retrievedAt="9 October"))]:
            (folder / "entry.json").write_text(json.dumps(dict(metadata, **change)))
            self.run_generator(False)
        self.assertFalse((self.root / "index.json").exists())

    def test_sensitivity_fact_is_the_configs_own(self):
        folder, metadata = self.fixture()
        def entry(fact, config):
            (folder / "config.cfg").write_bytes(config)
            (folder / "entry.json").write_text(json.dumps(dict(metadata, facts=dict(sensitivity=fact))))
        # The config's number written shorter is the same number; the last assignment is the one that counts.
        for fact, config in [("2.38", b'seta sensitivity "2.380952"\n'), ("5.83333", b'seta sensitivity "5.833331337"\n'),
                             ("2.1", b'seta sensitivity "2.5"\nbind w "+forward"\nSETA Sensitivity "2.1"\n'), ("3", b'sensitivity 3\n')]:
            entry(fact, config)
            self.run_generator()
        # A different number, a fact with no assignment behind it, and a fact that is not a number are refused.
        for fact, config in [("2.5", b'seta sensitivity "2.1"\n'), ("2.5", b'seta sensitivity "2.380952"\n'),
                             ("2.5", b'bind w "+forward"\n'), ("fast", b'seta sensitivity "2.5"\n')]:
            entry(fact, config)
            self.run_generator(False)

    def test_forbidden_content_never_published(self):
        folder, _ = self.fixture()
        (folder / "config.cfg").write_bytes(b'seta password "synthetic-secret"\n')
        result = self.run_generator(False)
        self.assertNotIn("synthetic-secret", result.stderr + result.stdout)
        self.assertFalse((self.root / "index.json").exists())

    def test_cleaner_keeps_a_setup_and_nothing_else(self):
        audit = Path(os.environ["COD2_DIRECTORY_AUDIT"])
        source, cleaned = self.root / "published.cfg", self.root / "cleaned.cfg"
        source.write_bytes(b'// a host banner\nunbindall\nseta sensitivity "2.5"\nseta name "synthetic-player"\n'
                           b'seta rcon_password "synthetic-secret"\nseta sv_hostname "synthetic host"\nbind F1 "say synthetic chat"\n'
                           b'bind MOUSE1 "+attack;wait 2;-attack"\nbind W "+forward"\nseta cg_notASettingOfThisGame "1"\nwait 5\n')
        result = subprocess.run([str(audit.with_name("clean")), str(source), str(audit.with_name("ConfigCatalog.json")), str(cleaned)],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(cleaned.read_bytes(), b'unbindall\nseta sensitivity "2.5"\nbind MOUSE1 "+attack"\nbind W "+forward"\n')
        summary = json.loads(result.stdout)
        self.assertEqual((summary["kept"], summary["comments"], summary["settings"]["sensitivity"]), (4, 1, "2.5"))
        self.assertEqual(summary["shortened"], 1)
        for reason in ("identity", "credential", "hosting", "chat", "unknownSetting", "looseCommand"):
            self.assertIn(reason, summary["reasons"])
        self.assertNotIn("synthetic", result.stdout + result.stderr)

    def test_cleaner_refuses_a_setup_without_its_forward_or_fire_key(self):
        audit = Path(os.environ["COD2_DIRECTORY_AUDIT"])
        source, cleaned = self.root / "published.cfg", self.root / "cleaned.cfg"

        def clean(text):
            cleaned.unlink(missing_ok=True)
            source.write_bytes(text)
            return subprocess.run([str(audit.with_name("clean")), str(source), str(audit.with_name("ConfigCatalog.json")), str(cleaned)],
                                  capture_output=True, text=True)
        lost = clean(b'unbindall\nbind W "+forward"\nset fire "+attack; wait"\nbind MOUSE1 "vstr fire"\n')
        self.assertNotEqual(lost.returncode, 0)
        self.assertIn("+attack", lost.stderr)
        self.assertNotIn("+forward", lost.stderr)
        self.assertFalse(cleaned.exists())
        for text in (b'bind W "+forward"\nset fire "+attack; wait"\nbind MOUSE1 "vstr fire"\n',
                     b'unbindall\nbind W "+forward; wait"\nbind MOUSE1 "say hi; +attack"\n',
                     b'unbindall\nbind W "+forward"\n'):
            self.assertEqual(clean(text).returncode, 0)

    def test_symlink_rejected(self):
        folder, _ = self.fixture()
        (folder / "config.cfg").unlink()
        outside = self.root / "outside.cfg"
        outside.write_bytes(b'seta sensitivity 4\n')
        (folder / "config.cfg").symlink_to(outside)
        self.run_generator(False)

    def test_check_detects_stale_index(self):
        folder, _ = self.fixture()
        self.run_generator()
        command = ["python3", str(Path(__file__).with_name("generate.py")), "--root", str(self.root),
                   "--base-url", "https://fixtures.invalid/", "--revision", "1", "--audit-binary", os.environ["COD2_DIRECTORY_AUDIT"], "--check"]
        self.assertEqual(subprocess.run(command, capture_output=True).returncode, 0)
        (folder / "config.cfg").write_bytes(b'seta sensitivity 5\n')
        self.assertNotEqual(subprocess.run(command, capture_output=True).returncode, 0)


if __name__ == "__main__":
    unittest.main()
