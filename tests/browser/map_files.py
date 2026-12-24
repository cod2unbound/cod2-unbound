"""Load damaged picture, material, light and font files through the browser's own loaders.

A map or a mod brings these files along, so every size and offset in them is a
stranger's. The loaders are compiled whole with emcc and the browser's flags,
under AddressSanitizer: a read or write outside a block ends the run. The
files and the answers expected are those of tests/lp64/renderer.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
renderer = 'src/PC/gfx_d3d/'
programs = {
    'pictures': ['tests/browser/map_pictures.c', renderer + 'r_image_load_obj.c', renderer + 'r_image_load_common.c',
                 renderer + 'r_image_wavelet.c'],
    'materials': ['tests/lp64/renderer/material_disk.c'],
    'fonts': ['tests/lp64/renderer/font_disk.c'],
    'lights': ['tests/lp64/renderer/light_loader.c'],
}
lights = ['missing-default', 'missing-other', 'empty', 'images', 'empty-images', 'truncated']
with tempfile.TemporaryDirectory() as folder:
    Path(folder, 'light_loader_source.h').write_text(f'#include "{root / renderer}/r_light_load_obj.c"\n')
    # The programs end without giving their blocks back; only the bounds matter here.
    options = Path(folder, 'options.c')
    options.write_text('const char *__asan_default_options(void) { return "detect_leaks=0"; }\n')
    for name, sources in programs.items():
        program = Path(folder, name + '.js')
        subprocess.run(['emcc', '-O1', '-UNDEBUG', '-w', '-DWEB_BUILD=1', '-DCOD2_FEATURE_NET_HARDENING=1',
                        '-fno-strict-aliasing', '-fwrapv', '-fsanitize=address', '-I' + folder,
                        '-Isrc', '-Isrc/headers', '-Isrc/web/seams', '-I.', *sources, str(options),
                        '-sENVIRONMENT=node', '-sALLOW_MEMORY_GROWTH=1', '-sINITIAL_MEMORY=512MB', '-sSTACK_SIZE=5MB',
                        '-sSUPPORT_LONGJMP=emscripten', '-sERROR_ON_UNDEFINED_SYMBOLS=0', '-sEXIT_RUNTIME=1',
                        '-o', str(program)], cwd=root, check=True)
        for case in lights if name == 'lights' else [None]:
            subprocess.run(['node', str(program), *([case] if case else [])], check=True, timeout=600)
            if case:
                print(f'light file, {case}: as expected', flush=True)
