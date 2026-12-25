"""Exercise the release gate with deliberately contaminated packages."""

import hashlib
import io
import json
import struct
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[2]
GATE = ROOT / "tools/release-content.py"
sys.path.insert(0, str(ROOT / "tools"))
from release_components import disk_image_components, report_components


class PackageComponentTests(unittest.TestCase):
    def test_extra_and_missing_components_are_advisory(self):
        from contextlib import redirect_stdout

        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "launcher.exe").touch()
            (root / "unplanned.dll").touch()
            output = io.StringIO()
            with redirect_stdout(output):
                report_components(root, {"launcher.exe", "licenses/SDL2.txt"})
            self.assertIn("1 unexpected, 1 missing", output.getvalue())
            self.assertIn("Unexpected component: 'unplanned.dll'", output.getvalue())
            self.assertIn("Missing component: 'licenses/SDL2.txt'", output.getvalue())

    def test_a_stapled_disk_image_has_nothing_unexpected(self):
        from contextlib import redirect_stdout

        manifest = {"app": "Sample.app", "files": ["Contents/Info.plist", "Contents/MacOS/Sample"]}
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for name in ("Applications", ".DS_Store", ".VolumeIcon.icns", ".background.tiff",
                         "Sample.app/Contents/Info.plist", "Sample.app/Contents/MacOS/Sample",
                         "Sample.app/Contents/CodeResources"):
                (root / name).parent.mkdir(parents=True, exist_ok=True)
                (root / name).touch()
            expected, optional = disk_image_components(manifest)
            output = io.StringIO()
            with redirect_stdout(output):
                report_components(root, expected, optional=optional)
            self.assertIn("7 found, 0 unexpected, 0 missing", output.getvalue())
            (root / "Sample.app/Contents/CodeResources").unlink()
            (root / ".background.tiff").unlink()
            (root / "Sample.app/Contents/Resources").mkdir()
            (root / "Sample.app/Contents/Resources/CodeResources").touch()
            output = io.StringIO()
            with redirect_stdout(output):
                report_components(root, expected, optional=optional)
            self.assertIn("6 found, 1 unexpected, 0 missing", output.getvalue())
            self.assertIn("Unexpected component: 'Sample.app/Contents/Resources/CodeResources'", output.getvalue())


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
            ("Call of Duty 2 Multiplayer", b"binary", "game-file", ()),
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

    def test_graphics_fixture_is_blocked_in_public_engines(self):
        marker = b"COD2_UNBOUND_TEST_GRAPHICS_FAILURE"
        self.check("original/cod2_win32.exe", marker, "fixture-code")
        self.check("cod2x/cod2_win32.exe", marker, None, "--fixture")

    def test_digest_catches_a_renamed_game_file(self):
        # Add a synthetic digest to a temporary copy of the production rules.
        with tempfile.TemporaryDirectory() as temp:
            rules = json.loads((GATE.parent / "release-content-rules.json").read_text())
            rules["stock_sha256"][hashlib.sha256(b"stock bytes").hexdigest()] = "synthetic example"
            custom = Path(temp) / "rules.json"
            custom.write_text(json.dumps(rules))
            self.check("innocent.bin", b"stock bytes", "game-digest", "--rules", str(custom))

    def test_non_key_exception_is_bound_to_the_binary_and_bytes(self):
        candidate = b"AB12CD34EF56GH78ABCD"
        with tempfile.TemporaryDirectory() as temp:
            rules = json.loads((GATE.parent / "release-content-rules.json").read_text())
            rules["non_key_sha256"]["vendor.dll"] = [hashlib.sha256(candidate).hexdigest()]
            custom = Path(temp) / "rules.json"
            custom.write_text(json.dumps(rules))
            self.check("vendor.dll", candidate, None, "--rules", str(custom))
            self.check("other.dll", candidate, "cd-key", "--rules", str(custom))
            self.check("vendor.dll", candidate + b"\x00AB12CD34EF56GH78ABCE", "cd-key", "--rules", str(custom))

    def test_fixture_preview_key_is_blocked_in_public_builds(self):
        candidate = b"AB12CD34EF56GH78ABCD"
        with tempfile.TemporaryDirectory() as temp:
            rules = json.loads((GATE.parent / "release-content-rules.json").read_text())
            rules["fixture_key_sha256"]["preview.dll"] = [hashlib.sha256(candidate).hexdigest()]
            custom = Path(temp) / "rules.json"
            custom.write_text(json.dumps(rules))
            self.check("preview.dll", candidate, "cd-key", "--rules", str(custom))
            self.check("preview.dll", candidate, None, "--rules", str(custom), "--fixture")
            self.check("other.dll", candidate, "cd-key", "--rules", str(custom), "--fixture")

    def gate(self, path):
        return subprocess.run([sys.executable, "-B", GATE, path], capture_output=True, text=True)

    def test_the_browser_sources_hold_only_our_own_pictures(self):
        result = self.gate(ROOT / "src/web")
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_a_built_page_holds_only_our_own_pictures(self):
        riff = b"RIFF\x10\x00\x00\x00"
        for name, contents, rule in (
            ("stock/view.webp", riff + b"WEBPVP8 ", "page-media"),
            ("stock/VIEW.JPG", b"any", "page-media"),
            ("view.svg", b"<svg/>", "page-media"),
            ("cod2x/theme.mp3", b"any", "page-media"),
            ("cod2x/body.glb", b"any", "page-media"),
            ("deep/er/loadscreen.iwi", b"any", "page-media"),
            # Under another name.
            ("stock/data.bin", b"\x89PNG\r\n\x1a\n", "page-media"),
            ("stock/data.txt", riff + b"WAVEfmt ", "page-media"),
            # Our name on another picture.
            ("mark.svg", b"<svg/>", "page-media"),
            ("mark.svg", (ROOT / "docs/brand/mark.svg").read_bytes(), None),
            ("wordmark.svg", (ROOT / "docs/brand/wordmark.svg").read_bytes(), None),
            ("wordmark-ink.svg", (ROOT / "docs/brand/wordmark-ink.svg").read_bytes(), None),
            ("stock/voice_input.js", b"const a = 1;", None),
        ):
            with self.subTest(name=name, rule=rule), tempfile.TemporaryDirectory() as temp:
                site = Path(temp) / "package/site"
                for path, data in {"index.html": b"page", "home.js": b"1", "stock/cod2.html": b"page",
                                   "cod2x/cod2.html": b"page", name: contents}.items():
                    (site / path).parent.mkdir(parents=True, exist_ok=True)
                    (site / path).write_bytes(data)
                package = Path(temp) / "package.zip"
                with zipfile.ZipFile(package, "w") as bundle:
                    for path in site.rglob("*"):
                        if path.is_file():
                            bundle.write(path, path.relative_to(site.parent))
                for form in (site, site.parent, package):
                    result = self.gate(form)
                    self.assertEqual(result.returncode, int(rule is not None), result.stderr)
                    if rule:
                        self.assertIn(f"{rule}: ", result.stderr)
                        self.assertIn(name, result.stderr)

    def test_a_dot_before_the_names_in_an_archive_changes_nothing(self):
        with tempfile.TemporaryDirectory() as temp:
            package = Path(temp) / "package.zip"
            with zipfile.ZipFile(package, "w") as bundle:
                bundle.writestr("./site/home.js", b"1")
                bundle.writestr("./site/view.webp", b"any")
            self.assertIn("page-media: './site/view.webp'", self.gate(package).stderr)

    def test_the_picture_rule_is_for_pages_alone(self):
        self.check("Contents/Resources/background.png", b"\x89PNG\r\n\x1a\n", None)

    def test_the_capture_sample_key_is_blocked_in_the_launcher(self):
        sample = b"000000000000000086D3"
        self.check("CoD2Launcher", b"key\x00" + sample + b"\x00", "cd-key")

    def test_the_mac_launcher_sample_path_does_not_exempt_other_paths(self):
        sample = b"dataPath\x00/Users/Player/Games/CoD2\x00"
        self.check("CoD2Launcher", sample, None)
        self.check("CoD2Launcher", sample, "build-user", "--build-user", "Player")
        self.check("CoD2Launcher", sample + b"/Users/Player2/private.txt", "personal-path")
        self.check("CoD2Unbound.Windows.dll", b"C:\\Users\\Player\\Documents", "personal-path")

    def test_the_compiler_made_home_of_a_web_program_is_no_person(self):
        made = b'HOME:"/home/web_user",LANG:lang'
        self.check("cod2.js", made, None)
        self.check("cod2.js", made + b'"/home/example/private.txt"', "personal-path")
        self.check("home.js", made, "personal-path")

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
        self.check("log.txt", b"C:\\Users\\ContainerAdministrator\\Documents", None)
        self.check("regexp.txt", b"/Users/[^/]+", None)
        self.check("log.txt", b"symbol=System.ComponentModel; public API", None)

    def test_checks_setup_sections_separately_from_its_prechecked_payload(self):
        wrapper = bytearray(256)
        wrapper[:2] = b"MZ"
        struct.pack_into("<I", wrapper, 0x3c, 64)
        wrapper[64:68] = b"PE\x00\x00"
        struct.pack_into("<H", wrapper, 70, 1)
        struct.pack_into("<II", wrapper, 104, 64, 192)
        with tempfile.TemporaryDirectory() as temp:
            setup = Path(temp) / "setup.exe"
            command = [sys.executable, "-B", GATE, "--inno-wrapper", setup]
            setup.write_bytes(wrapper + b"/Users/example/private.txt")
            self.assertEqual(subprocess.run(command, capture_output=True).returncode, 0)
            wrapper[192:218] = b"/Users/example/private.txt"
            setup.write_bytes(wrapper)
            result = subprocess.run(command, capture_output=True)
            self.assertEqual(result.returncode, 1)
            self.assertIn(b"personal-path", result.stderr)
