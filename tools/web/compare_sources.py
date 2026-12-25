#!/usr/bin/env python3
"""Do two source trees compile to the same code under one build's compile commands?

    compare_sources.py COMPILE_DB OLD_TREE NEW_TREE [--asm] [--jobs N] [--only SUBSTR ...]

Every translation unit in the compile database (whose paths point into the tree
the database was made from) is preprocessed from OLD_TREE and from NEW_TREE with
the same command. Units whose preprocessed text differs are, with --asm, also
compiled to assembly from both trees and compared. Names built from __LINE__
are masked in the preprocessed comparison only; the assembly comparison is exact
except for the tree paths themselves.

This is the quick check while editing; tools/web/check_platforms_unchanged.sh
builds and compares the real programs.
"""
import argparse
import json
import re
import shlex
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path


def arguments(entry):
    args = shlex.split(entry["command"]) if "command" in entry else list(entry["arguments"])
    out, skip = [], False
    for arg in args:
        if skip:
            skip = False
            continue
        if arg in ("-o", "-MF", "-MT", "-MQ"):
            skip = True
            continue
        if arg in ("-c", "-MD", "-MMD"):
            continue
        out.append(arg)
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("compile_db", type=Path)
    parser.add_argument("old", type=Path)
    parser.add_argument("new", type=Path)
    parser.add_argument("--asm", action="store_true", help="compile units whose text differs and compare the code")
    parser.add_argument("--jobs", type=int, default=6)
    parser.add_argument("--only", nargs="*", default=[], help="only units whose path contains one of these")
    args = parser.parse_args()
    entries = json.loads(args.compile_db.read_text())
    source_root = Path(entries[0]["file"]).resolve()
    # The tree the database points into: the longest common prefix holding src/.
    tree = next((str(p) for p in source_root.parents if (p / "src").is_dir() and (p / "CMakeLists.txt").is_file()), None)
    if tree is None:
        raise SystemExit("cannot find the source tree of the compile database")
    build = str(args.compile_db.resolve().parent)
    old, new = str(args.old.resolve()), str(args.new.resolve())

    def run(entry, root, mode):
        def move(arg):
            if build in arg:
                return arg
            return arg.replace(tree + "/", root + "/")
        cmd = [move(a) for a in arguments(entry)]
        extra = ["-E", "-P", "-w"] if mode == "pp" else ["-S", "-o", "-", "-w", "-g0"]
        result = subprocess.run(cmd + extra, capture_output=True, cwd=entry["directory"])
        out = result.stdout.replace(root.encode(), b"TREE")
        if mode == "pp":
            out = re.sub(rb"(cod2_(?:off|size)_assert_|_assert_line_)\d+", rb"\1N", out)
        return result.returncode, out, result.stderr[-400:]

    def one(entry):
        name = entry["file"]
        if not name.startswith(tree + "/") or name.startswith(build + "/"):
            return None
        relative = name[len(tree) + 1:]
        if args.only and not any(s in relative for s in args.only):
            return None
        a, b = run(entry, old, "pp"), run(entry, new, "pp")
        if a[0] or b[0]:
            return relative, "ERROR", (b[2] or a[2]).decode("latin1", "replace").strip().splitlines()[-1:]
        if a[1] == b[1]:
            return relative, "same text", None
        if not args.asm:
            return relative, "text differs", None
        a, b = run(entry, old, "asm"), run(entry, new, "asm")
        if a[0] or b[0]:
            return relative, "ERROR", (b[2] or a[2]).decode("latin1", "replace").strip().splitlines()[-1:]
        return relative, "same code" if a[1] == b[1] else "CODE DIFFERS", None

    with ThreadPoolExecutor(args.jobs) as pool:
        results = [r for r in pool.map(one, entries) if r]
    counts = {}
    for relative, kind, detail in sorted(results):
        counts[kind] = counts.get(kind, 0) + 1
        if kind != "same text":
            print(f"{kind}: {relative}" + (f"  {detail}" if detail else ""))
    print(", ".join(f"{n} {k}" for k, n in sorted(counts.items())))
    return 1 if counts.get("CODE DIFFERS") or counts.get("ERROR") or (counts.get("text differs") and not args.asm) else 0


if __name__ == "__main__":
    sys.exit(main())
