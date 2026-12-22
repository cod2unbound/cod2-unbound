#!/usr/bin/env python3
"""Exercise production GL depth-surface transitions with synthetic pixels."""
import argparse
import json
import os
import re
from pathlib import Path
import shlex
import subprocess

ROOT = Path(__file__).resolve().parents[3]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compile-db', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
parser.add_argument('--baseline', help='read production source from a local commit')
parser.add_argument('--alpha-helper', type=Path, help='compare an explicitly saved alpha-AA helper')
parser.add_argument('--alpha-benchmark', action='store_true', help='also run the bounded windowless 5K workload')
args = parser.parse_args()
output = args.output.resolve()
output.mkdir(parents=True, exist_ok=True)
source_dir = ROOT / 'src/Mac/DirectX_9'
(output / 'lp64_alpha_aa.inc').write_bytes((args.alpha_helper or (source_dir / 'lp64_alpha_aa.inc')).read_bytes())
for name in ['CDirect3D.c', 'CDirect3DDevice.c', 'lp64_shader_draw.h']:
    path = 'src/Mac/DirectX_9/' + name
    source = subprocess.check_output(['git', 'show', f'{args.baseline}:{path}'], cwd=ROOT) if args.baseline else (ROOT / path).read_bytes()
    if name == 'CDirect3DDevice.c':
        # Direct calls exercise the unchanged production bodies, including Init.
        # The full exported dispatch table would retain every unrelated device method.
        source, count = re.subn(rb'^fnptr_t vtbl_CDirect3DDevice\[\] = .*?;\n',
                               b'fnptr_t vtbl_CDirect3DDevice[121];\n', source, flags=re.M)
        assert count == 1
    (output / name).write_bytes(source)
entry = next(row for row in json.loads(args.compile_db.read_text())
             if row['file'].endswith('/src/Mac/DirectX_9/CDirect3DDevice.c'))
source_root = entry['file'][:-len('/src/Mac/DirectX_9/CDirect3DDevice.c')]
command = entry.get('arguments') or shlex.split(entry['command'])
flags = [flag.replace(source_root, str(ROOT)) for flag in command[:command.index('-o')]
         if flag != '-DNDEBUG']
abi_object = output / 'macos_cpp_abi.o'
abi_flags = [flag for flag in flags if not flag.startswith('-std=')]
with (output / 'abi-compile.log').open('w') as log:
    subprocess.run([*abi_flags, '-std=c++17', '-fsanitize=address,undefined',
                    '-c', str(ROOT / 'src/platform/macos_cpp_abi.cpp'), '-o', str(abi_object)],
                   cwd=ROOT, stdout=log, stderr=log, check=True)
exe = output / 'depth_surface'
command = [*flags, '-UNDEBUG', '-DGL_SILENCE_DEPRECATION', '-I' + str(output),
           '-I' + str(source_dir), '-ffunction-sections', '-fdata-sections',
           '-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-Wl,-dead_strip',
           '-framework', 'OpenGL', str(ROOT / 'tests/lp64/renderer/depth_surface.c'),
           str(output / 'CDirect3D.c'),
           *[str(source_dir / (name + '.c')) for name in
             ['CDirect3DTexture', 'CDirect3DCubeTexture', 'CDirect3DVolumeTexture',
              'CDirect3DSurface', 'MacOpenGLUtils', 'CVertexArrays',
              'CDirect3DVertexDeclaration', 'CDirect3DVertexBuffer', 'COpenGLVAO', 'CVAOPacket', 'D3DXMath', 'MacOpenGLMath', 'D3DXShader', 'CFence']],
           str(abi_object), '-lc++',
           os.environ.get('COD2_OPENGL_PROVIDER_SOURCE', str(source_dir / 'COpenGL.c')),
           '-o', str(exe)]
(output / 'compile-command.txt').write_text(shlex.join(command) + '\n')
with (output / 'compile.log').open('w') as log:
    subprocess.run(command, cwd=ROOT, stdout=log, stderr=log, check=True)
failed = []
for mode in ['arb', 'fallback']:
    for case in ['texture-caps', 'alpha2', 'alpha4', 'alpha-bounds2', 'alpha-bounds4', 'float', 'wire-bias', 'identity', 'query', 'blend', 'two-sided', 'initial', 'detach', 'detached-draw', 'reattach', 'disabled', 'changed-detached', 'stencil-detached', 'clear-detached', 'clear-attached'] + (['alpha-benchmark'] if args.alpha_benchmark and mode == 'arb' else []):
        env = {**os.environ, 'ASAN_OPTIONS': 'symbolize=0', 'UBSAN_OPTIONS': 'halt_on_error=1',
               'COD2_MAC_SHADER_CACHE': 'synthetic', 'D3D_PROG': '1' if mode == 'arb' else '0'}
        env.pop('COD2_MAC_SHADER_DIAGNOSTICS', None)
        run = subprocess.run([str(exe), mode, case], capture_output=True, text=True, env=env, timeout=60)
        name = mode + '-' + case
        (output / (name + '.log')).write_text(run.stdout + run.stderr)
        print(f'{name}: {run.returncode}', flush=True)
        if run.returncode:
            failed.append(name)
if failed:
    raise SystemExit('Failed: ' + ', '.join(failed))
