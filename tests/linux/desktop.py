#!/usr/bin/env python3
"""Exercise an extracted launcher in a fresh Xvfb and session bus, offline.

Requires xvfb-run, xauth, xdotool, dbus-run-session, gdbus and at-spi2-core.
Keep OUTPUT private. XWD captures include the synthetic installation path.
"""

import argparse
import ctypes as c
import os
from pathlib import Path
import shutil
import subprocess as sp
import sys
import tempfile
import time
import zipfile


class Controls:
    """Read GTK accessible names and invoke buttons without screen coordinates."""

    def __init__(self):
        # This bus belongs exclusively to the fixture. Enable GTK accessibility
        # before creating the first window on the new X display.
        sp.run(['gdbus', 'call', '--session', '--dest', 'org.a11y.Bus',
                '--object-path', '/org/a11y/bus', '--method', 'org.freedesktop.DBus.Properties.Set',
                'org.a11y.Status', 'IsEnabled', '<true>'], check=True, timeout=10)
        spi = c.CDLL('libatspi.so.0')
        p, i = c.c_void_p, c.c_int

        def bind(lib, name, result, *args):
            fn = getattr(lib, name)
            fn.argtypes, fn.restype = args, result
            return fn

        glib = c.CDLL('libglib-2.0.so.0')
        self.pump = bind(glib, 'g_main_context_iteration', i, p, i)
        self.free = bind(glib, 'g_free', None, p)
        self.release = bind(c.CDLL('libgobject-2.0.so.0'), 'g_object_unref', None, p)
        self.desktop = bind(spi, 'atspi_get_desktop', p, i)
        self.count = bind(spi, 'atspi_accessible_get_child_count', i, p, p)
        self.child = bind(spi, 'atspi_accessible_get_child_at_index', p, p, i, p)
        self.name = bind(spi, 'atspi_accessible_get_name', p, p, p)
        self.action = bind(spi, 'atspi_accessible_get_action_iface', p, p)
        self.press = bind(spi, 'atspi_action_do_action', i, p, i, p)
        self.component = bind(spi, 'atspi_accessible_get_component_iface', p, p)
        self.extents = bind(spi, 'atspi_component_get_extents', c.POINTER(i), p, i, p)
        if bind(spi, 'atspi_init', i)() != 0:
            raise RuntimeError('Could not start AT-SPI')

    def bounds(self, node):
        component = self.component(node)
        if not component:
            raise RuntimeError('Missing accessible component')
        try:
            rect = self.extents(component, 1, None)  # window coordinates
            if not rect:
                raise RuntimeError('Missing component bounds')
            try:
                return tuple(rect[:4])
            finally:
                self.free(rect)
        finally:
            self.release(component)

    def visit(self, node, missing, button, bounds=None):
        if not node:
            return
        try:
            raw = self.name(node, None)
            if raw:
                name = c.string_at(raw).decode('utf-8', 'replace')
                self.free(raw)
                if name in missing:
                    if name == button:
                        action = self.action(node)
                        if action:
                            try:
                                if self.press(action, 0, None):
                                    missing.remove(name)
                            finally:
                                self.release(action)
                    else:
                        if bounds is not None:
                            bounds[name] = self.bounds(node)
                        missing.remove(name)
            if missing:
                for index in range(self.count(node, None)):
                    self.visit(self.child(node, index, None), missing, button, bounds)
                    if not missing:
                        break
        finally:
            self.release(node)

    def wait(self, app, *names, button=None):
        deadline = time.monotonic() + 25
        while True:
            if app.poll() is not None:
                raise RuntimeError(f'Launcher exited early ({app.returncode})')
            while self.pump(None, False):
                pass
            missing = set(names) if button is None else {button}
            self.visit(self.desktop(0), missing, button)
            if not missing:
                return
            if time.monotonic() >= deadline:
                raise RuntimeError(f'Missing expected controls: {sorted(missing)}')
            time.sleep(.2)

    def check_home(self):
        bounds = {}
        missing = {*SUMMARY_ACTIONS, 'Launch', 'COD2 UNBOUND'}
        self.visit(self.desktop(0), missing, None, bounds)
        if missing:
            raise RuntimeError(f'Missing Home geometry: {missing}')
        check_home_layout(bounds)


