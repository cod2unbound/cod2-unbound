"""A reviewed browser change must still expose unrelated and native changes."""
from contextlib import redirect_stdout
import importlib.util
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

CHECKER = Path(__file__).resolve().parents[2] / 'tests/fixes13/legacy.py'
spec = importlib.util.spec_from_file_location('legacy_source_check', CHECKER)
legacy = importlib.util.module_from_spec(spec)
spec.loader.exec_module(legacy)


class BrowserSourceReviewTest(unittest.TestCase):
    def test_hosted_paths_without_platform_includes(self):
        source = """#include "cod2_platform.h"
#if COD2_HOSTED
int host_callback;
#endif
COD2_HOST_VISIBLE void local_helper(void);
"""
        configs = dict(legacy.guards.CONFIGURATIONS)
        configs['wasm-cod2x'] = configs['wasm'] + ['COD2_CODX=1']
        for name, variant, (body,) in legacy.projections([source], True, configs):
            with self.subTest(configuration=name, patch=variant):
                if name in ('wasm', 'wasm-cod2x'):
                    self.assertEqual(body, 'int host_callback; void local_helper(void);')
                else:
                    self.assertEqual(body, 'static void local_helper(void);')

    def test_trace_macros_write_their_line(self):
        """Without the port they are no change: port_debug.h gives them the same meaning there."""
        plain = 'void f(void) { trace("[cnx] hi"); if (1) trace("menu"); }'
        guarded = """#include "PC/qcommon/port_debug.h"
void f(void) { COD2_NATIVE_TRACE_ONLY(trace("[cnx] hi");) if (COD2_NATIVE_TRACE_ENABLED()) trace("menu"); }"""
        for name, variant, (before, after) in legacy.projections(
                [plain, guarded], True, legacy.guards.CONFIGURATIONS):
            if name != 'linux-x86_64-port-on':
                with self.subTest(configuration=name, patch=variant):
                    self.assertEqual(before, after)
        header = CHECKER.parents[2] / 'src/PC/qcommon/port_debug.h'
        real = subprocess.run(['clang', '-E', '-P', '-undef', '-xc', '-include', str(header), '-'], text=True,
                              input=guarded.split('\n')[1], capture_output=True, check=True).stdout
        self.assertEqual(' '.join(real.split()),
                         'void f(void) { do { trace("[cnx] hi"); } while (0); if (1) trace("menu"); }')

    def test_scoped_review(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(legacy, 'ROOT', Path(tmp)):
            root = Path(tmp)
            src = root / 'src'
            src.mkdir()
            caller, header = src / 'caller.c', src / 'shared.h'
            caller.write_text('int old_value;\n')
            header.write_text('int declaration;\n')

            def git(*args):
                return subprocess.check_output(
                    ['git', '-c', 'user.name=Test', '-c', 'user.email=test@example.invalid',
                     '-c', 'commit.gpgsign=false', *args], cwd=root, text=True).strip()

            git('init', '-q', '-b', 'main')
            git('add', 'src')
            git('commit', '-qm', 'base')
            base = git('rev-parse', 'HEAD')
            git('checkout', '-qb', 'browser')
            # Deliberately include a native edit in the reviewed file.
            revised = '#ifdef __EMSCRIPTEN__\nint browser_value;\n#else\nint native_edit;\n#endif\n'
            caller.write_text(revised)
            git('commit', '-qam', 'review')
            ref = git('rev-parse', 'HEAD')
            catalog = root / legacy.CATALOG
            catalog.parent.mkdir(parents=True)
            data = dict(upstream=legacy.UPSTREAM, reviewed=base, entries=[], wasm_source_reviews=[
                dict(label='fixture', base=base, reviewed=ref, dependencies=['src/shared.h'],
                     sources=['src/caller.c'])])
            catalog.write_text('```json\n' + json.dumps(data) + '\n```\n')

            def check():
                output = io.StringIO()
                with patch.object(sys, 'argv', [str(CHECKER), '--base', 'main']), redirect_stdout(output):
                    self.assertTrue(legacy.main())
                return output.getvalue()

            result = check()
            self.assertIn('8 mismatches', result)
            self.assertIn('src/caller.c (4 browser comparisons)', result)
            caller.write_text(revised + '#include "other.h"\n')
            self.assertIn('12 mismatches', check())
            self.assertFalse(legacy.matches_review(base, 'src/caller.c', base=ref))
            caller.write_text(revised)
            header.write_text('int changed_declaration;\n')
            result = check()
            self.assertIn('changed dependencies: src/shared.h', result)
            self.assertIn('src/caller.c wasm-cod2x 1', result)
            self.assertNotIn('(4 browser comparisons)', result)


class BrowserPartsTest(unittest.TestCase):
    """A shared file includes its browser half from src/web; the projections drop that line."""

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        replaced = patch.object(legacy, 'ROOT', self.root)
        replaced.start()
        self.addCleanup(replaced.stop)
        legacy.source_files.cache_clear()
        self.addCleanup(legacy.source_files.cache_clear)
        self.git('init', '-q', '-b', 'main')
        self.write('caller.c', 'int value;\n')
        self.write('listed.c', 'int listed;\n')
        self.base = self.commit()
        self.git('checkout', '-qb', 'browser')

    def git(self, *args):
        return subprocess.check_output(
            ['git', '-c', 'user.name=Test', '-c', 'user.email=test@example.invalid',
             '-c', 'commit.gpgsign=false', *args], cwd=self.root, text=True).strip()

    def write(self, name, text):
        path = self.root / 'src' / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)

    def commit(self):
        self.git('add', 'src')
        self.git('commit', '-qm', 'step')
        return self.git('rev-parse', 'HEAD')

    def catalog(self, *, reviewed, upstream=None, entries=(), reviews=()):
        upstream = upstream or '0' * 40
        path = self.root / legacy.CATALOG
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text('```json\n' + json.dumps(dict(
            upstream=upstream, reviewed=reviewed, wasm_source_reviews=list(reviews),
            entries=[dict(id=label, source=source) for label, source in entries])) + '\n```\n')
        return upstream

    def check(self, upstream, *args):
        output = io.StringIO()
        with patch.object(legacy, 'UPSTREAM', upstream), \
                patch.dict(legacy.read_catalog.__globals__, UPSTREAM=upstream), \
                patch.object(sys, 'argv', [str(CHECKER), *args]), redirect_stdout(output):
            failed = legacy.main()
        return failed, output.getvalue()

    def add_parts(self):
        """caller.c gains one browser file, which includes a second one."""
        self.write('caller.c', '#if COD2_HOSTED\n#include "caller/01.inc"\n#endif\nint value;\n')
        self.write('web/seams/caller/01.inc', '#include "web/helper.h"\nint first;\n')
        self.write('web/helper.h', 'int second;\n')
        return self.commit()

    def test_part_of_a_review(self):
        ref = self.add_parts()
        upstream = self.catalog(reviewed=self.base, reviews=[dict(
            label='fixture', base=self.base, reviewed=ref, dependencies=[], sources=['src/caller.c'])])
        self.assertEqual(self.check(upstream, '--base', 'main')[0], False)
        for part in ('web/seams/caller/01.inc', 'web/helper.h'):
            with self.subTest(part=part):
                kept = (self.root / 'src' / part).read_text()
                self.write(part, kept + 'int added;\n')
                failed, output = self.check(upstream, '--base', 'main')
                self.assertTrue(failed)
                self.assertIn(f'changed browser files: src/{part}', output)
                self.write(part, kept)

    def test_part_without_a_review(self):
        self.add_parts()
        upstream = self.catalog(reviewed=self.base)
        failed, output = self.check(upstream, '--base', 'main')
        self.assertTrue(failed)
        self.assertIn('src/caller.c unreviewed browser file src/web/seams/caller/01.inc', output)

    def test_part_of_a_listed_file(self):
        ref = self.add_parts()
        upstream = self.catalog(reviewed=ref, entries=[('fixture', 'src/caller.c')])
        self.assertEqual(self.check(upstream, '--base', 'main')[0], False)
        self.write('web/helper.h', 'int changed;\n')
        failed, output = self.check(upstream, '--base', 'main')
        self.assertTrue(failed)
        self.assertIn('src/caller.c changed browser file src/web/helper.h', output)

    def test_new_part_of_a_listed_file(self):
        """The include line itself shows in no projection, so the new file has to be named."""
        self.write('listed.c', 'int corrected;\n')
        ref = self.commit()
        upstream = self.catalog(reviewed=ref, entries=[('fixture', 'src/listed.c')])
        self.assertEqual(self.check(upstream, '--base', 'main')[0], False)
        self.write('listed.c', '#if COD2_HOSTED\n#include "listed/01.inc"\n#endif\nint corrected;\n')
        self.write('web/seams/listed/01.inc', '#include "web/helper.h"\nint added;\n')
        self.write('web/helper.h', 'int second;\n')
        failed, output = self.check(upstream, '--base', 'main')
        self.assertTrue(failed)
        for part in ('web/seams/listed/01.inc', 'web/helper.h'):
            self.assertIn(f'src/listed.c changed browser file src/{part}', output)
        # Once it is reviewed, it counts as any other.
        upstream = self.catalog(reviewed=self.commit(), entries=[('fixture', 'src/listed.c')])
        legacy.source_files.cache_clear()
        failed, output = self.check(upstream, '--base', 'main')
        self.assertFalse(failed, output)

    def test_listed_file_the_original_lacks(self):
        self.write('listed.c', 'int corrected;\n')
        self.write('own.c', 'int own;\n')
        ref = self.commit()
        self.catalog(upstream=self.base, reviewed=ref,
                     entries=[('fixture', 'src/listed.c'), ('added', 'src/own.c')])
        failed, output = self.check(self.base, '--base', self.base)
        self.assertFalse(failed, output)
        self.assertIn('skipped added: src/own.c is not in the original source', output)
        for name in ('own.c', 'listed.c'):
            with self.subTest(missing=name):
                kept = (self.root / 'src' / name).read_text()
                (self.root / 'src' / name).unlink()
                failed, output = self.check(self.base, '--base', self.base)
                self.assertTrue(failed)
                self.assertIn(f'src/{name} source removed', output)
                self.write(name, kept)
