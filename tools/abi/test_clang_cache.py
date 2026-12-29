"""Run both checkers twice, then change real compiler inputs under the cache."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent


class CacheTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix='audit test ')
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve() / 'src'
        self.root.mkdir()
        self.scripts = self.root.parent / 'tools/abi'
        self.scripts.mkdir(parents=True)
        for script in ('audit.py', 'astdump_strict.py', 'clang_cache.py', '../worker_limit.py'):
            shutil.copyfile(HERE / script, self.scripts / script)
        self.cache = self.root / 'cache'
        self.db = self.root / 'commands.json'
        self.header = self.root / 'values.inc'
        self.header.write_text('extern void sink(float);\n')
        self.rows = []
        for name, body in [('definition.c', 'void sink(float x) {}'),
                           ('caller.c', '#include "values.inc"\nvoid f(float v) { sink(v); }')]:
            path = self.root / name
            path.write_text(body)
            self.rows.append(dict(directory=str(self.root), file=str(path), arguments=['clang', '-c', str(path)]))
        self.db.write_text(json.dumps(self.rows))

    def check(self, script, code, message=''):
        args = [sys.executable, '-B', str(self.scripts / script), str(self.db), '--jobs', '2']
        if script == 'audit.py':
            args.extend(['--output', str(self.root / 'report.json')])
        run = subprocess.run(args, env=dict(os.environ, COD2_TEST_JOBS='1', COD2_ABI_CACHE=str(self.cache)),
                             capture_output=True, text=True)
        self.assertEqual(run.returncode, code, run.stdout + run.stderr)
        self.assertIn(message, run.stdout + run.stderr)

    def test_nested_include_invalidates_a_warm_hit(self):
        self.check('audit.py', 0)
        files = {f: f.stat().st_mtime_ns for f in self.cache.glob('*.json')}
        self.assertEqual(len(files), 2)
        self.check('audit.py', 0)
        self.assertEqual(files, {f: f.stat().st_mtime_ns for f in self.cache.glob('*.json')})
        self.header.write_text('extern void sink(int);\n')
        self.check('audit.py', 1, '1 new')
        self.check('audit.py', 1, '1 new')

    def test_include_and_flags_in_conversion_check(self):
        self.header.write_text('extern void sink(float);\n#ifdef BAD\nint g(int x) { return *(float *)&x; }\n#endif\n')
        self.check('astdump_strict.py', 0)
        self.rows[1]['arguments'].append('-DBAD')
        self.db.write_text(json.dumps(self.rows))
        self.check('astdump_strict.py', 1, '1 violations')
        self.check('astdump_strict.py', 1, '1 violations')
        self.header.write_text('#error must fail\n')
        self.check('astdump_strict.py', 1, 'Clang AST failed')

    def test_empty_database_is_never_success(self):
        self.db.write_text('[]')
        for script in ('audit.py', 'astdump_strict.py'):
            self.check(script, 2, 'no matching')

    def test_repeat_despite_output_directory_change(self):
        self.check('audit.py', 0)
        files = list(self.cache.glob('*.json'))
        self.assertEqual(len(files), 2)
        self.rows[1]['arguments'].extend(['-o', 'different.o'])
        self.db.write_text(json.dumps(self.rows))
        self.check('audit.py', 0)
        self.assertEqual(set(files), set(self.cache.glob('*.json')))


if __name__ == '__main__':
    unittest.main()
