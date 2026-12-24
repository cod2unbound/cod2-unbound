"""Load damaged model and animation files, and a mod's texts, through the browser's own loaders.

A map or a mod brings these files along, so every count in them is a
stranger's. The loaders are compiled whole with emcc and the browser's flags,
under AddressSanitizer: a read or write outside a block ends the run.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
sources = ['tests/browser/model_files.c', 'src/PC/xanim/xmodel_load_obj.c', 'src/PC/xanim/xanim_load_obj.c',
           'src/PC/xanim/xmodel.c', 'src/PC/gfx_d3d/r_xsurface_load_obj.c', 'src/PC/xanim/dobj.c',
           'src/PC/stringed/stringed_ingame.c']
with tempfile.TemporaryDirectory() as folder:
    program = Path(folder, 'model_files.js')
    subprocess.run(['emcc', '-O1', '-UNDEBUG', '-w', '-DWEB_BUILD=1', '-DCOD2_FEATURE_NET_HARDENING=1',
                    '-fno-strict-aliasing', '-fwrapv', '-fsanitize=address', '-Isrc', '-Isrc/headers', '-Isrc/web/seams', '-I.',
                    *sources, '-sENVIRONMENT=node', '-sALLOW_MEMORY_GROWTH=1', '-sINITIAL_MEMORY=512MB',
                    '-sSTACK_SIZE=5MB', '-sSUPPORT_LONGJMP=emscripten', '-sERROR_ON_UNDEFINED_SYMBOLS=0', '-o', str(program)],
                   cwd=root, check=True)
    # Two bones of one name used to hang the search for a parent.
    subprocess.run(['node', str(program)], check=True, timeout=600)
