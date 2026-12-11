"""Windows signing modes: settings, refusals, token scrubbing and one signer per release.

No test calls the cloud signing service or reads the real settings file.
"""

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
PACKAGE = ROOT / "tools/windows/package"
sys.path.insert(0, str(PACKAGE))
import production  # noqa: E402
import sign_service  # noqa: E402
import signature_fields  # noqa: E402
from signing import production_identity  # noqa: E402

TOKEN = "eyJhbGciOiJSUzI1NiJ9." + "a" * 120 + ".c2lnbmF0dXJl"
SETTINGS = {
    "endpoint": "region.signing.example",
    "account": "sample-account",
    "profile": "sample-profile",
    "timestamp_url": "http://timestamp.example/tsa",
    "token_resource": "https://signing.example",
    "expected_signer_organization": "Sample Publisher Ltd",
}


def write_settings(folder, **changes):
    path = Path(folder) / "settings.json"
    path.write_text(json.dumps({**SETTINGS, **changes}))
    return path


class SettingsTests(unittest.TestCase):
    def test_complete_settings_are_read(self):
        with tempfile.TemporaryDirectory() as temp:
            settings = production.load_settings(write_settings(temp, endpoint="https://region.signing.example/"))
            self.assertEqual(settings["endpoint"], "https://region.signing.example")
            self.assertEqual(settings["account"], "sample-account")

    def test_bad_settings_are_refused_without_repeating_them(self):
        cases = {
            "missing": None,
            "extra key": {"spare": "x"},
            "endpoint": {"endpoint": "https://user@region.signing.example"},
            "account": {"account": "sample/account"},
            "timestamp": {"timestamp_url": "ftp://timestamp.example"},
            "resource": {"token_resource": "http://signing.example"},
            "organization": {"expected_signer_organization": "Sample\nPublisher"},
            "empty": {"profile": ""},
        }
        for label, change in cases.items():
            with self.subTest(label), tempfile.TemporaryDirectory() as temp:
                if change is None:
                    path = Path(temp) / "absent.json"
                else:
                    path = write_settings(temp)
                    data = {**SETTINGS, **change}
                    path.write_text(json.dumps(data))
                with self.assertRaises(production.Refused) as caught:
                    production.load_settings(path)
                for value in [*SETTINGS.values(), *(change or {}).values()]:
                    if len(value) > 2:
                        self.assertNotIn(value, str(caught.exception))

    def test_not_json_is_refused(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "settings.json"
            path.write_text("{endpoint")
            with self.assertRaisesRegex(production.Refused, "not readable JSON"):
                production.load_settings(path)


class PreflightTests(unittest.TestCase):
    def git(self, root, *args):
        subprocess.run(["git", "-C", root, *args], check=True, capture_output=True)

    def test_only_a_clean_commit_is_a_release_commit(self):
        with tempfile.TemporaryDirectory() as temp:
            self.git(temp, "init", "-q")
            with self.assertRaisesRegex(production.Refused, "not a git checkout"):
                production.clean_tree(temp)
            (Path(temp) / "RELEASE_VERSION").write_text("0.5.0\n")
            self.git(temp, "add", "RELEASE_VERSION")
            self.git(temp, "-c", "user.name=t", "-c", "user.email=t@example.invalid", "commit", "-qm", "v")
            production.clean_tree(temp)
            (Path(temp) / "stray.txt").write_text("untracked")
            with self.assertRaisesRegex(production.Refused, "not a clean release commit .1 changed"):
                production.clean_tree(temp)
            (Path(temp) / "stray.txt").unlink()
            (Path(temp) / "RELEASE_VERSION").write_text("0.5.1\n")
            with self.assertRaisesRegex(production.Refused, "not a clean release commit"):
                production.clean_tree(temp)

    def fake_az(self, folder, body):
        path = Path(folder) / "az"
        path.write_text(f"#!/bin/sh\n{body}\n")
        path.chmod(0o755)
        return str(path)

    def test_token_comes_from_the_cli_and_failures_say_nothing_private(self):
        with tempfile.TemporaryDirectory() as temp:
            az = self.fake_az(temp, f'[ "$4" = "{SETTINGS["token_resource"]}" ] && echo "{TOKEN}"')
            self.assertEqual(production.token(SETTINGS, az), TOKEN)
            for body in ('echo "account sample-account not signed in" >&2; exit 1', 'echo not-a-token'):
                az = self.fake_az(temp, body)
                with self.assertRaises(production.Refused) as caught:
                    production.token(SETTINGS, az)
                self.assertNotIn("sample-account", str(caught.exception))
            with self.assertRaisesRegex(production.Refused, "could not run"):
                production.token(SETTINGS, str(Path(temp) / "missing-az"))

    def test_preflight_refuses_in_order(self):
        with tempfile.TemporaryDirectory() as temp:
            stderr = tempfile.TemporaryFile("w+")
            with mock.patch("sys.stderr", stderr):
                # Never the real CLI: if the folder is ever read as a clean checkout
                # (a temporary folder inside a repository), the token step must fail here.
                no_cli = ["--az", str(Path(temp) / "missing-az")]
                missing = production.main(["preflight", "--settings", str(Path(temp) / "absent.json"),
                                           "--root", temp, *no_cli])
                settings = write_settings(temp)
                dirty = production.main(["preflight", "--settings", str(settings), "--root", temp, *no_cli])
            stderr.seek(0)
            text = stderr.read()
            self.assertEqual((missing, dirty), (1, 1))
            self.assertIn("settings file is missing", text)
            self.assertIn("not a git checkout", text)


class ScrubTests(unittest.TestCase):
    def test_token_and_private_values_are_removed(self):
        text = (f"Bearer {TOKEN} for sample-account/sample-profile at https://region.signing.example "
                f"by Sample Publisher Ltd; region.signing.example; a.b.c stays")
        clean = production.scrub(text, SETTINGS, TOKEN)
        for value in (TOKEN, "sample-account", "sample-profile", "region.signing.example",
                      "Sample Publisher Ltd"):
            self.assertNotIn(value, clean)
        self.assertIn("a.b.c stays", clean)

    def test_an_unknown_long_token_is_removed_too(self):
        other = "eyJ0eXAiOiJKV1QifQ." + "b" * 200 + ".sig"
        self.assertNotIn(other, production.scrub(f"token {other}", SETTINGS))


class PublisherRuleTests(unittest.TestCase):
    def rule(self, organization, usages):
        signer = SimpleNamespace(organization=organization, usages=usages)
        with mock.patch.object(signature_fields, "read_file", lambda path: SimpleNamespace(signer=signer)):
            return production.publisher_rule(SETTINGS, "Setup.exe")

    def test_the_profile_usage_and_the_public_trust_root_make_the_rule(self):
        profile = "1.3.6.1.4.1.311.97.123.456.789"
        rule = self.rule("Sample Publisher Ltd", ("1.3.6.1.4.1.311.97.1.0", "1.3.6.1.5.5.7.3.3", profile))
        self.assertEqual(rule, f"{production.PUBLIC_TRUST_ROOT_SHA256}={profile}")

    def test_shared_or_missing_usages_and_other_signers_are_refused(self):
        with self.assertRaisesRegex(production.Refused, "found 0"):
            self.rule("Sample Publisher Ltd", ("1.3.6.1.4.1.311.97.1.0", "1.3.6.1.5.5.7.3.3"))
        with self.assertRaisesRegex(production.Refused, "not signed by the expected"):
            self.rule(None, ("1.3.6.1.4.1.311.97.123.456.789",))


class ModeSwitchTests(unittest.TestCase):
    def release(self, *args, **env):
        return subprocess.run(["bash", ROOT / "tools/windows/release.sh", *args],
                              env={**os.environ, "COD2_WINDOWS_RELEASE_OUTPUT": "/nonexistent", **env},
                              capture_output=True, text=True, timeout=60)

    def test_only_the_three_modes_are_accepted(self):
        result = self.release("azure", "launcher.zip")
        self.assertEqual(result.returncode, 2)
        self.assertIn("{test|production}", result.stderr)

    def test_production_refuses_before_building(self):
        with tempfile.TemporaryDirectory() as temp:
            no_cache = self.release("production", "launcher.zip",
                                    COD2_WINDOWS_SIGNING_SETTINGS=str(write_settings(temp)))
            self.assertEqual(no_cache.returncode, 2)
            self.assertIn("COD2_WINDOWS_TOOL_CACHE", no_cache.stderr)
            missing = self.release("production", "launcher.zip", COD2_WINDOWS_TOOL_CACHE=temp,
                                   COD2_WINDOWS_ENGINE_DEPS=temp,
                                   COD2_WINDOWS_SIGNING_SETTINGS=str(Path(temp) / "absent.json"))
            self.assertEqual(missing.returncode, 1)
            self.assertIn("settings file is missing", missing.stderr)
            self.assertNotIn("output in", missing.stdout)

    def test_the_release_builder_names_its_modes(self):
        import release
        with self.assertRaisesRegex(ValueError, "layout, test .lab signer. or production"):
            release.main("azure")


class SigningServiceTests(unittest.TestCase):
    def serve(self, folder, requests, limit=10, returncode=0):
        queue = Path(folder) / "queue"
        queue.mkdir()
        for number, paths in enumerate(requests, 1):
            (queue / f"{number:05d}.request").write_text(json.dumps(paths))
        calls = []

        def run(command, env, **_):
            calls.append((command, env))
            return SimpleNamespace(returncode=returncode, stdout=f"signed with {TOKEN} as sample-account\n",
                                   stderr="")

        with mock.patch.object(sign_service.time, "sleep", lambda _: (queue / "stop").touch()):
            used = sign_service.serve(queue, Path("jsign.jar"), SETTINGS, TOKEN, limit, Path(folder),
                                      run=run)
        results = [json.loads((queue / f"{n:05d}.result").read_text()) for n in range(1, len(requests) + 1)]
        return used, calls, results

    def test_signs_named_files_with_the_token_in_jsign_only(self):
        with tempfile.TemporaryDirectory() as temp:
            program = Path(temp) / "a.exe"
            program.write_bytes(b"MZ")
            uninstaller = Path(temp) / "uninst-7.1.1-0.e64"
            uninstaller.write_bytes(b"MZ")
            used, calls, results = self.serve(temp, [[str(program), str(uninstaller)]])
            self.assertEqual(used, 2)
            command, env = calls[0]
            self.assertEqual(env["COD2_SIGN_TOKEN"], TOKEN)
            self.assertNotIn(TOKEN, " ".join(command))
            self.assertIn("env:COD2_SIGN_TOKEN", command)
            self.assertIn("sample-account/sample-profile", command)
            self.assertTrue(results[0]["ok"])
            self.assertNotIn(TOKEN, results[0]["output"])
            self.assertNotIn("sample-account", results[0]["output"])

    def test_refuses_files_it_should_not_sign_and_keeps_to_its_limit(self):
        with tempfile.TemporaryDirectory() as temp, tempfile.TemporaryDirectory() as elsewhere:
            inside = Path(temp) / "a.dll"
            inside.write_bytes(b"MZ")
            text = Path(temp) / "notes.txt"
            text.write_text("x")
            outside = Path(elsewhere) / "b.exe"
            outside.write_bytes(b"MZ")
            used, calls, results = self.serve(
                temp, [[str(outside)], [str(text)], ["relative.exe"], [str(inside), str(inside)]], limit=1)
            self.assertEqual((used, calls), (0, []))
            self.assertEqual([result["ok"] for result in results], [False] * 4)
            self.assertIn("at most 1 signatures", results[3]["output"])


def fields(organization, name="Sample Publisher", usages=(signature_fields.OID_CODE_SIGNING,)):
    signer = SimpleNamespace(organization=organization, common_name=name, issuer=(), usages=usages)
    record = SimpleNamespace(signer=signer)
    record.identity = signature_fields.Fields.identity.fget(record)
    return record


class OneSignerTests(unittest.TestCase):
    expected = staticmethod(production_identity("Sample Publisher Ltd"))

    def test_one_expected_signer_passes(self):
        records = {"a.exe": fields("Sample Publisher Ltd"), "b.cat": fields("Sample Publisher Ltd")}
        identity = signature_fields.one_identity(records, self.expected)
        self.assertEqual(identity[0], "Sample Publisher Ltd")

    def test_a_lab_signature_among_real_ones_is_refused(self):
        records = {"a.exe": fields("Sample Publisher Ltd"),
                   "launcher/b.dll": fields(None, "CoD2 Unbound Package Test code")}
        with self.assertRaisesRegex(signature_fields.SignatureError, "mixed signers .* 2 identities"):
            signature_fields.one_identity(records, self.expected)

    def test_a_package_wholly_lab_signed_is_not_production(self):
        records = {"a.exe": fields(None, "CoD2 Unbound Package Test code")}
        with self.assertRaisesRegex(signature_fields.SignatureError, "not the expected one"):
            signature_fields.one_identity(records, self.expected)

    def test_code_signing_usage_is_required(self):
        self.assertFalse(self.expected(fields("Sample Publisher Ltd", usages=()).identity))


@unittest.skipUnless(shutil.which("openssl"), "needs openssl")
class SignatureFieldTests(unittest.TestCase):
    def openssl(self, folder, *args):
        subprocess.run(["openssl", *args], cwd=folder, check=True, capture_output=True)

    def test_a_cms_signature_is_verified_and_a_change_is_caught(self):
        with tempfile.TemporaryDirectory() as temp:
            self.openssl(temp, "req", "-new", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2",
                         "-subj", "/O=Sample Publisher Ltd/CN=Sample Publisher",
                         "-addext", "extendedKeyUsage=codeSigning", "-keyout", "key.pem", "-out", "cert.pem")
            Path(temp, "data.bin").write_bytes(b"signed content")
            try:
                self.openssl(temp, "cms", "-sign", "-binary", "-nodetach", "-md", "sha256", "-outform", "DER",
                             "-signer", "cert.pem", "-inkey", "key.pem", "-in", "data.bin", "-out", "sig.der")
            except subprocess.CalledProcessError:
                self.skipTest("this openssl cannot write CMS")
            blob = Path(temp, "sig.der").read_bytes()
            signed = signature_fields.signed_data(signature_fields.parse(blob))
            self.assertEqual(signed.content.value, b"signed content")
            self.assertEqual(signed.signer.organization, "Sample Publisher Ltd")
            self.assertIn(signature_fields.OID_CODE_SIGNING, signed.signer.usages)
            changed = blob.replace(b"signed content", b"signed CONTENT")
            with self.assertRaisesRegex(signature_fields.SignatureError, "digest does not match"):
                signature_fields.signed_data(signature_fields.parse(changed))

    def test_catalog_members_are_read_back(self):
        from catalog import make_catalog
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "engine").mkdir()
            first, second = root / "engine/a.exe", root / "b.dll"
            first.write_bytes(b"one")
            second.write_bytes(b"two")
            catalog = root / "payload.cat"
            make_catalog([first, second], root, catalog, root)
            info = signature_fields.parse(catalog.read_bytes()).children()
            signed = info[1].children()[0].children()
            ctl = signed[2].children()[1].children()[0]
            import hashlib
            self.assertEqual(signature_fields.catalog_members(ctl), tuple(sorted(
                (name, hashlib.sha256(data).hexdigest())
                for name, data in (("engine/a.exe", b"one"), ("b.dll", b"two")))))


if __name__ == "__main__":
    unittest.main()
