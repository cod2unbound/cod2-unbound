"""Check which menu and chat input paths the configured browser compiler selects."""
import argparse
import ast
import json
from pathlib import Path
import re
import shlex
import subprocess
import sys


def preprocess(database, source):
    rows = [row for row in database if Path(row["file"]).as_posix().endswith("/" + source)]
    if len(rows) != 1:
        raise ValueError(f"{source}: expected one CMake compile command, found {len(rows)}")
    row, = rows
    args = list(row["arguments"]) if "arguments" in row else shlex.split(row["command"])
    output = args.index("-o")
    del args[output:output + 2]
    args[args.index("-c"):args.index("-c") + 1] = ["-E", "-dD"]
    return subprocess.check_output(args, cwd=row["directory"], text=True)


def check_key_labels(keys, edition):
    # These are single-byte engine strings. See the retail and Steam checks
    # in tests/fixes13/reference.py. Follow the table, not the symbol order.
    def table(name):
        match = re.search(rf'\b{name}\[\d+\]\s*=\s*\{{(.*?)\}}\s*;', keys, re.S)
        if not match:
            raise ValueError(f"{edition}: missing {name}")
        return match[1]

    names = dict(re.findall(r'^const char (str_\w+)\[\]\s*=\s*(".*");', keys, re.M))
    labels = {}
    for symbol, number in re.findall(r'&(str_\w+),\s*(0x[\da-f]+)', table('keynames_localized')):
        code = int(number, 16)
        if 0x80 <= code <= 0x93:
            if symbol not in names or code in labels:
                raise ValueError(f"{edition}: unresolved or duplicate key label {number}")
            labels[code] = ast.literal_eval(names[symbol])
    expected = "µ¿ßàáäåæçèéìñòóöøùúü"
    if labels != dict(enumerate(expected, 0x80)):
        raise ValueError(f"{edition}: unexpected extended key labels")

    french = [ast.literal_eval(s) for s in re.findall(r'^\s*(".*"),', table('frenchNumberKeysMap'), re.M)]
    if french != list("à&é\"'(-è_ç"):
        raise ValueError(f"{edition}: unexpected French number key labels")


def check(build, edition):
    database = json.loads((build / "compile_commands.json").read_text())
    keys = preprocess(database, "src/PC/client_mp/cl_keys_mp.c")
    if not re.search(r"^#define __EMSCRIPTEN__ 1$", keys, re.MULTILINE):
        raise ValueError(f"{edition}: expected an Emscripten compile command")
    check_key_labels(keys, edition)
    handlers = re.findall(r"\buiWantsKey\s*=\s*([^;]+);", keys)
    expected = "bypassMouseInput?UI_checkKeyExec(key):1"
    if [re.sub(r"\s+", "", expr) for expr in handlers] != [expected]:
        raise ValueError(f"{edition}: unexpected retail menu key handler {handlers!r}")
    chat = preprocess(database, "src/PC/cgame_mp/cg_servercmds_mp.c")
    # Match the call at the localization boundary, excluding header declarations.
    protected = re.findall(r"\bSEH_LocalizeTextMessage\s*\(\s*Cod2x_EscapeChatPlaceholder\s*\(", chat)
    stock = re.findall(r"\bSEH_LocalizeTextMessage\s*\(\s*CG_Argv\s*\(\s*1\s*\)", chat)
    if (len(protected), len(stock)) != ((1, 0) if edition == "cod2x" else (0, 1)):
        raise ValueError(f"{edition}: unexpected protected/direct chat localization counts "
                         f"{len(protected)}/{len(stock)}")
    print(f"{edition}: retail menu key routing, key labels and chat localization passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stock", type=Path, required=True)
    parser.add_argument("--cod2x", type=Path, required=True)
    options = parser.parse_args()
    try:
        for edition, build in vars(options).items():
            check(build, edition)
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
