"""Find calls that the optimised browser build would replace with a trap.

  python3 tests/browser/call_types.py            both editions, needs emcc and cmake
  python3 tests/browser/call_types.py --self-test  only the checker itself, needs emcc

Two files can declare one function differently: it returns a char, the caller
expects an int. Without link-time optimisation that works, because both are the
same type in WebAssembly, and the linker has no complaint. With -flto, as the
game is built, the call becomes an unreachable instruction and the game stops
there. This asks the compiler for its view of every source file of the game and
compares each call with the definition it reaches. It ends with an error when a
call differs in the number of values, or in one that is not of the same size.
"""
import argparse
import concurrent.futures
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('--self-test', action='store_true')
parser.add_argument('--jobs', type=int, default=min(4, os.cpu_count() or 1))
args = parser.parse_args()

NAME = r'@(?:"([^"]+)"|([\w.$]+))\('
TYPE = re.compile(r'(?<![\w%.@])(ptr|void|float|double|i\d+|<\d+ x \w+>|%[\w."]+|\{[^}]*\}|\[\d+ x [^\]]+\])(?=[\s,*]|$)')
# An address and a 32-bit number are the same to the linker.
SAME = {'ptr': 'i32'}


def inside(text, start):
    depth = 0
    for i in range(start, len(text)):
        depth += {'(': 1, ')': -1}.get(text[i], 0)
        if not depth:
            return text[start + 1:i]
    raise ValueError(text)


def pieces(text):
    found, depth, piece = [], 0, ''
    for character in text:
        depth += {'(': 1, '[': 1, '{': 1, '<': 1, ')': -1, ']': -1, '}': -1, '>': -1}.get(character, 0)
        if character == ',' and not depth:
            found.append(piece)
            piece = ''
        else:
            piece += character
    return [p.strip() for p in [*found, piece] if p.strip()]


def kind(text):
    if text == '...':
        return text
    found = TYPE.search(text)
    if not found:
        raise ValueError(f'call_types.py: a type it does not know: {text}')
    return SAME.get(found[1], found[1])


def read(code):
    """The definitions and the direct calls of one file: name, result, values."""
    defined, called, function = {}, [], ''
    for line in code.splitlines():
        if line.startswith('define '):
            name = re.search(NAME, line)
            function = name[1] or name[2]
            local = bool(re.match(r'define (?:internal|private) ', line))
            defined[function] = (local, kind(line[7:name.start()]), [kind(p) for p in pieces(inside(line, name.end() - 1))])
        elif line.startswith('  '):
            call = re.search(r'\b(?:call|invoke) (.*?)' + NAME, line)
            if call and not (call[2] or call[3]).startswith('llvm.'):
                values = pieces(inside(line, call.end() - 1))
                called.append((function, call[2] or call[3], kind(re.sub(r'\(.*', '', call[1])), [kind(p) for p in values]))
    return defined, called


def differs(definition, result, values):
    _, wanted, parameters = definition
    if parameters and parameters[-1] == '...':
        return values[:len(parameters) - 1] != parameters[:-1]
    return values != parameters or (result != wanted and 'void' not in (result, wanted))


def compare(files):
    """files: {source: LLVM text}. One line for each call that would be a trap."""
    known = {source: read(code) for source, code in files.items()}
    everywhere = {}
    for source, (defined, _) in known.items():
        everywhere.update({name: (source, d) for name, d in defined.items() if not d[0]})
    found, calls = [], 0
    for source, (defined, called) in known.items():
        for function, name, result, values in called:
            place, definition = (source, defined[name]) if name in defined else everywhere.get(name, (None, None))
            calls += definition is not None
            if definition and differs(definition, result, values):
                found.append(f'{source}: {function} calls {name} as {result} ({", ".join(values)}), '
                             f'{place} defines {definition[1]} ({", ".join(definition[2])})')
    return sorted(set(found)), calls


def view(command, folder):
    """Compile one file as the build does, but stop at the compiler's own text."""
    words, kept, skip = shlex.split(command), [], False
    for word in words:
        if skip or word in ('-c', '-flto'):
            skip = False
        elif word == '-o':
            skip = True
        else:
            kept.append(word)
    run = subprocess.run([*kept, '-S', '-emit-llvm', '-Xclang', '-disable-llvm-passes', '-w', '-o', '-'],
                         cwd=folder, capture_output=True, text=True)
    if run.returncode:
        sys.exit(f'call_types.py: {shlex.join(kept[-2:])} does not compile\n{run.stderr[-2000:]}')
    return run.stdout


def self_test(folder):
    texts = {'a.c': 'extern int byte(void); extern void number(_Bool); extern int fine(int); extern int count(int);\n'
                    'extern int address(int); extern void ignored(void); extern int print(const char *, ...);\n'
                    'static int local(int a) { return a; }\n'
                    'int caller(int a) { number(a); ignored(); print("", 1, 2.0); return byte() + fine(a) + count(a) + address(a) + local(a); }\n',
             'b.c': 'unsigned char byte(void) { return 1; } void number(int a) {} int fine(int a) { return a; }\n'
                    'int count(int a, int b) { return a + b; } char *address(char *a) { return a; } int ignored(void) { return 1; }\n'
                    'int print(const char *a, ...) { return 0; } static char local(int a, int b) { return 1; } int use(void) { return local(1, 2); }\n'}
    for name, text in texts.items():
        (Path(folder) / name).write_text(text)
    found, _ = compare({name: view(f'emcc -O3 -flto -c {name} -o x.o', folder) for name in texts})
    names = [line.split(' calls ')[1].split()[0] for line in found]
    if names != ['byte', 'count', 'number']:
        sys.exit('call_types.py: the checker itself is wrong, it found\n' + '\n'.join(found))
    print('checker: finds the three wrong calls of eight')


with tempfile.TemporaryDirectory() as folder:
    self_test(folder)
    if args.self_test:
        sys.exit()
    wrong = False
    for edition, more in {'stock': [], 'cod2x': ['-DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1']}.items():
        build = Path(folder) / edition
        made = subprocess.run(['emcmake', 'cmake', '-S', str(root), '-B', str(build), '-DCMAKE_BUILD_TYPE=Release',
                               '-DCOD2_WEB_WASMFS=ON', '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON', *more], capture_output=True, text=True)
        if made.returncode:
            sys.exit(made.stderr[-3000:])
        sources = json.loads((build / 'compile_commands.json').read_text())
        with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
            texts = list(pool.map(lambda s: view(s['command'], s['directory']), sources))
        found, calls = compare({os.path.relpath(s['file'], root): text for s, text in zip(sources, texts)})
        print('\n'.join(found))
        print(f'{edition}: {len(sources)} files, {calls} calls, {len(found)} of them would be a trap')
        wrong |= bool(found) or not calls
sys.exit(wrong)
