"""Build and run the browser's C tests that have no script of their own.

  python3 -B tests/browser/run_c.py                    build everything, run what runs in Node
  python3 -B tests/browser/run_c.py --game FOLDER      the same with music_stream, which plays the menu music
  python3 -B tests/browser/run_c.py --pages CHROME     run the pages an earlier call has built
  python3 -B tests/browser/run_c.py --list             the table, without a compiler

It needs Emscripten 4.0.16 with SDL2 in its cache, and no network. Only music_stream needs the game's
files: FOLDER is the one that holds the game's main folder, and nothing in it is changed. Every C file
in this folder is in TABLE, or in BUILT_BY with the script that builds it. One in neither is a failure.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import functools
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import queue
import re
import subprocess
import sys
import tempfile
import threading
import time
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]

# As the browser build in CMakeLists.txt, with assertions and without a server's address.
FLAGS = '''-O2 -flto -UNDEBUG -w -fno-strict-aliasing -fwrapv
    -DWEB_BUILD=1 -DSDL_DISABLE_IMMINTRIN_H -DCOD2_FEATURE_NET_HARDENING=1 -DCOD2_PORT_DEBUG=0
    -Wno-error=incompatible-pointer-types -Wno-error=implicit-function-declaration
    -Wno-error=implicit-int -Wno-error=int-conversion -Wno-error=return-mismatch
    -Isrc -Isrc/headers -Isrc/PC/qcommon -Isrc/PC/speex -Isrc/PC/zlib -Isrc/web -Isrc/web/seams -I.
    -sEXIT_RUNTIME=1 -sSTACK_SIZE=5242880 -sALLOW_MEMORY_GROWTH=1 -sASSERTIONS=1'''.split()
PLAIN, CODX = 'plain', 'cod2x'
EDITIONS = {PLAIN: [], CODX: ['-DCOD2_CODX=1', '-DCOD2_FEATURE_SCRIPT_NET=1']}
BOTH = (PLAIN, CODX)
# The editions this copy of the source has. Without the CoD2x layer its programs are left out by name.
# export-begin: codx
HERE_ARE = BOTH
# export-else
#| HERE_ARE = (PLAIN,)
# export-end
# A test that includes a whole engine file and answers only the calls it reaches. One it does not
# answer still ends the program when it is made. The linker names a variable it does not
# have. With --unresolved-symbols=ignore-all that one would stand at address zero, and nobody would notice.
LOOSE = '-fno-lto -sERROR_ON_UNDEFINED_SYMBOLS=0 '
# In Node a read or write at address zero, or beyond the memory in use, ends the program. The game reads
# and writes some numbers at odd addresses, which WebAssembly allows, so UNALIGNED takes that check back.
CHECKED = ['-sSAFE_HEAP=1']
UNALIGNED = 'alignfault = () => {};\n'
GL = 'src/web/webgl2_compat.c '
D3D = 'src/PC/gfx_d3d/'
MATH = 'src/PC/universal/com_math.c '
UNZIP = ' '.join(f'src/PC/zlib/{name}.c' for name in ('adler32', 'infblock', 'infcodes', 'inffast', 'inflate',
                 'inftrees', 'infutil', 'zutil', 'unzip')) + ' '
MAC = 'src/Mac/DirectX_9/'

# How a program runs: in Node, as a WebGL page, through archive_resume.py, or with the game's menu music.
NODE, PAGE, RESUME, MUSIC = 'node', 'page', 'archive_resume.py', 'music'
MENU_MUSIC = 'sound/music/menu_GRTEMP.mp3'
TABLE = {
    # name: (editions, how it runs, more sources and flags)
    'ammo_hud': (BOTH, NODE, ''),
    'archive_install': ((PLAIN,), NODE,
                        UNZIP + '-fno-lto -DCOD2_FEATURE_WWW_DOWNLOAD=1 src/web/web_download.c -Wl,--wrap=rename'),
    'archive_resume': ((PLAIN,), RESUME,
                       UNZIP + '-fno-lto -DCOD2_FEATURE_WWW_DOWNLOAD=1 -DWEB_WASMFS src/web/web_download.c '
                       'tools/shadergen/sha256.c src/PC/qcommon/net_hardening.c --js-library src/web/opfs_read.js '
                       '-sEXIT_RUNTIME=0 -sINITIAL_MEMORY=67108864 -sWASMFS -pthread -sPTHREAD_POOL_SIZE=3 '
                       '-sPROXY_TO_PTHREAD=1'),
    'browser_debug_normals': ((PLAIN,), PAGE, GL),
    'browser_draw_states': ((PLAIN,), PAGE, GL),
    'browser_dx7_normals': (BOTH, NODE, MATH),
    'browser_filter_targets': ((PLAIN,), PAGE, GL),
    'browser_float_depth': ((PLAIN,), PAGE, GL),
    'browser_game_programs': ((PLAIN,), PAGE, GL),
    'browser_gaussian': ((PLAIN,), PAGE, GL),
    'browser_glow': ((PLAIN,), PAGE, GL),
    'browser_model_frame': ((PLAIN,), PAGE, GL),
    'browser_render_scale': ((CODX,), PAGE, GL + 'src/web/cod2x_film.c'),
    'browser_shadows': ((PLAIN,), PAGE, GL),
    'browser_texture_tiers': (BOTH, NODE, ''),
    'browser_vertex_fog': ((PLAIN,), PAGE, GL),
    'browser_world_vertices': ((PLAIN,), PAGE, GL),
    'cod2x_commands': ((CODX,), NODE, LOOSE),
    'cod2x_controls': ((CODX,), NODE, LOOSE),
    'cod2x_debug_bullets': ((CODX,), NODE, LOOSE),
    'cod2x_host': ((CODX,), NODE, LOOSE),
    'cod2x_host_names': ((CODX,), NODE, LOOSE),
    'cod2x_host_players': ((CODX,), NODE, LOOSE),
    'cod2x_host_script': ((CODX,), NODE, LOOSE),
    'cod2x_hosted_archives': ((CODX,), NODE, LOOSE + UNZIP),
    'cod2x_leg_timer': ((CODX,), NODE, LOOSE),
    'cod2x_model_cache': ((CODX,), NODE, LOOSE),
    'cod2x_mounted_gun': ((CODX,), NODE, LOOSE),
    'cod2x_player_identity': ((CODX,), NODE, LOOSE),
    'cod2x_third_person': ((CODX,), NODE, LOOSE),
    'cod2x_wallbang': ((CODX,), NODE, LOOSE),
    'compass_markers': (BOTH, NODE, ''),
    # Without link time optimization, so that a call through a pointer stays one.
    'console_exports': (BOTH, NODE, '-O1 -fno-lto src/PC/client_mp/cl_scrn_mp.c'),
    'console_icon': (BOTH, NODE, ''),
    'decal_depth': ((PLAIN,), NODE, ''),
    'display_aspect': ((PLAIN,), NODE, ''),
    'draw_timing': (BOTH, NODE, ''),
    'flat_to_world': (BOTH, NODE, LOOSE + MATH + D3D + 'rb_state.c ' + MAC + 'MacOpenGLUtils.c'),
    'frame_pacing': ((PLAIN,), NODE, ''),
    'fx_migration': (BOTH, NODE, 'src/PC/EffectsCore/FxChannel.c src/PC/EffectsCore/FxCurve_load_obj.c '
                                 'src/PC/EffectsCore/FxTemplate.c'),
    'goodbye': ((PLAIN,), NODE, 'src/web/goodbye.c src/PC/client_mp/cl_input.c src/PC/client_mp/cl_net_chan_mp.c '
                                'src/PC/server_mp/sv_net_chan_mp.c src/PC/qcommon/net_chan_mp.c '
                                'src/PC/qcommon/msg_mp.c src/PC/qcommon/huffman.c'),
    'health_hud': (BOTH, NODE, ''),
    'hosted_server': ((PLAIN,), NODE, '-sNODERAWFS=1'),
    'hunk': (BOTH, NODE, '-pthread -sINITIAL_MEMORY=64MB'),
    'lighting_cubes': (BOTH, NODE, MATH + D3D + 'r_utils.c'),
    'local_packets': (BOTH, NODE, 'src/PC/client_mp/cl_input.c src/PC/qcommon/msg_mp.c src/PC/qcommon/huffman.c'),
    'material_alias': (BOTH, NODE, D3D + 'r_material.c'),
    'menu_response': (BOTH, NODE, 'tests/lp64/ui/menu_client.c src/PC/ui_mp/ui_shared_mp.c src/PC/ui/ui_shared_obj.c '
                                  'src/PC/ui/ui_utils.c src/PC/botlib/l_precomp.c src/PC/botlib/l_script.c '
                                  'src/PC/universal/dvar.c src/PC/universal/q_shared.c src/PC/universal/q_parse.c '
                                  'src/PC/universal/com_shared.c src/PC/qcommon/cmd.c src/PC/client_mp/cl_input.c '
                                  'src/PC/qcommon/msg_mp.c src/PC/qcommon/huffman.c src/web/goodbye.c'),
    'mouse_motion': ((PLAIN,), NODE, '-sUSE_SDL=2'),
    'music_stream': ((PLAIN,), MUSIC, '-fno-lto -DWEB_WASMFS -pthread -sUSE_SDL=2 -sNODERAWFS=1 '
                                      '-sINITIAL_MEMORY=256MB'),
    'polygon_offset': (BOTH, NODE, ''),
    'radar_placement': ((CODX,), NODE, ''),
    'recording_menu': (BOTH, NODE, LOOSE),
    'recording_player': (BOTH, NODE, LOOSE + '-sINITIAL_MEMORY=128MB'),
    'recording_state': (BOTH, NODE, LOOSE + '-sINITIAL_MEMORY=128MB'),
    'render_scale_commands': (BOTH, NODE, LOOSE),
    'render_scale_size': (BOTH, NODE, ''),
    'renderer_commands': (BOTH, NODE, D3D + 'r_cmds.c'),
    's3tc_decode': ((PLAIN,), NODE, ''),
    'sdl_input': (BOTH, NODE, '-fno-lto -sUSE_SDL=2'),
    'shadow_sampler': (BOTH, NODE, ''),
    'sprite_command': (BOTH, NODE, ''),
    'static_dxt': ((PLAIN,), PAGE, MAC + 'CDirect3DSurface.c ' + MAC + 'MacOpenGLUtils.c ' + GL),
    'system_memory': ((PLAIN,), NODE, ''),
    'texture_memory': (BOTH, NODE, ''),
    'texture_state': ((PLAIN,), NODE, ''),
    'uniform_cache': ((PLAIN,), NODE, ''),
    'vertex_remap': ((PLAIN,), NODE, ''),
    'volume_upload': ((PLAIN,), PAGE, MAC + 'CDirect3DVolumeTexture.c ' + MAC + 'CDirect3DDevice.c '
                                      + MAC + 'MacOpenGLUtils.c ' + D3D + 'r_image_load_common.c ' + GL),
    'wavelet_images': (BOTH, NODE, D3D + 'r_image_wavelet.c'),
}
NOT_HERE = 'the CoD2x edition is not in this copy'
BUILT_BY = {
    'archive_check.py': 'archive_check',
    'archive_reads.py': 'archive_reads',
    'download_blocks.py': 'download_blocks',
    'download_no_room.py': 'download_no_room',
    'entity_events.py': 'entity_transforms local_sound looped_fx_host spatial_duration zoom_timing',
    'fx_attachment.py': 'fx_attachment',
    'host_rules.py': 'host_rules',
    'key_wait.py': 'key_wait',
    'map_files.py': 'map_pictures',
    'model_files.py': 'model_files',
    'netchan.py': 'netchan',
    'outside_text.py': 'outside_text',
    'script_errors.py': 'script_errors',
    'script_log.py': 'script_log',
    'server_commands.py': 'server_commands',
    'server_downloads.py': 'file_request message_codes',
    'server_list.py': 'connect_screen download_screen host_commands hud_messages language listbox_scroll menu_pointer '
                      'menu_refresh menu_text profile_settings server_list',
    # export-begin: app
    'server_passwords.mjs': 'server_password',
    # export-end
    'spectator.py': 'fps_overlay head_icons spectator_font',
    'usercmds.py': 'usercmds',
    'voice_playback.py': 'voice_playback voice_render',
}
# export-begin: codx
BUILT_BY['server_list.py'] += ' profile_limits'
# export-end
# The page sends the name of what drew on its canvas, what the program wrote and how it ended to the
# server of this script.
SHELL = '''<!DOCTYPE html><meta charset="utf-8"><title>C test</title><link rel="icon" href="data:,">
<canvas id="canvas"></canvas><script>
let text = '', told = false;
const tell = code => {
  if (told) return;
  told = true;
  let chip = 'nothing';
  try {
    const gl = Module.canvas.getContext('webgl2');
    chip = gl.getParameter(gl.getExtension('WEBGL_debug_renderer_info').UNMASKED_RENDERER_WEBGL);
  } catch (error) { chip = String(error); }
  fetch('/ended?' + code, {method: 'POST', body: 'drawn by ' + chip + '\\n' + text});
};
addEventListener('error', event => { text += event.message + '\\n'; tell(1); });
addEventListener('unhandledrejection', event => { text += event.reason + '\\n'; tell(1); });
var Module = {
  canvas: document.getElementById('canvas'),
  print: line => { text += line + '\\n'; },
  printErr: line => { text += line + '\\n'; },
  onAbort: reason => { text += 'abort ' + reason + '\\n'; tell(1); },
  onExit: tell,
};
</script>{{{ SCRIPT }}}'''


def editions_here(name):
    return [edition for edition in TABLE[name][0] if edition in HERE_ARE]


def wrong_entries():
    """What the table and the folder do not agree about."""
    problems = [f'{name}.c is in the table and not in the folder'
                for name in TABLE if editions_here(name) and not (HERE / f'{name}.c').is_file()]
    problems += [f'{name} needs {path}, which is not there' for name, (_, _, more) in TABLE.items() if editions_here(name)
                 for path in more.split() if path.startswith(('src/', 'tools/')) and not (ROOT / path).is_file()]
    built = {name: script for script, names in BUILT_BY.items() for name in names.split()}
    problems += [f'{name}.c, which {script} builds, is not in the folder'
                 for name, script in built.items() if not (HERE / f'{name}.c').is_file()]
    for name, script in built.items():
        text = (HERE / script).read_text() if (HERE / script).is_file() else ''
        own = Path(script).stem == name and "with_suffix('.c')" in text
        if not (own or re.search(rf"\b{name}\.c\b|'browser/{name}'", text)):
            problems.append(f'{script} does not build {name}.c')
        if name in TABLE:
            problems.append(f'{name}.c is in the table twice')
    problems += [f'{path.name} is not in the table of run_c.py' for path in sorted(HERE.glob('*.c'))
                 if path.stem not in TABLE and path.stem not in built]
    return problems


def output(out, name, edition):
    if TABLE[name][1] == RESUME:
        return out / name / 'check.js'  # the name archive_resume.html loads
    return out / f'{name}-{edition}.{"html" if TABLE[name][1] == PAGE else "js"}'


def run(command, log, **more):
    """How a command ended, 0 for well, with what it wrote in the log."""
    with log.open('a') as stream:
        try:
            return subprocess.run(command, stdout=stream, stderr=subprocess.STDOUT, **more).returncode
        except subprocess.TimeoutExpired:
            stream.write('no end after the time it may take\n')
            return 1


def told(log):
    """What a log holds after the command in its first line."""
    return last_words(log.read_text(errors='replace').partition('\n')[2])


def build(out, name, edition, log):
    _, how, more = TABLE[name]
    target = output(out, name, edition)
    target.parent.mkdir(exist_ok=True)
    target.unlink(missing_ok=True)
    if how == PAGE:
        place = ['-sMIN_WEBGL_VERSION=2', '-sMAX_WEBGL_VERSION=2', '--shell-file', str(out / 'shell.html')]
    elif how == RESUME:
        place = []
    else:
        place = ['-sENVIRONMENT=node,worker' if '-pthread' in more else '-sENVIRONMENT=node',
                 *CHECKED, '--pre-js', str(out / 'unaligned.js')]
    # export-begin: codx
    if name == 'menu_response' and edition == CODX:
        more += ' src/PC/qcommon/cod2x_policy.c'
    # export-end
    command = ['emcc', *FLAGS, *EDITIONS[edition], f'tests/browser/{name}.c', *more.split(), *place, '-o', str(target)]
    log.write_text(' '.join(command) + '\n')
    return run(command, log, cwd=ROOT, timeout=600)


def last_words(text):
    lines = [line for line in text.splitlines() if line.strip()]
    errors = [line for line in lines if re.search(r'error|assert|abort|fail|missing function', line, re.I)]
    return (errors or lines or ['it wrote nothing'])[0][:300]


def menu_music(game, folder):
    """The menu music, taken out of the game's archives into a folder that is deleted after the run."""
    for archive in sorted((game / 'main').glob('*.iwd')):
        with zipfile.ZipFile(archive) as files:
            if MENU_MUSIC in files.namelist():
                music = Path(folder, 'menu.mp3')
                music.write_bytes(files.read(MENU_MUSIC))
                return [str(music)]
    return []


