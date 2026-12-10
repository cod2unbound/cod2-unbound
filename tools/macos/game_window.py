#!/usr/bin/env python3
"""The one way a test tool starts a Mac game window: with the shaders it means.

A game started straight from a build, with no shader cache named, would draw with
approximate shaders: a plausible picture that is not the game players see. Since
issue 828 the engine refuses such a start unless approximate shaders were chosen.
This helper gives every tool the original shaders by default:

* It uses the cache the caller names in COD2_MAC_SHADER_CACHE as given (a test with a
  stand-in engine names a made-up folder); otherwise it finds, or builds, a shader cache in a private home the way the released app
  does on first start (its own setup code, tools/macos/prepare_shaders.m), from the
  game's HLSL with cod2-shadergen or from a Mac 1.3 executable. The home is
  $COD2_SHADER_HOME, by default cod2-unbound-shader-home in the account's temporary
  folder ($TMPDIR): outside the repository, as game-derived files must be, and never
  the owner's own ~/Library/Application Support/CoD2 Unbound. Building takes seconds.
* It writes shaders.txt into the run's output folder: which shaders, which cache.
* After the run it reads the log. If approximate shaders drew although the original
  ones were asked for, the run fails and does not count.

A run that wants approximate shaders says so by name (approximate=True, --approximate,
or COD2_SHADERS=approximate in the shell helper), and its output folder must have
"approximate" in its path, so that nothing it produces is taken for the product.

Python:
    sys.path.insert(0, str(ROOT)); from tools.macos import game_window
    shaders = game_window.prepare(output, data=game, binary=engine)
    shaders.apply(env)            # COD2_MAC_SHADER_CACHE, or the approximate choice
    ...start the game, write its log...
    shaders.check(log)            # raises ShaderError on approximate shaders

Shell: tools/macos/game-window.sh (game_window_shaders, game_window_check).

Command line:
    game_window.py prepare --output DIR [--data GAME] [--binary ENGINE] [--shadergen PATH] [--approximate]
        prints the shell lines that set the environment
    game_window.py check --output DIR LOG...
"""
import argparse
import os
import pwd
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CACHE_VARIABLE = 'COD2_MAC_SHADER_CACHE'
APPROXIMATE_VARIABLE = 'COD2_MAC_APPROXIMATE_SHADERS'
# Lines the engine and the app's setup print when approximate shaders draw.
APPROXIMATE_LINES = ('Using generic shaders', 'using approximate shaders')
# The engine's refusal (src/platform/macos_shader_choice.h).
REFUSAL_LINE = 'not starting: no shader cache is named'
RECORD = 'shaders.txt'
# The app's folders in the owner's own home: never a tool's cache.
APP_FOLDERS = ('CoD2 Unbound', 'CoD2x Native', 'CoD2 Silicon')
APP_CACHE = Path('Library/Application Support/CoD2 Unbound/shaders')
TOOL_SOURCES = (ROOT / 'tools/macos/prepare_shaders.m', ROOT / 'src/platform/cod2x_native_shaders.m',
                ROOT / 'src/platform/cod2x_native_shaders.h')


class ShaderError(SystemExit):
    """The shaders a run asked for cannot be had, or its log shows the wrong ones.

    A SystemExit, so that a tool that does not catch it ends with this one line on
    standard error and exit status 1, not a traceback; its cleanup still runs."""

    def __init__(self, message):
        super().__init__(f'FAIL: shaders: {message}')
        self.message = message

    def __str__(self):
        return self.message


def owner_home():
    """The account's real home, whatever HOME says."""
    return Path(pwd.getpwuid(os.getuid()).pw_dir).resolve()


def check_private(path):
    resolved = Path(path).expanduser().resolve()
    if resolved == ROOT or ROOT in resolved.parents:
        raise ShaderError(f'{resolved} is inside the repository; shader caches are game-derived and stay outside it')
    for name in APP_FOLDERS:
        folder = owner_home() / 'Library/Application Support' / name
        if resolved == folder or folder in resolved.parents:
            raise ShaderError(f'{resolved} is in the app folder of this Mac\'s own account; '
                              'a tool uses a private home (COD2_SHADER_HOME) instead')
    return resolved


def private_home(environ=None):
    environ = os.environ if environ is None else environ
    return check_private(environ.get('COD2_SHADER_HOME') or Path(tempfile.gettempdir()) / 'cod2-unbound-shader-home')


