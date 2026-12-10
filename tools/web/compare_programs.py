#!/usr/bin/env python3
"""Compare two snapshots of one build configuration: every object and every program.

    compare_programs.py --kind macho|pe|wasm BASE_DIR HEAD_DIR [--explain CMD] [--details DIR]

A snapshot holds the build's objects under their build-relative paths and the
linked programs at its top level. Objects that differ are explained by
disassembling (or, for LLVM bitcode, by printing the IR of) both sides with
--explain, a command with {} for the file, and naming the functions whose
text changed. Programs are compared byte for byte after the platform's
build-time stamps are cleared (the PE header's date and checksum); there is
no stamp in Mach-O or wasm output. Mach-O and PE programs are disassembled
too. With --objdump, an object whose code is the same is checked section by
section; one that differs only in debug sections (DWARF, unwind tables of
PE) is counted apart and does not fail the comparison. For wasm, whose
program keeps no function names, every function of every object is also
compared wherever it is defined, so code moved between files is told apart
from code that changed.

Exit status 0 when every object and program is the same, 1 otherwise.
"""
import argparse
import difflib
import hashlib
import re
import shlex
import struct
import subprocess
import sys
from pathlib import Path

OBJECT_SUFFIXES = (".o", ".obj")


def digest(data):
    return hashlib.sha256(data).hexdigest()


def pe_normalised(data):
    """Clear TimeDateStamp and CheckSum, which the MinGW linker sets on every link."""
    if data[:2] != b"MZ":
        return data
    data = bytearray(data)
    header = struct.unpack_from("<I", data, 0x3C)[0]
    if data[header:header + 4] != b"PE\0\0":
        return bytes(data)
    struct.pack_into("<I", data, header + 8, 0)
    optional = header + 24
    struct.pack_into("<I", data, optional + 64, 0)
    return bytes(data)


LABEL = {
    "macho": re.compile(r"^(?:[0-9a-f]+ )?<?(_?[A-Za-z_][\w.$]*)>?:$"),
    "pe": re.compile(r"^[0-9a-f]+ <([^>]+)>:$"),
    "wasm": re.compile(r"^define [^@]*@\"?([^\"(]+)\"?\("),
}


def explain(command, path, kind):
    """Return {function: [lines]} for one object, with addresses removed."""
    args = [part.replace("{}", str(path)) for part in shlex.split(command)]
    text = subprocess.run(args, capture_output=True, text=True, errors="replace").stdout
    functions, current = {}, "(file)"
    for line in text.splitlines():
        match = LABEL[kind].match(line.strip())
        if match:
            current = match.group(1)
            functions.setdefault(current, [])
            continue
        if kind == "wasm":
            # A function ends at its closing brace; comments (inferred attributes) are skipped.
            if line.startswith(("; ModuleID", "source_filename", ";")):
                continue
            if line == "}":
                functions.setdefault(current, []).append(line)
                current = "(file)"
                continue
            line = re.sub(r"!\d+", "!N", line)
            line = re.sub(r"#\d+", "#N", line)
            # Private constants are numbered per file (@.str.12, @__const.f.x.3).
            line = re.sub(r"(@\.?[\w.]*?)\.\d+\b", r"\1.N", line)
        else:
            # GNU objdump puts each function in its own section: their order is layout.
            if line.startswith(("Disassembly of section", "/")) or line.strip().endswith("file format pe-x86-64"):
                continue
            line = re.sub(r"^\s*[0-9a-f]+:\s*", "", line)
            line = re.sub(r"\b0x[0-9a-f]+\b|\b[0-9a-f]{6,}\b", "ADDR", line)
            # The disassembler names the nearest symbol of an unrelocated address,
            # which moves with the layout of the file's data, not with its code.
            line = re.sub(r"<[^>]*>", "<SYM>", line)
            # A target's offset moves with everything before it in the section.
            line = re.sub(r"\b[0-9a-f]+ <SYM>", "ADDR <SYM>", line)
        functions.setdefault(current, []).append(line)
    return functions


DEBUG_SECTION = re.compile(r"debug|DWARF|__apple_|\.pdata|\.xdata", re.I)


def sections(path, objdump):
    """The object's non-debug section contents and relocations, as objdump prints them."""
    out = {}
    for flags in ("-s", "-r"):
        text = subprocess.run([objdump, flags, str(path)], capture_output=True, text=True,
                              errors="replace").stdout
        current = None
        for line in text.splitlines():
            head = re.match(r"^(?:Contents of section|RELOCATION RECORDS FOR) \[?([^\]:]+)\]?:", line)
            if head:
                current = None if DEBUG_SECTION.search(head.group(1)) else f"{flags} {head.group(1)}"
                if current:
                    out[current] = []
                continue
            if current:
                # Section addresses move with the debug sections that precede them;
                # a zero-fill section keeps only its size.
                skipped = re.match(r"^<skipping contents of \w+ section at \[([0-9a-f]+), ([0-9a-f]+)\)>", line)
                if skipped:
                    line = f"zero-fill {int(skipped.group(2), 16) - int(skipped.group(1), 16)} bytes"
                elif flags == "-s":
                    line = re.sub(r"^\s*[0-9a-f]+ ", "", line)
                out[current].append(line)
    return out


