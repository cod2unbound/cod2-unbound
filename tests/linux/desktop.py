#!/usr/bin/env python3
"""Exercise an extracted launcher in a fresh Xvfb and session bus, offline.

Requires xvfb-run, xauth, libXtst, dbus-run-session, gdbus and at-spi2-core.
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

    def check_home(self, narrow=False):
        bounds = {}
        missing = {*SUMMARY_ACTIONS, 'Launch', 'COD2 UNBOUND'}
        self.visit(self.desktop(0), missing, None, bounds)
        if missing:
            raise RuntimeError(f'Missing Home geometry: {missing}')
        if narrow:
            news = bounds['See All']
            if news[1] <= bounds['All Matches'][1] or news[0] < 0 or news[0] + news[2] > 1040:
                raise RuntimeError(f'Home news did not wrap into the resized window: {bounds}')
        else:
            check_home_layout(bounds)


SUMMARY_ACTIONS = ('All Recent', 'All Matches', 'See All')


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


class XDisplay:
    """Inspect the actual client properties on our private Xvfb display."""

    class Attributes(c.Structure):
        _fields_ = [('geometry', c.c_int * 5), ('visual', c.c_void_p), ('root', c.c_ulong),
                    ('gravity_and_store', c.c_int * 4), ('planes', c.c_ulong), ('pixel', c.c_ulong),
                    ('save_under', c.c_int), ('colormap', c.c_ulong), ('installed', c.c_int),
                    ('map_state', c.c_int), ('masks', c.c_long * 3), ('override', c.c_int),
                    ('screen', c.c_void_p)]

    def __init__(self):
        self.x = c.CDLL('libX11.so.6')
        self.test = c.CDLL('libXtst.so.6')
        self.x.XOpenDisplay.restype = c.c_void_p
        self.display = c.c_void_p(self.x.XOpenDisplay(None))
        if not self.display:
            raise RuntimeError('Could not open private X display')
        self.root = c.c_ulong(self.x.XDefaultRootWindow(self.display))

    def prop(self, window, name, bits):
        atom = self.x.XInternAtom(self.display, name, False)
        kind, fmt, count, left = c.c_ulong(), c.c_int(), c.c_ulong(), c.c_ulong()
        data = c.c_void_p()
        status = self.x.XGetWindowProperty(self.display, window, atom, 0, 256, False, 0,
                                          c.byref(kind), c.byref(fmt), c.byref(count),
                                          c.byref(left), c.byref(data))
        try:
            if status or not data.value or fmt.value != bits:
                return None
            if bits == 8:
                return c.string_at(data, count.value)
            # Xlib expands each 32-bit property element to a native long.
            return c.cast(data, c.POINTER(c.c_ulong))[:count.value]
        finally:
            self.x.XFree(data)

    def launchers(self):
        root, parent, children, count = c.c_ulong(), c.c_ulong(), c.POINTER(c.c_ulong)(), c.c_uint()
        if not self.x.XQueryTree(self.display, self.root, c.byref(root), c.byref(parent),
                                 c.byref(children), c.byref(count)):
            raise RuntimeError('Could not inspect X display')
        windows = []
        try:
            for xid in children[:count.value] if count.value else []:
                window = c.c_ulong(xid)
                if self.prop(window, b'_NET_WM_NAME', 8) != b'CoD2 Unbound':
                    continue
                # Original shares the launcher's title during a local match.
                # Ignore only its SDL window so the launcher identity check still runs.
                if self.prop(window, b'WM_CLASS', 8) == b'cod2_linux\0' * 2:
                    continue
                attrs = self.Attributes()
                if self.x.XGetWindowAttributes(self.display, window, c.byref(attrs)) and attrs.map_state == 2:
                    windows.append(window)
        finally:
            self.x.XFree(children)
        return windows

    def focus(self, app):
        deadline = time.monotonic() + 40
        while not (windows := self.launchers()) and time.monotonic() < deadline and app.poll() is None:
            time.sleep(.1)
        if len(windows) != 1 or app.poll() is not None:
            raise RuntimeError('Expected exactly one launcher on the private display')
        window = windows[0]
        identity = self.prop(window, b'WM_CLASS', 8)
        if identity != b'com.cod2unbound.App\0' * 2:
            raise RuntimeError(f'Unexpected launcher instance or class: {identity!r}')
        icon = self.prop(window, b'_NET_WM_ICON', 32)
        if not icon or icon[:2] != [372, 372]:
            raise RuntimeError('Missing launcher window icon')
        pid = self.prop(window, b'_NET_WM_PID', 32)
        print(f'PASS: desktop identity and icon, entry PID {app.pid}, GTK PID {pid}', flush=True)
        self.x.XSetInputFocus(self.display, window, 2, 0)
        self.x.XWarpPointer(self.display, 0, self.root, 0, 0, 0, 0, 15, 880)
        self.x.XSync(self.display, False)

    def resize(self, width, height):
        window, = self.launchers()
        self.x.XResizeWindow(self.display, window, width, height)
        self.x.XSync(self.display, False)
        time.sleep(.5)

    def key(self, chord):
        codes = []
        for part in chord.split('+'):
            name = {'ctrl': 'Control_L', 'alt': 'Alt_L'}.get(part, part)
            code = self.x.XKeysymToKeycode(self.display, self.x.XStringToKeysym(name.encode()))
            if not code:
                raise RuntimeError(f'Unknown test key {name}')
            codes.append(code)
        for code in codes:
            self.test.XTestFakeKeyEvent(self.display, code, True, 0)
        for code in reversed(codes):
            self.test.XTestFakeKeyEvent(self.display, code, False, 0)
        self.x.XSync(self.display, False)


def capture(name):
    frame = Path('Xvfb_screen0')
    if frame.stat().st_size < 1440 * 900 * 4:
        raise RuntimeError('Incomplete Xvfb framebuffer')
    shutil.copyfile(frame, f'{name}.xwd')


def exercise(exe):
    controls = Controls()
    display = XDisplay()
    key = display.key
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
    configs = ('New Loadout', 'Add a Config', 'Player Setups')
    for first in (True, False):
        with sp.Popen([exe]) as app:
            try:
                # Xvfb belongs to this single test. AppImage can keep a parent
                # process alive to clean up its temporary mount after exit.
                display.focus(app)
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
                    display.resize(1040, 760)
                    controls.check_home(narrow=True)
                    capture('Narrow')
                    display.resize(1290, 845)
                    controls.check_home()
                    print('PASS: Home adapts to a narrow window and back', flush=True)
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
                    # Wait through the delayed GTK search change and page rebuild.
                    # Clearing by keyboard only works if focus survived that rebuild.
                    key('ctrl+f')
                    key('n')
                    controls.wait(app, 'Clear search and filters')
                    key('ctrl+a')
                    key('BackSpace')
                    time.sleep(.5)
                    missing = {'Clear search and filters'}
                    controls.visit(controls.desktop(0), missing, None)
                    if not missing:
                        raise RuntimeError('Server search lost focus or did not clear')
                    print('PASS: live server search keeps keyboard focus', flush=True)
                    controls.wait(app, button='Hosting')
                    page('Hosting', 'Your servers', 'New Server', 'Server name', 'Save Server', 'Start Server')
                    key('ctrl+3')
                    page('Library', *library, 'No recordings', '/record', '/stoprecord', 'Show Demos Folder')
                    key('ctrl+4')
                    page('Configs', *configs)
                    controls.wait(app, button='New Loadout')
                    controls.wait(app, 'Loadout name', 'Create', 'Cancel')
                    controls.wait(app, button='Cancel')
                    time.sleep(.4)
                    controls.wait(app, *configs)
                    display.resize(1040, 760)
                    controls.wait(app, button='Loadouts')
                    controls.wait(app, *configs)
                    display.resize(1290, 845)
                    controls.wait(app, *configs)
                    print('PASS: loadout name dialog and compact navigation', flush=True)
                    controls.wait(app, button='Binds')
                    page('Binds', 'Visual', 'List', 'Advanced')
                    key('ctrl+comma')
                    page('Settings', 'General', 'Game Data', 'Privacy', 'Display')
                    controls.wait(app, 'Match System', 'Light', 'Dark', 'Refresh the server list when Servers opens')
                    controls.wait(app, button='Display')
                    page('Display', 'Refresh Displays', 'Display 1  ·  1440 × 900', 'Mode', 'Graphics', 'Resolution')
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
