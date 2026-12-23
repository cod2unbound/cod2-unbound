#!/usr/bin/env python3
"""The Mac app carries demofacts, the program that reads recordings for the launcher: copied, signed under a
name of its own without entitlements, and listed among the files a release must hold."""
import json
import pathlib
import platform
import plistlib
import subprocess
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]


@unittest.skipUnless(platform.system() == "Darwin" and platform.machine() == "arm64", "needs an Apple silicon Mac")
class RecordingReaderInApp(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory(prefix="cod2-reader-", suffix=".noindex")
        self.addCleanup(self.folder.cleanup)
        self.scratch = pathlib.Path(self.folder.name)
        self.engine = self.program("engine", "void Cod2xNativeApp_Arguments(void) {} int main(void) { return 0; }")

    def program(self, name, source, *flags):
        path = self.scratch / name
        subprocess.run(["/usr/bin/xcrun", "clang", "-target", "arm64-apple-macos26", "-x", "c", "-", "-x", "none", "-o", str(path), *flags],
                       input=source, text=True, check=True)
        return path

    def package(self, reader):
        app, manifest = self.scratch / "Test.app", self.scratch / "components.json"
        result = subprocess.run([sys.executable, "-B", str(ROOT / "tools/cod2x/make_macos_app.py"), str(self.engine), str(app), "--engine-only",
                                 "--demofacts", str(reader), "--component-manifest", str(manifest)], capture_output=True, text=True, cwd=ROOT)
        return app, manifest, result

    def test_copied_signed_and_expected(self):
        app, manifest, result = self.package(self.program("demofacts", 'int puts(const char *); int main(void) { return puts("read") < 0; }'))
        self.assertEqual(result.returncode, 0, result.stderr)
        reader = app / "Contents/Helpers/demofacts"
        self.assertEqual(subprocess.check_output([str(reader)], text=True), "read\n")
        self.assertIn("Contents/Helpers/demofacts", json.loads(manifest.read_text())["files"])
        self.assertNotIn("Unexpected component: 'Contents/Helpers/demofacts'", result.stdout)
        subprocess.run(["codesign", "--verify", "--strict", str(reader)], check=True)
        signature = subprocess.run(["codesign", "-dv", str(reader)], capture_output=True, text=True, check=True).stderr
        self.assertIn("Identifier=com.cod2unbound.app.demofacts\n", signature)
        held = subprocess.run(["codesign", "-d", "--entitlements", "-", "--xml", str(reader)], capture_output=True, check=True).stdout
        self.assertTrue(not held or plistlib.loads(held) == {}, held)

    def test_only_the_systems_libraries(self):
        library = self.program("libother.dylib", "int other(void) { return 1; }", "-dynamiclib", "-install_name", "@rpath/libother.dylib")
        reader = self.program("demofacts", "int other(void); int main(void) { return other(); }", str(library))
        app, _, result = self.package(reader)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("demofacts: non-system dependency @rpath/libother.dylib", result.stderr)
        self.assertFalse(app.exists())

    def test_the_source_build_brings_it(self):
        script = (ROOT / "scripts/macos-common.sh").read_text()
        self.assertIn(" cod2_demofacts ", script)
        self.assertIn('--demofacts "$build/client/demofacts"', script)


if __name__ == "__main__":
    unittest.main()
