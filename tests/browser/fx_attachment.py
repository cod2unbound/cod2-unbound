#!/usr/bin/env python3
"""Check wasm32 muzzle attachments, cylinder particle axes and line texture coordinates."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

from entity_events import ROOT, compile_object, extract_function, link


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path, help='CMake build with compile_commands.json')
    args = parser.parse_args()
    database = json.loads((args.build / 'compile_commands.json').read_text())
    fx = 'src/PC/EffectsCore/FxUtil.c'
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp)
        sources = (fx, 'src/PC/universal/com_math.c', 'build/web_gen/data.c')
        objects = []
        for source in sources:
            obj = out / (Path(source).stem + '.o')
            unit = ROOT / source
            if source == fx:
                # The initializer is static. Expose it only in this test translation unit.
                unit = out / 'particle.c'
                unit.write_text(f'''#include "{ROOT / fx}"
void test_particle_axis(EffectPrimitive *prim, vec_t *out, const vec_t *origin, vec3_t *axis)
{{
    FX_CalcOriginAndAxis(prim, out, origin, axis);
}}
''')
            compile_object(database, source, unit, obj)
            objects.append(obj.name)
        cmd = compile_object(database, fx, ROOT / 'tests/browser/fx_attachment.c', out / 'test.o')
        link(cmd, out, 'attachment.js', 'test.o', *objects)
        subprocess.run(['node', 'attachment.js'], cwd=out, check=True)

        tess = 'src/PC/gfx_d3d/rb_tess.c'
        entity = extract_function((ROOT / tess).read_text(), 'RB_TessEntity')
        (out / 'sprite_entity_source.h').write_text(entity + '\n')
        cmd = compile_object(database, tess, ROOT / 'tests/online/sprite_entity.c', out / 'line.o')
        link(cmd, out, 'line.js', 'line.o')
        subprocess.run(['node', 'line.js'], cwd=out, check=True)


if __name__ == '__main__':
    main()
