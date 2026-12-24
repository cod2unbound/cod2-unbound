"""Repeat failing script calls in the browser's own compiler and interpreter.

A mod's script can fail in any instruction, thousands of times in a match. The
script engine is compiled whole with emcc and the browser's flags and runs the
scripts of tests/lp64/script/f1_error_recovery.c: after each error it has to
finish the instruction, leave no operand on the stack and leak no variable.
"""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
flags = ['-O1', '-UNDEBUG', '-w', '-DWEB_BUILD=1', '-DCOD2_PORT_DEBUG=0', '-DCOD2_FEATURE_NET_HARDENING=1',
         '-fno-strict-aliasing', '-fwrapv', '-Wno-incompatible-function-pointer-types',
         '-Isrc', '-Isrc/headers', '-Isrc/web/seams', '-I.', '-iquote', 'src/PC/script']
cases = ['builtin', 'builtin-many', 'method', 'entity-method', 'entity-method-many', 'nested', 'partial', 'partial-method',
         'partial-nested', 'field-generic', 'field-self', 'field-compound', 'field-self-compound']


def expanded(path):
    return subprocess.run(['emcc', *flags, '-iquote', str(Path(path).parent), '-E', '-P', path],
                          cwd=root, capture_output=True, text=True, check=True).stdout


def function(text, name):
    start = re.search(r'^.*\b' + name + r'\([^;{]*\)\s*\{', text, re.M).start()
    depth = 0
    for token in re.finditer(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[{}]', text[start:]):
        depth += {'{': 1, '}': -1}.get(token[0], 0)
        if token[0] == '}' and not depth:
            return text[start:start + token.end()] + '\n'
    raise ValueError(name)


with tempfile.TemporaryDirectory() as folder:
    out = Path(folder)
    game = expanded('src/PC/game_mp/g_scr_main_mp.c')
    names = ['GScr_MapRestart', 'GScr_LoadMap', 'GScr_ExitLevel', 'GScr_LoadScriptFunction', 'GScr_LoadGameTypeScript',
             'Scr_RandomInt']
    (out / 'stop_vm_features.h').write_text('#define STOP_VM_CALLBACK_IMPLEMENTED 0\n')
    (out / 'stop_vm_game.h').write_text('#define STOP_VM_CALLBACK_IMPLEMENTED 0\n' + ''.join(function(game, n) for n in names))
    (out / 'stop_vm_debug.h').write_text('')
    (out / 'stop_vm_errors.h').write_text(function(expanded('src/PC/qcommon/common.c'), 'Com_Error') +
                                         function(expanded('src/PC/script/scr_parser.c'), 'RuntimeError'))
    sources = ['tests/browser/script_errors.c', 'src/PC/game_mp/g_spawn_mp.c',
               *(f'src/PC/script/scr_{n}.c' for n in ('main', 'compiler', 'yacc', 'parsetree', 'vm', 'variable', 'stringlist',
                                                      'memorytree', 'tempmemory'))]
    program = out / 'script_errors.js'
    subprocess.run(['emcc', *flags, '-I' + folder, '-fsanitize=address', *sources, '-sENVIRONMENT=node',
                    '-sALLOW_MEMORY_GROWTH=1', '-sINITIAL_MEMORY=512MB', '-sSTACK_SIZE=5MB', '-sEXIT_RUNTIME=1',
                    '-sERROR_ON_UNDEFINED_SYMBOLS=0', '-o', str(program)], cwd=root, check=True)
    failed = []
    for case in sys.argv[1:] or cases:
        run = subprocess.run(['node', str(program), case], capture_output=True, text=True, timeout=300)
        if run.returncode or case not in run.stdout:
            failed.append(case)
            print('FAIL', case, (run.stdout + run.stderr)[-1500:])
    print(f'script errors: {len(sys.argv[1:] or cases) - len(failed)} of {len(sys.argv[1:] or cases)}')
    sys.exit(bool(failed))
