"""Run one script in the desktop's and in the browser's script engine and compare the logs.

  python3 tests/browser/script_log.py            the browser's engine, needs emcc
  python3 tests/browser/script_log.py --desktop  the desktop's dedicated server's engine
  python3 tests/browser/script_log.py --write    write what the desktop's engine says to script_log.txt
  python3 tests/browser/script_log.py --load     only time a frame of 64 players' scripts

script_log.gsc goes through every operator, call, wait, event, switch and error.
Both engines have to print script_log.txt line for line: values with their exact
bits, errors with their place, and the order of all instructions. The browser's
engine is built like the game (-O3 -flto) and runs on a second thread, as there.
"""
import argparse
import difflib
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('--desktop', action='store_true')
parser.add_argument('--write', action='store_true')
parser.add_argument('--load', action='store_true')
args = parser.parse_args()
desktop = args.desktop or args.write
common = ['-UNDEBUG', '-w', '-Wno-incompatible-function-pointer-types', '-DCOD2_PORT_DEBUG=0', '-DCOD2_FEATURE_NET_HARDENING=1', '-fno-strict-aliasing', '-fwrapv',
          '-Isrc', '-Isrc/headers', '-I.', '-iquote', 'src/PC/script']
if desktop:
    compiler = ['cc', '-std=gnu11', '-O2', *common, '-DCOD2_X64=1', '-DDEDICATED=1', '-DCOD2_RELEASE_VERSION="0"']
else:
    compiler = ['emcc', '-O3', '-flto', '-pthread', *common, '-DWEB_BUILD=1', '-Isrc/web/seams']
broken = {
    'unknown function': 'main() { nobody(1); }',
    'unknown method': 'main() { level nobody(1); }',
    'unknown script function': 'main() { other::nobody(); }',
    'bad syntax': 'main() { a = ; }',
    'unset variable': 'main() { log(a); }',
    'two cases': 'main() { switch (1) { case 1: break; case 1: break; } }',
    'two defaults': 'main() { switch (1) { default: break; default: break; } }',
    'default without break, then a new variable': 'main() { switch (1) { default: log(1); } x = 1; }',
    'break outside': 'main() { break; }',
    'two functions': 'main() {} main() {}',
}


def expanded(path):
    return subprocess.run([*compiler, '-iquote', str(Path(path).parent), '-E', '-P', path],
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
    script = (root / 'tests/browser/script_log.gsc').read_text()
    (out / 'script_log_text.h').write_text('static const char scriptLogText[] =\n' + '\n'.join(
        json.dumps(line + '\n') for line in script.split('\n')) + ';\n')
    # Every instruction is counted where the interpreter fetches it.
    machine = (root / 'src/PC/script/scr_vm.c').read_text()
    fetch = 'unsigned int opcode = *(const unsigned char *)pos++;\n'
    if machine.count(fetch) != 1:
        sys.exit('script_log.py: the interpreter fetches its instructions elsewhere now')
    if not args.load:
        machine = 'extern void Host_Opcode(unsigned int opcode);\n' + machine.replace(fetch, fetch + 'Host_Opcode(opcode);\n')
    (out / 'scr_vm_counted.c').write_text(machine)
    sources = ['tests/browser/script_log.c', str(out / 'scr_vm_counted.c'),
               *(f'src/PC/script/scr_{n}.c' for n in ('main', 'compiler', 'yacc', 'parsetree', 'variable', 'stringlist',
                                                      'memorytree', 'tempmemory'))]
    if desktop:
        program = [str(out / 'script_log')]
        dead = '-Wl,-dead_strip' if sys.platform == 'darwin' else '-Wl,--gc-sections'
        extra = ['-ffunction-sections', '-fdata-sections', dead, '-lm', '-o', program[0]]
    else:
        program = ['node', str(out / 'script_log.js')]
        extra = ['-sENVIRONMENT=node,worker', '-sPROXY_TO_PTHREAD=1', '-sPTHREAD_POOL_SIZE=3', '-sALLOW_MEMORY_GROWTH=1',
                 '-sINITIAL_MEMORY=256MB', '-sSTACK_SIZE=5242880', '-sEXIT_RUNTIME=1', '-sERROR_ON_UNDEFINED_SYMBOLS=0',
                 '-Wl,--allow-multiple-definition', '-o', program[1]]
    subprocess.run([*compiler, '-I' + folder, *sources, *extra], cwd=root, check=True)
    if args.load:
        for _ in range(5):
            subprocess.run([*program, 'load'], check=True, timeout=600)
        sys.exit()
    log = subprocess.run(program, capture_output=True, text=True, timeout=300)
    lines = log.stdout.splitlines()
    if log.returncode:
        lines.append(f'ended with {log.returncode}: {log.stderr[-1500:]}')
    lines += ['== developer', *subprocess.run([*program, 'developer'], capture_output=True, text=True, timeout=60).stdout.splitlines()]
    for name, text in broken.items():
        run = subprocess.run([*program, 'compile', text], capture_output=True, text=True, timeout=60)
        lines += [f'== {name}', *run.stdout.splitlines()]
expected = root / 'tests/browser/script_log.txt'
if args.write:
    expected.write_text('\n'.join(lines) + '\n')
    print(f'{len(lines)} lines written')
    sys.exit()
difference = list(difflib.unified_diff(expected.read_text().splitlines(), lines, 'script_log.txt', 'this engine', lineterm='', n=1))
print('\n'.join(difference[:80]))
print(f"{'desktop' if desktop else 'browser'}: {len(lines)} lines, {'every one as expected' if not difference else 'NOT the same'}")
sys.exit(bool(difference))
