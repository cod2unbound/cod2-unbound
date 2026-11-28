"""The catalogue signer must leave an established catalogue intact on refusal."""

from pathlib import Path
import os
import subprocess
import sys
import tempfile
import unittest

SIGNER = Path(__file__).resolve().parents[1] / "config-directory" / "sign-index.sh"


@unittest.skipUnless(sys.platform == "darwin", "the signer uses macOS CryptoKit")
class CatalogueSigningTests(unittest.TestCase):
    def test_explicit_creation_and_key_rotation(self):
        with tempfile.TemporaryDirectory() as temporary:
            scratch = Path(temporary)
            catalogue = scratch / "catalogue"
            catalogue.mkdir()
            index = catalogue / "index.json"
            index.write_text('{"setups": []}\n')
            key, other = scratch / "original.key", scratch / "other.key"

            def sign(*args):
                return subprocess.run(
                    ["sh", SIGNER, *args], cwd=scratch, capture_output=True,
                    env={**os.environ, "TMPDIR": str(scratch)},
                )

            def snapshot():
                return {file.name: file.read_bytes() for file in catalogue.iterdir()}

            before = snapshot()
            result = sign(catalogue, key)
            self.assertNotEqual(result.returncode, 0, "signing with a missing key must fail")
            self.assertFalse(key.exists())
            self.assertEqual(snapshot(), before)
            result = sign("--create-key", catalogue, key)
            self.assertEqual(result.returncode, 0, result.stderr.decode())
            self.assertEqual(snapshot(), before, "creating a key must not modify the catalogue")
            self.assertEqual(key.stat().st_mode & 0o777, 0o600)
            original = key.read_bytes()
            self.assertNotEqual(sign("--create-key", catalogue, key).returncode, 0)
            self.assertEqual(key.read_bytes(), original)

            result = sign(catalogue, key)
            self.assertEqual(result.returncode, 0, result.stderr.decode())
            old_signature = (catalogue / "index.sig").read_bytes()
            old_public = (catalogue / "index.pub").read_bytes()
            index.write_text('{"setups": [], "version": 2}\n')
            before = snapshot()
            self.assertEqual(sign("--create-key", catalogue, other).returncode, 0)
            self.assertNotEqual(sign(catalogue, other).returncode, 0)
            self.assertNotEqual(sign(catalogue, "mistyped.key").returncode, 0)
            self.assertEqual(snapshot(), before, "refusal must leave every catalogue file intact")
            self.assertFalse((scratch / "mistyped.key").exists())
            self.assertEqual(sign(catalogue, key).returncode, 0)
            self.assertEqual((catalogue / "index.pub").read_bytes(), old_public)
            self.assertNotEqual((catalogue / "index.sig").read_bytes(), old_signature)
            self.assertEqual(sign("--replace-key", catalogue, other).returncode, 0)
            self.assertNotEqual((catalogue / "index.pub").read_bytes(), old_public)
            self.assertEqual(sign(catalogue, other).returncode, 0)


if __name__ == "__main__":
    unittest.main()
