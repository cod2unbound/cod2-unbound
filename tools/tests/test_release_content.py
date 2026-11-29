"""Exercise the release gate with deliberately contaminated packages."""

import hashlib
import io
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[2]
GATE = ROOT / "tools/release-content.py"


class ReleaseContentTests(unittest.TestCase):
    def check(self, name, data, rule, *options):
        with tempfile.TemporaryDirectory() as temp:
            archive = Path(temp) / "package.zip"
            with zipfile.ZipFile(archive, "w") as bundle:
                bundle.writestr(name, data)
            result = subprocess.run([sys.executable, "-B", GATE, *options, archive],
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, int(rule is not None), result.stderr)
            if rule:
                self.assertIn(rule, result.stderr)

    def test_refuses_each_rule(self):
        for name, contents, rule, options in (
            ("DATA/renamed.iwd", b"archive", "game-file", ()),
            ("CoD2MP_s.exe", b"binary", "game-file", ()),
            ("secret.cfg", b"set key ABCD-EFGH-IJKL-MNOP-1234", "cd-key", ()),
            ("secret.txt", "AB12CD34EF56GH78ABCD".encode("utf-16le"), "cd-key", ()),
            ("log.txt", b"prefix /Users/Example/data/file", "personal-path", ()),
            ("log.bin", r"C:\Users\Example\data".encode("utf-16le"), "personal-path", ()),
            ("log.txt", b"built by samplebuilder", "build-user", ("--build-user", "samplebuilder")),
            ("secrets.pem", b"-----BEGIN ENCRYPTED PRIVATE KEY-----", "private-key", ()),
            ("certificate.pfx", b"binary container", "private-key-file", ()),
            ("settings/.env.production", b"X=1", "environment-file", ()),
            ("launcher/CoD2Unbound.Windows.dll", "COD2_UNBOUND_TEST_HOME".encode("utf-16le"), "fixture-code", ()),
        ):
            with self.subTest(rule=rule, name=name):
                self.check(name, contents, rule, *options)

    def test_digest_catches_a_renamed_game_file(self):
        # Add a synthetic digest to a temporary copy of the production rules.
        import json
        with tempfile.TemporaryDirectory() as temp:
            rules = json.loads((GATE.parent / "release-content-rules.json").read_text())
            rules["stock_sha256"][hashlib.sha256(b"stock bytes").hexdigest()] = "synthetic example"
            custom = Path(temp) / "rules.json"
            custom.write_text(json.dumps(rules))
            self.check("innocent.bin", b"stock bytes", "game-digest", "--rules", str(custom))

    def test_checks_nested_archives(self):
        output = io.BytesIO()
        with zipfile.ZipFile(output, "w") as nested:
            nested.writestr("hidden/.env", "X=1")
        self.check("extra/archive.zip", output.getvalue(), "environment-file")

    def test_allows_public_certs_and_expected_platform_files(self):
        self.check("certificate.pem", b"-----BEGIN CERTIFICATE-----", None)
        self.check("launcher/CoD2Unbound.Windows.dll", b"public code", None)
        self.check("launcher/CoD2Unbound.Windows.dll", b"public code",
                   "publisher-identity", "--require-publisher")
        self.check("launcher/CoD2Unbound.Windows.dll", b"WindowsFixtureLaunch", None, "--fixture")
        self.check("log.txt", b"C:\\Users\\Public\\Documents", None)
        self.check("log.txt", b"symbol=System.ComponentModel; public API", None)
