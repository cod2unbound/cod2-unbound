"""Ubuntu baseline for every ELF in a staged Linux installation."""

from pathlib import Path
import runpy
import unittest


CHECK = Path(__file__).resolve().parents[2] / 'scripts/linux/check-abi.py'


class PackageABI(unittest.TestCase):
    def setUp(self):
        self.inspect = runpy.run_path(str(CHECK))['requirements']

    def test_requirements_not_definitions(self):
        info = """
 0x0000000000000001 (NEEDED) Shared library: [libc.so.6]
Version definition section '.gnu.version_d' contains 1 entry:
  0x0000: Rev: 1  Flags: none  Index: 3  Cnt: 1  Name: GLIBCXX_3.4.99
Version needs section '.gnu.version_r' contains 2 entries:
  0x0010: Name: GLIBC_2.9  Flags: none  Version: 3
  0x0020: Name: GLIBC_2.39  Flags: none  Version: 2
  0x0030: Name: GLIBCXX_3.4.33  Flags: none  Version: 4
  0x0040: Name: CXXABI_1.3.15  Flags: none  Version: 5
"""
        libs, needs = self.inspect(info)
        self.assertEqual(libs, ['libc.so.6'])
        self.assertEqual(needs, {'GLIBC': (2, 39), 'GLIBCXX': (3, 4, 33), 'CXXABI': (1, 3, 15)})

    def test_reject_newer_dependency(self):
        for version in ('GLIBC_2.40', 'GLIBCXX_3.4.34', 'CXXABI_1.3.16'):
            with self.subTest(version=version), self.assertRaisesRegex(ValueError, version):
                self.inspect(f"Version needs section '.gnu.version_r' contains 1 entry:\n  0x0010: Name: {version}  Flags: none")

    def test_static_runtime(self):
        self.assertEqual(self.inspect('No version information found in this file.'), ([], {}))
