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
