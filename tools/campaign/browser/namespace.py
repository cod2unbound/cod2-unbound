"""Give the statically linked mission interpreter its own symbol namespace."""
from pathlib import Path
import re
import subprocess
import sys


def private_symbols(listing):
    private = False
    for line in listing.splitlines():
        if line.endswith(':'):
            private = bool(re.search(r'(?:^|[/(: ])(?:script|scr_\w+|save_vm|wasm_parser)\.c\.o\)?:$', line))
        elif private:
            fields = line.split()
            if len(fields) >= 2 and fields[-2] in ('B', 'D', 'R', 'T', 'C', 'S'):
                name = fields[-1]
                if not name.startswith(('Sp', 'Mission')) and re.fullmatch(r'\w+', name):
                    yield name


if __name__ == '__main__':
    nm, archive, output = sys.argv[1:]
    table = subprocess.check_output([nm, '-g', '--defined-only', archive], text=True)
    symbols = set(private_symbols(table))
    # These engine callbacks live outside the compiler sources.
    symbols.update(('Scr_GetObjectField', 'Scr_SetObjectField'))
    if not {'Scr_Init', 'SL_ConvertToString', 'scrVarPub', 'yychar', 'CompileError'} <= symbols:
        raise SystemExit('Could not identify the private mission compiler in the archive.')
    Path(output).write_text('#define SP_PRIVATE_VM 1\n' + ''.join(f'#ifndef {name}\n#define {name} SpPrivate_{name}\n#endif\n' for name in sorted(symbols)))
