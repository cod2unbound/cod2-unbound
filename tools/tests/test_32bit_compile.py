"""The 32-bit compile check sees what the text comparison can't: a missing header, an unknown macro."""
import importlib.util
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('compile32', ROOT / 'tools/ci/check-32bit-compile.py')
compile32 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(compile32)
TRACE = 'void work(void);\nvoid f(void) { COD2_NATIVE_TRACE_ONLY(work();) }\n'
HEADER = '#include "PC/qcommon/port_debug.h"\n'


class CompileTest(unittest.TestCase):
    def broken(self, text, known=()):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for name in ('src/imports/libc.h', 'src/PC/qcommon/port_debug.h'):
                (root / name).parent.mkdir(parents=True, exist_ok=True)
                (root / name).write_text((ROOT / name).read_text())
            (root / 'src/a.c').write_text(text)
            failed, stale = compile32.check(root, ['src/a.c'], dict(known))
            return [version for _, version, _ in failed], stale

    def test_macro_without_its_header(self):
        both = list(compile32.VERSIONS)
        self.assertEqual(self.broken(HEADER + TRACE), ([], []))
        self.assertEqual(self.broken(TRACE), (both, []))
        self.assertEqual(self.broken('#if defined(COD2_X64)\n' + HEADER + '#endif\n' + TRACE), (both, []))
        self.assertEqual(self.broken('void f(void) { if (COD2_NATIVE_TRACE_ENABLED()) return; }\n'), (both, []))

    def test_target_integer_widths(self):
        headers = '#include <stdint.h>\n#include <limits.h>\n'
        widths = 'typedef char word_size[sizeof(uintptr_t) == 4 && UINT_MAX == UINT32_MAX ? 1 : -1];\n'
        self.assertEqual(self.broken(headers + widths), ([], []))

    def test_browser_function(self):
        self.assertEqual(self.broken('void f(void) { Web_KeepGoodbye(); }\n')[0], list(compile32.VERSIONS))
        self.assertEqual(self.broken('void f(void) { SV_Frame(); }\n')[0], [], 'the original calls many so')

    def test_one_version_only(self):
        self.assertEqual(self.broken('#ifdef COD2_PATCH_10\nbroken\n#endif\nint a;\n')[0], ['1.0'])

    def test_known_errors(self):
        known = {'src/a.c': ("unknown type name 'broken'", 'a reason')}
        self.assertEqual(self.broken('broken a;\n', known), ([], []))
        self.assertEqual(self.broken('broken a;\nother b;\n', known)[0], list(compile32.VERSIONS))
        self.assertEqual(self.broken('int a;\n', known), ([], ['src/a.c']))

    def test_only_the_five_reviewed_layout_checks_are_known(self):
        path = 'src/PC/game_mp/g_main_mp.c'
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / path).parent.mkdir(parents=True)
            (root / 'src/imports').mkdir()
            (root / 'src/imports/libc.h').write_text('')
            source = (ROOT / path).read_text()
            start = source.index('COD2_ASSERT_FIELD(struct bgs_t, anim_user,')
            end = source.index(';', source.index('COD2_ASSERT_FIELD(struct bgs_t, AllocXAnim,')) + 1
            header = ('#define GLUE_(a,b) a##b\n#define GLUE(a,b) GLUE_(a,b)\n'
                      '#define COD2_ASSERT_FIELD(t,f,o) typedef char GLUE(cod2_off_assert_,__LINE__)[-1]\n')
            body = header + source[start:end] + '\n'
            (root / path).write_text(body)
            self.assertEqual(compile32.check(root, [path]), ([], []))
            for bad in [body + 'COD2_ASSERT_FIELD(struct bgs_t, extra, 1);\n',
                        body.replace('740328', '740324')]:
                (root / path).write_text(bad)
                failed, _ = compile32.check(root, [path])
                self.assertEqual([version for _, version, _ in failed], list(compile32.VERSIONS))
                self.assertTrue(all(len(errors) == 1 for _, _, errors in failed))


if __name__ == '__main__':
    unittest.main()