def by_function(args, left, right):
    """Every function of every object, wherever it is defined: a moved function is the same."""
    def gather(files):
        functions = {}
        for name, path in files.items():
            if name.endswith(OBJECT_SUFFIXES):
                for function, body in explain(args.explain, path, args.kind).items():
                    if function != "(file)":
                        functions.setdefault(function, []).append(tuple(body))
        return {f: sorted(bodies) for f, bodies in functions.items()}
    old, new = gather(left), gather(right)
    added = sorted(new.keys() - old.keys())
    removed = sorted(old.keys() - new.keys())
    changed = sorted(f for f in old.keys() & new.keys() if old[f] != new[f])
    out = [f"BY FUNCTION: {len(old.keys() & new.keys()) - len(changed)} functions the same wherever they are "
           f"defined, {len(changed)} changed, {len(added)} added, {len(removed)} removed"]
    for title, names in (("changed", changed), ("added", added), ("removed", removed)):
        if names:
            out.append(f"  {title}: {', '.join(names)}")
    return out


def snapshot(root):
    root = Path(root)
    files = {}
    for path in root.rglob("*"):
        if path.is_file() and not path.name.startswith("."):
            files[path.relative_to(root).as_posix()] = path
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--kind", choices=("macho", "pe", "wasm"), required=True)
    parser.add_argument("base", type=Path)
    parser.add_argument("head", type=Path)
    parser.add_argument("--explain", help="command printing an object's code, {} for the file")
    parser.add_argument("--details", type=Path, help="write one diff per differing object here")
    parser.add_argument("--objdump", help="objdump for section contents, to tell debug-only differences apart")
    args = parser.parse_args()

    left, right = snapshot(args.base), snapshot(args.head)
    same = changed = debug_only = 0
    lines = []
    for name in sorted(left.keys() | right.keys()):
        if name not in left or name not in right:
            lines.append(f"ONLY IN {'HEAD' if name in right else 'BASE'}: {name}")
            changed += 1
            continue
        a, b = left[name].read_bytes(), right[name].read_bytes()
        if args.kind == "pe":
            a, b = pe_normalised(a), pe_normalised(b)
        if a == b:
            same += 1
            continue
        changed += 1
        if not args.explain or not name.endswith(OBJECT_SUFFIXES) and args.kind == "wasm":
            lines.append(f"DIFFERS: {name} ({len(a)} -> {len(b)} bytes)")
            continue
        old, new = explain(args.explain, left[name], args.kind), explain(args.explain, right[name], args.kind)
        functions = sorted(f for f in old.keys() | new.keys() if old.get(f) != new.get(f))
        if not functions:
            if args.objdump:
                a_sections, b_sections = sections(left[name], args.objdump), sections(right[name], args.objdump)
                differing = sorted(k for k in a_sections.keys() | b_sections.keys()
                                   if a_sections.get(k) != b_sections.get(k))
                if not differing:
                    debug_only += 1
                    lines.append(f"DEBUG INFO ONLY: {name}: same code and data, only debug information differs")
                    continue
                lines.append(f"DIFFERS: {name}: same instructions, data layout or relocations differ: "
                             f"{', '.join(differing[:8])}")
                continue
            lines.append(f"DIFFERS: {name}: same code, other bytes differ")
            continue
        lines.append(f"DIFFERS: {name}: {len(functions)} functions: {', '.join(functions[:12])}"
                     + (" ..." if len(functions) > 12 else ""))
        if args.details:
            args.details.mkdir(parents=True, exist_ok=True)
            out = []
            for function in functions:
                out += difflib.unified_diff(old.get(function, []), new.get(function, []),
                                            f"base:{function}", f"head:{function}", lineterm="", n=2)
            (args.details / (name.replace("/", "__") + ".diff")).write_text("\n".join(out) + "\n")
    if args.kind == "wasm" and args.explain:
        lines += by_function(args, left, right)
    print(f"{same} files identical, {changed - debug_only} differ, {debug_only} differ in debug information only"
          f" ({args.base} -> {args.head})")
    for line in lines:
        print(line)
    return 1 if changed - debug_only else 0


if __name__ == "__main__":
    sys.exit(main())
