#!/usr/bin/env python3
"""tools/macos/game_window.py without a game: the log check, the choice by name, the owner's folder.

    python3 tools/macos/test_game_window.py -v
"""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from tools.macos import game_window  # noqa: E402

CACHE_LINE = 'CoD2 Unbound: verified 834 shader/constant files with SHA-256.\n'
GENERIC_LINE = 'Using generic shaders: approximate shaders were chosen; lighting, sky and water differ\n'
SETUP_LINE = 'CoD2 Unbound: no verified original shaders; using approximate shaders (lighting and sky will differ).\n'
REFUSAL = 'CoD2 Unbound: not starting: no shader cache is named, so this game would draw with approximate shaders.\n'


class GameWindowTest(unittest.TestCase):
    def setUp(self):
        self.scratch = Path(tempfile.mkdtemp(prefix='game-window-test-'))

    def tearDown(self):
        subprocess.run(['/bin/rm', '-r', str(self.scratch)], check=False)

    def original(self, name='run'):
        return game_window.Shaders(self.scratch / name, self.scratch / 'home/shaders', False)

    def test_original_run_fails_on_approximate_lines(self):
        for line in (GENERIC_LINE, SETUP_LINE):
            shaders = self.original()
            shaders.output.mkdir(exist_ok=True)
            with self.assertRaises(game_window.ShaderError):
                shaders.check(text='--- Common Initialization Complete ---\n' + line)
        self.assertIn('FAILED, approximate shaders drew', shaders.record.read_text())

    def test_original_run_passes_and_is_recorded(self):
        shaders = self.original()
        shaders.output.mkdir()
        log = shaders.output / 'console.log'
        log.write_text(CACHE_LINE + '--- Common Initialization Complete ---\n')
        shaders.check(log)
        self.assertIn(f'log={log}: checked, no approximate-shader line', shaders.record.read_text())

    def test_refusal_fails_every_run(self):
        for approximate in (False, True):
            shaders = game_window.Shaders(self.scratch / 'approximate-run', None, approximate)
            shaders.output.mkdir(exist_ok=True)
            with self.assertRaises(game_window.ShaderError):
                shaders.check(text=REFUSAL)

    def test_approximate_by_name_only(self):
        with self.assertRaises(game_window.ShaderError):
            game_window.prepare(self.scratch / 'menu-run', approximate=True)
        shaders = game_window.prepare(self.scratch / 'menu-approximate', approximate=True)
        self.assertIn('shaders=approximate', shaders.record.read_text())
        shaders.check(text=GENERIC_LINE)
        env = shaders.apply({game_window.CACHE_VARIABLE: '/somewhere'})
        self.assertEqual(env, {game_window.APPROXIMATE_VARIABLE: '1'})
        self.assertTrue(game_window.read(shaders.output).approximate)

    def test_original_environment_drops_the_approximate_choice(self):
        env = self.original().apply({game_window.APPROXIMATE_VARIABLE: '1'})
        self.assertEqual(env, {game_window.CACHE_VARIABLE: str(self.scratch / 'home/shaders')})

    def test_owner_app_folder_is_refused(self):
        owner = game_window.owner_home() / 'Library/Application Support/CoD2 Unbound/shaders'
        with self.assertRaises(game_window.ShaderError):
            game_window.check_private(owner)
        with self.assertRaises(game_window.ShaderError):
            game_window.prepare(self.scratch / 'run', environ={game_window.CACHE_VARIABLE: str(owner),
                                                               'COD2_SHADER_HOME': str(self.scratch / 'home')})
        with self.assertRaises(game_window.ShaderError):
            game_window.private_home({'COD2_SHADER_HOME': str(owner.parent)})

    def test_repository_is_refused(self):
        with self.assertRaises(game_window.ShaderError):
            game_window.private_home({'COD2_SHADER_HOME': str(ROOT / 'output/shader-home')})

    def test_no_cache_and_nothing_to_build_from(self):
        with self.assertRaises(game_window.ShaderError):
            game_window.prepare(self.scratch / 'run', environ={'COD2_SHADER_HOME': str(self.scratch / 'home')})

    def test_named_cache_is_used_as_given(self):
        cache = self.scratch / 'made-up cache'
        environ = {game_window.CACHE_VARIABLE: str(cache), 'COD2_SHADER_HOME': str(self.scratch / 'home')}
        with self.assertRaises(game_window.ShaderError):
            game_window.prepare(self.scratch / 'run', environ=environ)
        cache.mkdir()
        shaders = game_window.prepare(self.scratch / 'run', environ=environ)
        self.assertEqual(shaders.cache, cache.resolve())
        self.assertIn('used as given', shaders.record.read_text())

    def test_failure_is_one_line(self):
        script = (f'import sys; sys.path.insert(0, {str(ROOT)!r}); from tools.macos import game_window; '
                  f'game_window.prepare({str(self.scratch / "run")!r}, environ={{"COD2_SHADER_HOME": {str(self.scratch / "home")!r}}})')
        result = subprocess.run([sys.executable, '-B', '-c', script], capture_output=True, text=True)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(len(result.stderr.strip().splitlines()), 1, result.stderr)
        self.assertTrue(result.stderr.startswith('FAIL: shaders: no verified shader cache'), result.stderr)

    def test_shell_helper(self):
        output = self.scratch / 'shell-approximate'
        script = (f'. {ROOT}/tools/macos/game-window.sh && COD2_SHADERS=approximate game_window_shaders {output} >/dev/null '
                  f'&& printf "%s|%s" "${{COD2_MAC_APPROXIMATE_SHADERS:-}}" "${{COD2_MAC_SHADER_CACHE:-unset}}"')
        result = subprocess.run(['bash', '-c', script], capture_output=True, text=True,
                                env=dict(os.environ, COD2_MAC_SHADER_CACHE='/somewhere'))
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, '1|unset')
        log = self.scratch / 'console.log'
        log.write_text(REFUSAL)
        checked = subprocess.run(['bash', '-c', f'. {ROOT}/tools/macos/game-window.sh && game_window_check {output} {log}'],
                                 capture_output=True, text=True)
        self.assertEqual(checked.returncode, 1)
        self.assertIn('refused to start', checked.stderr)


if __name__ == '__main__':
    unittest.main()
