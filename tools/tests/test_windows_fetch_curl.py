"""Exercise the libcurl cache lifecycle without downloading or cross-compiling."""

from pathlib import Path
import os
import subprocess
import tempfile
import unittest

FETCH = Path(__file__).resolve().parents[1] / "windows" / "fetch-curl.sh"
X64 = "x86_64-w64-mingw32"
X86 = "i686-w64-mingw32"


class FetchCurlTests(unittest.TestCase):
    def setUp(self):
        self.scratch = Path(self.enterContext(tempfile.TemporaryDirectory())).resolve()
        self.cache = self.scratch / "custom cache"
        self.cache.mkdir()
        self.unrelated = self.cache / "keep-me"
        self.unrelated.write_text("unrelated files")
        self.commands = self.scratch / "commands"
        self.commands.mkdir()
        self.stub("curl", """
            test "${TEST_CURL_FAILURE:-0}" = 0 || exit 1
            touch "$3"
        """)
        self.stub("sha256sum", "cat >/dev/null")
        self.stub("tar", """
            archive=${2##*/}
            source="$4/${archive%.tar.gz}"
            mkdir -p "$source"
            printf 'fixture licence\n' > "$source/COPYING"
        """)
        self.stub("cmake", """
            case "$1" in
                -E)
                    shift 2
                    if [ "${TEST_RENAME_FAILURE:-0}" = 1 ] && [ "${1##*/}" = new ]; then exit 1; fi
                    mv "$@"
                    ;;
                -S)
                    for arg do
                        case "$arg" in
                            -DCMAKE_INSTALL_PREFIX=*) printf '%s' "${arg#*=}" > "$4.prefix" ;;
                        esac
                    done
                    ;;
                --build) test "${TEST_BUILD_FAILURE:-0}" = 0 ;;
                --install)
                    install=$(cat "$2.prefix")
                    mkdir -p "$install/lib" "$install/include/curl"
                    touch "$install/lib/libcurl.a" "$install/include/curl/curl.h"
                    ;;
                *) exit 2 ;;
            esac
        """)

    def stub(self, name, script):
        command = self.commands / name
        command.write_text("#!/bin/sh\nset -eu\n" + script)
        command.chmod(0o755)

    def fetch(self, target, **env):
        return subprocess.run(
            ["sh", FETCH, self.cache, "toolchain.cmake", target],
            capture_output=True, text=True,
            env={**os.environ, "PATH": f"{self.commands}:{os.environ['PATH']}", **env},
        )

    def test_failed_download_keeps_custom_cache(self):
        result = self.fetch(X64, TEST_CURL_FAILURE="1")
        self.assertNotEqual(result.returncode, 0)
        self.assertTrue(self.unrelated.is_file(), "a failed download must preserve the caller's folder")
        self.assertEqual(list(self.cache.iterdir()), [self.unrelated])

    def test_stage_reuse_and_target_isolation(self):
        first = self.fetch(X64)
        self.assertEqual(first.returncode, 0, first.stderr)
        x64 = Path(first.stdout.strip())
        self.assertEqual(x64.parent, self.cache)
        self.assertTrue(x64.name.endswith(X64))
        self.assertTrue((x64 / "install/lib/libcurl.a").is_file())
        self.assertEqual((x64 / "COPYING").read_text(), "fixture licence\n")
        markers = list(x64.glob(".complete-*"))
        self.assertEqual(len(markers), 1)
        self.assertIn(markers[0].name.removeprefix(".complete-"), x64.name)
        self.assertEqual(self.fetch(X64, TEST_CURL_FAILURE="1").stdout.strip(), str(x64))

        second = self.fetch(X86)
        self.assertEqual(second.returncode, 0, second.stderr)
        x86 = Path(second.stdout.strip())
        self.assertEqual(x86.parent, self.cache)
        self.assertTrue(x86.name.endswith(X86))
        self.assertTrue((x86 / "install/lib/libcurl.a").is_file())

        markers[0].unlink()
        prior = x64 / "prior"
        prior.touch()
        self.assertNotEqual(self.fetch(X64, TEST_BUILD_FAILURE="1").returncode, 0)
        self.assertTrue(prior.is_file(), "the previous tree stays in place through a failed build")
        self.assertNotEqual(self.fetch(X64, TEST_RENAME_FAILURE="1").returncode, 0)
        self.assertTrue(prior.is_file(), "a failed final rename restores the previous tree")
        self.assertEqual(self.fetch(X64).returncode, 0)
        self.assertTrue(markers[0].is_file())
        self.assertFalse(prior.exists())
        self.assertEqual(set(self.cache.iterdir()), {self.unrelated, x64, x86})


if __name__ == "__main__":
    unittest.main()