def setup_tool(home):
    """The app's own shader setup, compiled once into the private home."""
    tool = home / '.tools/prepare-shaders'
    if not tool.exists() or any(source.stat().st_mtime > tool.stat().st_mtime for source in TOOL_SOURCES):
        tool.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(['taskpolicy', '-b', 'nice', '-n', '19', 'clang', '-fobjc-arc', '-mmacosx-version-min=26.0',
                        '-DCOD2_X64=1', '-I' + str(ROOT / 'src'), str(TOOL_SOURCES[0]), str(TOOL_SOURCES[1]),
                        '-framework', 'Foundation', '-o', str(tool)], check=True)
    return tool


def verified(cache, home):
    return (cache / 'manifest.json').is_file() and \
        subprocess.run([str(setup_tool(home)), '--verify', str(cache)]).returncode == 0


def find_shadergen(binary=None, explicit=None, environ=None):
    """cod2-shadergen: named, beside a built engine, or in a packaged game's Helpers."""
    environ = os.environ if environ is None else environ
    candidates = [explicit, environ.get('COD2_SHADERGEN')]
    if binary:
        engine = Path(binary).resolve()
        candidates += [engine.parent / 'cod2-shadergen', engine.parent.parent / 'Helpers/cod2-shadergen']
    for candidate in candidates:
        if candidate and os.access(candidate, os.X_OK) and Path(candidate).is_file():
            return Path(candidate).resolve()
    return None


def vkd3d_library(generator, environ):
    prefix = environ.get('COD2_VKD3D_PREFIX')
    cache = Path(generator).parent / 'CMakeCache.txt'
    if not prefix and cache.is_file():
        for line in cache.read_text(errors='replace').splitlines():
            if line.startswith('COD2_VKD3D_PREFIX:'):
                prefix = line.split('=', 1)[1]
    library = Path(prefix) / 'lib' if prefix else None
    return library if library and (library / 'libvkd3d-shader.1.dylib').is_file() else None


class Shaders:
    """The shaders one run asked for, and its record beside the run's output."""

    def __init__(self, output, cache, approximate):
        self.output, self.cache, self.approximate = Path(output), cache, approximate
        self.record = self.output / RECORD

    def environment(self):
        """What to set; apply() also removes what would contradict it."""
        return {APPROXIMATE_VARIABLE: '1'} if self.approximate else {CACHE_VARIABLE: str(self.cache)}

    def apply(self, env):
        env.pop(CACHE_VARIABLE if self.approximate else APPROXIMATE_VARIABLE, None)
        env.update(self.environment())
        return env

    def note(self, line):
        with self.record.open('a') as record:
            record.write(line + '\n')

    def check(self, *logs, text=None):
        """Fail when the logs show a refused start, or approximate shaders where the original were asked for."""
        seen = text if text is not None else ''.join(Path(log).read_text(errors='replace') for log in logs)
        where = ', '.join(str(log) for log in logs) or 'the log given'
        if REFUSAL_LINE in seen:
            self.note(f'log={where}: FAILED, the game refused to start without a shader choice')
            raise ShaderError(f'the game refused to start: no shader cache and no approximate choice ({where})')
        if not self.approximate:
            hits = [line for line in seen.splitlines() if any(marker in line for marker in APPROXIMATE_LINES)]
            if hits:
                self.note(f'log={where}: FAILED, approximate shaders drew: {hits[0].strip()}')
                raise ShaderError(f'approximate shaders drew although the original ones were asked for '
                                  f'({hits[0].strip()!r} in {where}); this run does not count')
        self.note(f'log={where}: checked, ' +
                  ('approximate shaders, chosen by name' if self.approximate else 'no approximate-shader line'))


