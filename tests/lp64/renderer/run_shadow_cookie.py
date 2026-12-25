#!/usr/bin/env python3
"""Check that shadow cookies are drawn where they are looked up, on both target layouts.

--baseline takes the production sources from an earlier commit."""
import argparse
import os
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--baseline')
args = parser.parse_args()


def source(path):
    if args.baseline:
        return subprocess.check_output(['git', 'show', f'{args.baseline}:{path}'], cwd=ROOT, text=True)
    return (ROOT / path).read_text()


def blur_ranges(defines):
    """The texture arguments of the two blur draws after the preprocessor."""
    text = source('src/PC/gfx_d3d/rb_backend.c')
    body = text[text.index('static void RB_BlurShadowCookieCmd(GfxRenderCommandExecState *execState)\n{'):]
    body = body[:body.index('\n}\n')]
    out = subprocess.run(['clang', '-E', '-P', '-include', str(ROOT / 'src/headers/cod2_platform.h'), '-x', 'c', *defines, '-'], input=body, text=True,
                         capture_output=True, check=True).stdout
    number = r'([0-9.]+f)'
    found = re.findall(r'screenHeight - 2\.0f,\s*' + r',\s*'.join([number] * 4), out)
    assert len(found) == 2, found
    return '{' + ','.join('{' + ','.join(row) + '}' for row in found) + '}'


failed = False
with tempfile.TemporaryDirectory(prefix='shadow-cookie-') as tmp:
    production = Path(tmp) / 'PC/gfx_d3d/r_shadowcookie.c'
    production.parent.mkdir(parents=True)
    production.write_text(source('src/PC/gfx_d3d/r_shadowcookie.c'))
    for name, native, d3d9 in (('opengl', 0, 0), ('windows-d3d9', 1, 1), ('mac-d3d9', 0, 1)):
        defines = ['-DCOD2_X64=1', f'-DCOD2_WINDOWS_NATIVE={native}', f'-DCOD2_WIN32_D3D9={d3d9}']
        exe = Path(tmp) / name
        subprocess.run([
            'clang', '-std=gnu11', '-g', '-ffp-contract=off', *defines,
            '-DSHADOW_BLUR_RANGES=' + blur_ranges(defines), '-I' + tmp, '-Isrc', '-Isrc/headers',
            '-Wno-deprecated-non-prototype', '-Wno-incompatible-pointer-types', '-Wno-typedef-redefinition',
            '-Wno-duplicate-decl-specifier', '-Wno-ignored-attributes', '-ffunction-sections', '-Wl,-dead_strip',
            '-fsanitize=address,undefined', 'tests/lp64/renderer/shadow_cookie.c', '-o', str(exe)
        ], cwd=ROOT, check=True)
        result = subprocess.run([str(exe)], env={**os.environ, 'ASAN_OPTIONS': 'symbolize=0'})
        print(f'{name}: {"passed" if not result.returncode else "FAILED"}', flush=True)
        failed |= bool(result.returncode)
raise SystemExit(failed)