def build_and_run(out, game, job):
    name, edition = job
    how = TABLE[name][1]
    log = out / f'{name}-{edition}.log'
    if build(out, name, edition, log):
        return job, 'failed', 'not built: ' + told(log)
    if how in (PAGE, RESUME):
        return job, 'left out', 'a page, built: run it with --pages'
    if how == MUSIC and not game:
        return job, 'left out', "plays the game's menu music: --game"
    with tempfile.TemporaryDirectory() as folder:
        music = menu_music(game, folder) if how == MUSIC else []
        if how == MUSIC and not music:
            return job, 'failed', f'no archive in {game / "main"} holds {MENU_MUSIC}'
        ended = run(['node', str(output(out, name, edition)), *music], log, cwd=folder, timeout=300)
    return job, 'failed' if ended else 'ran', told(log) if ended else ''


def open_page(browser, out, name, edition):
    """Open one page in a browser of its own and wait for its word."""
    words = queue.Queue()

    class Site(SimpleHTTPRequestHandler):
        def do_POST(self):
            text = self.rfile.read(int(self.headers['Content-Length'])).decode(errors='replace')
            self.send_response(204)
            self.end_headers()
            words.put((self.path.partition('?')[2], text))

        def log_message(self, *args):
            pass

    page = output(out, name, edition)
    log = out / f'{name}-{edition}.page.log'
    log.write_text(f'{page.name}\n')
    with ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(Site, directory=out)) as server, \
            tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as profile:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        process = subprocess.Popen([browser, '--headless=new', '--no-first-run', '--disable-background-networking',
                                    '--disable-component-update', '--disable-sync', '--use-mock-keychain',
                                    '--user-data-dir=' + profile, f'http://127.0.0.1:{server.server_port}/{page.name}'],
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            code, text = words.get(timeout=120)
        except queue.Empty:
            code, text = '1', 'drawn by nothing known\nthe page said nothing for two minutes\n'
        finally:
            process.terminate()
            process.wait()
            server.shutdown()
    with log.open('a') as stream:
        stream.write(text)
    drawn, _, said = text.partition('\n')
    return int(code != '0'), drawn, said


def run_page(browser, out, job):
    name, edition = job
    page = output(out, name, edition)
    if not page.is_file():
        return job, 'failed', 'not built'
    if TABLE[name][1] == PAGE:
        ended, drawn, said = open_page(browser, out, name, edition)
        return job, 'failed' if ended else 'ran', f'{last_words(said)}; {drawn}' if ended else drawn
    log = out / f'{name}-{edition}.page.log'
    log.write_text(f'{page.name}\n')
    (page.parent / 'archive_resume.html').write_bytes((HERE / 'archive_resume.html').read_bytes())
    for mode in ([], ['--ignore-range'], ['--omit-tag'], ['--split-range'], ['--fallback']):
        if run([sys.executable, '-B', str(HERE / 'archive_resume.py'), browser, str(page.parent), *mode],
               log, timeout=180):
            return job, 'failed', ' '.join([*mode, told(log)])
    return job, 'ran', ''


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--out', type=Path, default=ROOT / 'build/web/c-tests')
    parser.add_argument('--only', nargs='+', metavar='NAME', choices=sorted(TABLE), help='these programs alone')
    parser.add_argument('--jobs', type=int, default=3)
    parser.add_argument('--pages', metavar='BROWSER', help='run the pages in this Chrome or Chromium, build nothing')
    parser.add_argument('--game', type=Path, metavar='FOLDER',
                        help="the folder with the game's main folder, for music_stream")
    parser.add_argument('--list', action='store_true')
    args = parser.parse_args()

    problems = wrong_entries()
    jobs = [(name, edition) for name in args.only or TABLE for edition in TABLE[name][0]
            if not args.pages or TABLE[name][1] in (PAGE, RESUME)]
    absent = [job for job in jobs if job[1] not in HERE_ARE]
    jobs = [job for job in jobs if job[1] in HERE_ARE]
    if args.list:
        for name, (_, how, more) in TABLE.items():
            here = editions_here(name)
            print(f'{name}: {", ".join(here)}; {how}; {more}'.rstrip('; ') if here else f'{name}: left out, {NOT_HERE}')
    results = [(f'{name} ({edition})', 'left out', NOT_HERE) for name, edition in absent]
    if not args.list:
        out = args.out.resolve()
        out.mkdir(parents=True, exist_ok=True)
        (out / 'shell.html').write_text(SHELL)
        (out / 'unaligned.js').write_text(UNALIGNED)
        if args.pages:
            work, workers = functools.partial(run_page, args.pages, out), 1
        else:
            work, workers = functools.partial(build_and_run, out, args.game and args.game.resolve()), args.jobs
        with ThreadPoolExecutor(workers) as pool:
            began = time.monotonic()
            for (name, edition), result, reason in pool.map(work, jobs):
                results.append((f'{name} ({edition})', result, reason))
                print(f'{result}: {name} ({edition}){": " + reason if reason else ""}', flush=True)
            print(f'{time.monotonic() - began:.0f} seconds')

    count = {kind: [line for line in results if line[1] == kind] for kind in ('ran', 'failed', 'left out')}
    others = sum(len(names.split()) for names in BUILT_BY.values())
    alone = sum(not editions_here(name) for name in TABLE)
    print(f'\n{len(list(HERE.glob("*.c")))} C files: {len(TABLE)} in the table, {others} built by other scripts'
          + (f'; {alone} of the table are of the CoD2x edition alone and left out here' if alone else ''))
    print(f'{len(jobs) + len(absent)} programs found, {len(count["ran"])} ran, {len(count["failed"])} failed, '
          f'{len(count["left out"])} left out')
    for kind in ('failed', 'left out') if not args.list else ():  # the list has said it above
        for name, _, reason in count[kind]:
            print(f'  {kind}: {name}: {reason}')
    for problem in problems:
        print(f'  {problem}')
    return bool(problems or count['failed'])


if __name__ == '__main__':
    sys.exit(main())