def prepare(output, data=None, binary=None, approximate=False, shadergen=None, environ=None):
    """Choose the shaders for one run and write output/shaders.txt.

    data: the game folder (holds main/), used to build the cache when none is found.
    binary: the engine about to start; its cod2-shadergen builds the cache.
    A cache already named in COD2_MAC_SHADER_CACHE is used as given, if it is a folder
    that is not the owner's own and not in the repository."""
    environ = os.environ if environ is None else environ
    output = Path(output).resolve()
    if approximate and 'approximate' not in str(output).lower():
        raise ShaderError(f'a run with approximate shaders says so in its folder name: {output}')
    output.mkdir(parents=True, exist_ok=True)
    if approximate:
        shaders = Shaders(output, None, True)
        shaders.record.write_text(f'shaders=approximate\nchosen=by name ({APPROXIMATE_VARIABLE}=1)\n'
                                  'note=not the game players see; never compare with the original as the product\n')
        return shaders
    named = environ.get(CACHE_VARIABLE)
    home = private_home(environ)
    if named:
        # The caller's own cache, used as given, as the engine uses it: a release build's
        # cache, or a made-up folder for a test with a stand-in engine. Only its place is checked.
        cache, source = check_private(named), f'named by the caller in {CACHE_VARIABLE}, used as given'
        if not cache.is_dir():
            raise ShaderError(f'{cache} ({CACHE_VARIABLE}) is not a folder')
    else:
        cache = home / APP_CACHE
        source = 'found in the private home'
        if not verified(cache, home):
            generator, mac = find_shadergen(binary, shadergen, environ), environ.get('COD2_SETUP_MAC_BINARY')
            if not data and not mac:
                raise ShaderError(f'no verified shader cache in {home}; give the game folder and an engine '
                                  'built with cod2-shadergen beside it, so the app\'s setup can build one')
            env = dict(environ, HOME=str(home), CFFIXED_USER_HOME=str(home))
            if generator:
                env['COD2_SHADERGEN'] = str(generator)
                # A generator in a build folder finds libvkd3d-shader through that build's prefix;
                # a packaged one carries it in the app's Frameworks.
                library = vkd3d_library(generator, environ)
                if library:
                    env['DYLD_FALLBACK_LIBRARY_PATH'] = ':'.join(filter(None, [str(library), env.get('DYLD_FALLBACK_LIBRARY_PATH')]))
            command = [str(setup_tool(home)), '--setup', str(Path(data).resolve()) if data else '-', str(cache)]
            command += [mac] if mac else []
            result = subprocess.run(command, env=env, capture_output=True, text=True)
            with (home / 'setup.log').open('a') as log:
                log.write(f'$ {shlex.join(command)}\n{result.stderr}')
            if result.returncode:
                raise ShaderError(f'the app\'s shader setup could not build the original shaders '
                                  f'(cod2-shadergen: {generator or "not found"}); see {home / "setup.log"}')
            source = 'built by the app\'s setup from ' + (f'the game\'s HLSL with {generator}' if generator and data
                                                          else f'the Mac executable {mac}')
    shaders = Shaders(output, cache, False)
    shaders.record.write_text(f'shaders=original\ncache={cache}\nsource={source}\n')
    return shaders


def read(output):
    """The choice a prepare() wrote for this output folder."""
    record = Path(output) / RECORD
    if not record.is_file():
        raise ShaderError(f'{record} is missing: prepare the shaders before starting the game')
    fields = dict(line.split('=', 1) for line in record.read_text().splitlines() if '=' in line)
    approximate = fields.get('shaders') == 'approximate'
    return Shaders(output, None if approximate else Path(fields['cache']), approximate)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    commands = parser.add_subparsers(dest='command', required=True)
    prepare_command = commands.add_parser('prepare', help='choose the shaders; prints shell lines to evaluate')
    prepare_command.add_argument('--output', type=Path, required=True)
    prepare_command.add_argument('--data', type=Path)
    prepare_command.add_argument('--binary', type=Path)
    prepare_command.add_argument('--shadergen', type=Path)
    prepare_command.add_argument('--approximate', action='store_true', help='approximate shaders, chosen by name')
    check_command = commands.add_parser('check', help='fail when a log shows the wrong shaders')
    check_command.add_argument('--output', type=Path, required=True)
    check_command.add_argument('logs', type=Path, nargs='+')
    args = parser.parse_args(argv)
    try:
        if args.command == 'prepare':
            shaders = prepare(args.output, args.data, args.binary, args.approximate, args.shadergen)
            removed = CACHE_VARIABLE if shaders.approximate else APPROXIMATE_VARIABLE
            print(f'unset {removed}')
            for name, value in shaders.environment().items():
                print(f'export {name}={shlex.quote(value)}')
        else:
            read(args.output).check(*args.logs)
    except ShaderError as error:
        print(f'FAIL: shaders: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