SUMMARY_ACTIONS = ('All Recent', 'All Matches', 'See all')


def check_home_layout(bounds):
    """The wide first-run window gives each summary its own column below Launch."""
    x, y, _, height = bounds['Launch']
    if height < 44 or bounds['COD2 UNBOUND'][3] <= height:
        raise RuntimeError(f'Undersized Home heading or Launch target: {bounds}')
    right = x
    for action in SUMMARY_ACTIONS:
        left, top, w, h = bounds[action]
        if left < right or top < y + height or top != bounds[SUMMARY_ACTIONS[0]][1] or min(w, h) <= 0:
            raise RuntimeError(f'Home summaries overlap or are stacked at desktop width: {bounds}')
        right = left + w


def x(*args, timeout=5):
    return sp.check_output(['xdotool', *args], text=True, timeout=timeout).strip()


def key(chord):
    x('key', '--clearmodifiers', chord)


def capture(name):
    frame = Path('Xvfb_screen0')
    if frame.stat().st_size < 1440 * 900 * 4:
        raise RuntimeError('Incomplete Xvfb framebuffer')
    shutil.copyfile(frame, f'{name}.xwd')


def exercise(exe):
    controls = Controls()
    home = Path(os.environ['HOME'])
    game = home / 'Games/CoD2'
    config = home / '.config/cod2-unbound'
    (game / 'main').mkdir(parents=True)
    for i in range(16):
        with zipfile.ZipFile(game / f'main/iw_{i:02d}.iwd', 'w') as archive:
            archive.writestr('empty.txt', 'sample')
    registered = os.environ.get('COD2_TEST_REGISTERED') == '1'
    demo = home / ('Test 100%2B + Ω.dm_1' if registered else 'Test recording.dm_1')
    demo.write_bytes(b'Not a playable recording')
    profile = home / ('Test 100%2B + Ω.cfg' if registered else 'Test profile.cfg')
    profile.write_text('seta m_filter "1"\n')

    def page(name, *labels):
        controls.wait(app, *labels)
        time.sleep(.4)  # let GTK paint after the widget tree changes
        capture(name)
        print(f'PASS: {name}', flush=True)

    def activate(uri):
        command = ['gio', 'open', uri] if registered else [exe, '--', uri]
        sp.run(command, check=True, timeout=18)

    library = ('Open Recording…', 'Demos', 'Screenshots')
    configs = ('Import Profile…', 'Import Config…', 'Player Setups')
    for first in (True, False):
        with sp.Popen([exe]) as app:
            try:
                # Xvfb belongs to this single test. AppImage can keep a parent
                # process alive to clean up its temporary mount after exit.
                windows = x('search', '--sync', '--onlyvisible', '--name', '^CoD2 Unbound$',
                            timeout=40).splitlines()
                if len(windows) != 1 or app.poll() is not None:
                    raise RuntimeError('Expected exactly one launcher on the private display')
                window = windows[0]
                print(f'Entry PID {app.pid}, GTK window PID {x("getwindowpid", window)}', flush=True)
                x('windowfocus', '--sync', window, 'mousemove', '15', '880')
                if first:
                    page('Welcome', 'Welcome to CoD2 Unbound', 'Get Started')
                    key('Return')
                    page('Data', 'Game data found', str(game), 'All 16 game archives present · Version 1.3')
                    key('Return')
                    page('Key', 'Use This Key', 'Skip for Now')
                    controls.wait(app, button='Skip for Now')
                    page('Personalize', 'Make it yours', 'Player name')
                    key('Return')
                    page('Ready', 'Open CoD2 Unbound', str(game))
                    key('Return')
                    page('Home', 'Launch', 'Find a Server', 'Game version')
                    controls.check_home()
                    controls.wait(app, button='Hide sidebar')
                    controls.wait(app, 'Show sidebar', 'Find a Server')
                    controls.wait(app, button='Show sidebar')
                    controls.wait(app, 'Hide sidebar', 'Player', 'Settings', 'Find a Server')
                    if not (config / '.launcher-setup-complete').is_file() or (
                            config / 'data-path.txt').read_text().strip() != str(game):
                        raise RuntimeError('Setup did not persist the discovered game folder')
                    if (config / 'multiplayer').exists():
                        raise RuntimeError('Unexpected stored entry after skipping')
                    key('ctrl+2')
                    page('Servers', 'Connect to Address…', 'Filters',
                         'Offline mode. Only servers at 127.0.0.1 can be checked or joined.')
                    key('ctrl+3')
                    page('Library', *library, 'No recordings', '/record', '/stoprecord', 'Show Demos Folder')
                    key('ctrl+4')
                    page('Configs', *configs)
                    key('ctrl+comma')
                    page('Settings', 'General', 'Game Data', 'Privacy', 'Display')
                    controls.wait(app, button='Display')
                    page('Display', 'Refresh Displays', 'Display 1  ·  1440 × 900', 'Resolution')
                    key('ctrl+k')
                    page('Jump', '↑ ↓  Move     Enter  Open     Esc  Cancel', 'Cancel')
                    key('Escape')
                    controls.wait(app, 'General', 'Game Data', 'Privacy')
                    controls.wait(app, button='Jump to…')
                    controls.wait(app, '↑ ↓  Move     Enter  Open     Esc  Cancel')
                    controls.wait(app, button='Library')
                    page('FromJump', *library, 'Search')
                    key('ctrl+slash')
                    controls.wait(app, 'Keyboard shortcuts', 'Done')
                    controls.wait(app, button='Home')
                    controls.wait(app, 'Launch', 'Find a Server')
                else:
                    page('Reopen', 'Launch', 'Find a Server')
                    activate(demo.as_uri())
                    page('Demo', 'Open recording', demo.name, 'Add to Library')
                    controls.wait(app, button='Cancel')
                    controls.wait(app, *library)
                    activate(profile.as_uri())
                    page('Config', 'Review config', 'Import as New Loadout')
                    controls.wait(app, button='Cancel')
                    controls.wait(app, *configs)
                    # Stop at the initial question. Do not query or join.
                    activate('cod2://127.0.0.1:28960')
                    page('Link', 'Connect to Address', '127.0.0.1:28960', 'Requested version · Original 1.3', 'Review')
                    if registered:
                        controls.wait(app, button='Cancel')
                        controls.wait(app, 'Connect to Address…')
                        activate('cod2x://127.0.0.1:28961')
                        page('LinkCoD2x', 'Connect to Address', '127.0.0.1:28961', 'Requested version · CoD2x', 'Review')
                        controls.wait(app, button='Cancel')
                        controls.wait(app, 'Connect to Address…')
                        activate('cod2unbound://setup/team-north-2')
                        page('SetupLink', 'Player Setups', 'Shared setup · team-north-2', 'Cancel')
                key('alt+F4')
                if app.wait(timeout=15) != 0:
                    raise RuntimeError(f'Launcher exited with {app.returncode}')
                print('PASS: clean launcher exit', flush=True)
            finally:
                if app.poll() is None:
                    try:
                        capture('Fault')
                    finally:
                        app.kill()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root', type=Path, help='extracted installation prefix with bin/cod2-unbound')
    parser.add_argument('--output', type=Path, required=True, help='new private results directory')
    parser.add_argument('--registered', action='store_true',
                        help='test archive registration and GIO handoff in the disposable profile')
    args = parser.parse_args()
    if sys.platform != 'linux' or {dev.name for dev in Path('/sys/class/net').iterdir()} != {'lo'}:
        parser.error('run in an isolated Linux environment with only the loopback interface')
    root, out = args.root.resolve(), args.output.resolve()
    exe = root / 'bin/cod2-unbound'
    if not exe.is_file() or not os.access(exe, os.X_OK):
        parser.error('missing executable bin/cod2-unbound')
    if out.exists() or args.output.is_symlink() or root in out.parents:
        parser.error('choose a new output directory outside the package')
    os.umask(0o077)
    out.mkdir(mode=0o700, parents=True)
    print(f'Private launcher captures in {out}', flush=True)
    with tempfile.TemporaryDirectory(dir=out) as name:
        home = Path(name)
        (home / 'run').mkdir()
        (home / 'tmp').mkdir()
        # Do not inherit host session addresses, XDG paths, display or services.
        env = dict(PATH='/usr/bin:/bin', HOME=name, CFFIXED_USER_HOME=name, TMPDIR=str(home / 'tmp'),
                   LANG='C.UTF-8', TZ='UTC', GDK_BACKEND='x11', GDK_SCALE='1', GSETTINGS_BACKEND='memory',
                   XDG_RUNTIME_DIR=str(home / 'run'), XDG_CONFIG_HOME=str(home / '.config'),
                   XDG_CACHE_HOME=str(home / '.cache'), XDG_DATA_HOME=str(home / '.local/share'),
                   XDG_STATE_HOME=str(home / '.local/state'), DOTNET_EnableDiagnostics='0',
                   COD2X_TEST_SERVICE_URL='http://127.0.0.1:9', COD2X_TEST_UPDATER_ADDRESS='127.0.0.1:9',
                   COD2X_TEST_UPDATER_URL='http://127.0.0.1:9/api/updater/check')
        if args.registered:
            # Exercise GIO executable lookup with both literal % and a field-code lookalike.
            root = shutil.copytree(root, home / 'CoD2 100% = %U Ω', symlinks=True)
            exe = root / 'bin/cod2-unbound'
            env['COD2_TEST_REGISTERED'] = '1'
            entry = Path(env['XDG_DATA_HOME']) / 'applications/com.cod2unbound.App.desktop'
            # Fail after the first assets are published. A retry must work
            # without manual cleanup, even with copied AppImage assets.
            if os.geteuid() != 0:
                entry.parent.mkdir(parents=True, mode=0o500)
                marker = root / 'lib/cod2-unbound/appimage'
                marker.touch(exist_ok=False)
                try:
                    failed = sp.run([root / 'install-desktop.sh'], env=dict(env, COD2_DESKTOP_IMAGE=str(exe)),
                                    stderr=sp.PIPE, timeout=30)
                    if failed.returncode == 0 or any(p.is_file() or p.is_symlink()
                                                     for p in entry.parent.parent.rglob('*')):
                        raise RuntimeError('Failed desktop registration left files behind')
                finally:
                    marker.unlink()
                    entry.parent.chmod(0o700)
            sp.run([root / 'install-desktop.sh'], env=env, check=True, timeout=30)
            sp.run(['desktop-file-validate', entry], env=env, check=True, timeout=10)
            for mime in ('application/x-cod2-demo', 'text/x-cod2-config', 'x-scheme-handler/cod2',
                         'x-scheme-handler/cod2x', 'x-scheme-handler/cod2unbound'):
                info = sp.check_output(['gio', 'mime', mime], env=env, text=True, timeout=10)
                if not info.partition('\n')[0].endswith(' ' + entry.name):
                    raise RuntimeError(f'Unexpected GIO handler for {mime}: {info}')
        result = sp.run(['xvfb-run', '-a', '-s', '-screen 0 1440x900x24 -noreset -nolisten tcp -fbdir .',
                         'dbus-run-session', '--', sys.executable, '-IB', '-c',
                         'import runpy, sys; runpy.run_path(sys.argv[1])["exercise"](sys.argv[2])',
                         Path(__file__).resolve(), exe], cwd=out, env=env, stdin=sp.DEVNULL)
        if args.registered:
            sp.run([root / 'uninstall-desktop.sh'], env=env, check=True, timeout=30)
            if entry.exists():
                raise RuntimeError('Desktop entry survived removal')
        return result.returncode


if __name__ == '__main__':
    sys.exit(main())
