"""A match hosted in a browser follows the same rules as one hosted on the Mac, in both editions.

  python3 tests/browser/host_rules.py

It plays the server's item touch and the matrix product from their sources, once as the Mac builds them and
once as the browser does, and compares the text both builds take of the animation script's parser.
"""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(root / 'tools'))
from check_trace_guards import BROWSER, NATIVE, built_source  # noqa: E402


def function(name, start):
    text = (root / 'src/PC' / name).read_text(errors='replace')
    first = text.index(start)
    return text[first:text.index('\n}\n', first) + 3]


# The parser, line for line: a condition line without braces fails the same way.
parser = function('bgame/bg_animation_mp.c', '    BG_AnimParseAnimScript(animScriptData_t *scriptData, loadAnim_t *pLoadAnims')
mac, browser = (built_source(parser, build).split() for build in (NATIVE, BROWSER))
assert mac == browser, 'the animation script parser differs'

# The game draws from its own random numbers, never from the C library's.
for path in sorted((root / 'src/PC').rglob('*.c')):
    if path.name != 'com_random.c' and 'speex' not in path.parts:
        code = re.sub(r'/\*.*?\*/|//[^\n]*', '', built_source(path.read_text(errors='replace'), BROWSER), flags=re.S)
        assert not re.search(r'(?<!int )\brand\s*\(', code), f'{path} draws from the C library'

with tempfile.TemporaryDirectory() as temp:
    with (Path(temp) / 'host_rules_source.h').open('w') as stream:
        stream.write(function('universal/com_math.c', 'void MatrixMultiply43(const float (*in1)[3], '
                              'const float (*in2)[3], float (*out)[3])\n{') + function('game_mp/g_active_mp.c', 'void G_TouchTriggers(gentity_t *ent)\n{'))
    results = {}
    for edition, flags in (('mac', ['-DCOD2_X64=1']), ('stock', ['-D__EMSCRIPTEN__=1', '-DNDEBUG']),
                           ('cod2x', ['-D__EMSCRIPTEN__=1', '-DNDEBUG', '-DCOD2_CODX=1'])):
        exe = Path(temp) / edition
        subprocess.run(['cc', '-std=gnu17', '-O1', '-w', '-ffp-contract=off', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=all', *flags,
                        *(f'-I{folder}' for folder in (temp, root / 'src', root / 'src/headers')),
                        str(Path(__file__).with_suffix('.c')), '-o', str(exe)], check=True)
        results[edition] = subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout
        print(f'{edition}: {results[edition]}', end='')
    assert len(set(results.values())) == 1, 'the editions differ'
print('host rules pass')
