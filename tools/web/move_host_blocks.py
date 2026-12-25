#!/usr/bin/env python3
"""Move the browser build's blocks out of shared files into src/web/seams.

    python3 tools/web/move_host_blocks.py [--check] [FILE ...]

For each file (default: FILES below), every branch that only the browser
build takes (`#ifdef __EMSCRIPTEN__`, `#if defined(__EMSCRIPTEN__)`,
`#elif defined(__EMSCRIPTEN__)`, ...) becomes a COD2_HOSTED seam:

    #if COD2_HOSTED
    #include "CDirect3DDevice/07.inc"
    #endif

and its lines move, unchanged, to src/web/seams/<file stem>/<NN>.inc, which
only the browser build has on its include path. The fragment is compiled in
the same place as before, so it keeps its access to the file's statics and
locals. A short branch that names nothing of the browser's (three code lines
or fewer) only has its condition renamed. Inside a fragment, tests of the
native builds' names (COD2_X64, __APPLE__, _WIN32 and the like), which the
browser never defines, are decided and their dead branches dropped, and a
quoted include of a file next to the source is named from src instead. A block testing a browser feature
(`#ifdef __EMSCRIPTEN_PTHREADS__`) moves whole, its test included. `#ifndef __EMSCRIPTEN__` becomes
`#if !COD2_HOSTED` and keeps its lines: those are the other builds' code.

Other builds see no change except the condition's name, which they evaluate
to 0 as before; tools/web/check_platforms_unchanged.sh proves that.

With --shared it also treats every shared engine .c file with a browser
block; blocks above the file's first include of the platform header stay,
since COD2_HOSTED is not defined there.

The script is idempotent: a moved branch is a COD2_HOSTED seam and is left
alone, so it can run again after merging new browser blocks, which get the
next free fragment number. --check exits 1 if it would change anything.
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/export"))
import conditionals  # noqa: E402

# Never defined in the browser build: a fragment's tests of them are decided.
NATIVE_UNDEFINED = frozenset({"__APPLE__", "_WIN32", "_WIN64", "__linux__", "_MSC_VER", "COD2_X64",
                              "COD2_MAC_D3D9", "COD2_WIN32_D3D9", "MAC_METAL_NATIVE"})


# Defined as 0 in the browser build (cod2_platform.h, CMake): a value test is decided,
# a presence test is not, so a fragment may only test their value.
NATIVE_ZERO = frozenset({"COD2_APPLE_SDK", "COD2_WINDOWS_NATIVE"})
PRESENCE = re.compile(r"(?:\bdefined\s*\(?\s*|#\s*ifn?def\s+)(" + "|".join(sorted(NATIVE_ZERO)) + r")\b")


QUOTED = re.compile(r'^(\s*#\s*include\s*)"([^"]+)"', re.M)


def anchored(text, origin):
    """A quoted include names a file next to the source it came from; in src/web/seams it
    would be looked up next to the fragment instead, so name it from src."""
    folder = (ROOT / origin).parent

    def fix(match):
        target = (folder / match.group(2)).resolve()
        if target.is_file() and (ROOT / "src") in target.parents:
            return f'{match.group(1)}"{target.relative_to(ROOT / "src").as_posix()}"'
        return match.group(0)
    return QUOTED.sub(fix, text)


def native_free(text):
    """A fragment only the browser compiles keeps none of the native builds' branches."""
    if PRESENCE.search(text):
        raise SystemExit(f"a browser fragment tests whether {PRESENCE.search(text).group(1)} is defined")
    return conditionals.strip(text, NATIVE_UNDEFINED | NATIVE_ZERO)
SEAMS = ROOT / "src/web/seams"
FILES = [
    "src/Mac/DirectX_9/CDirect3DDevice.c",
    "src/Mac/DirectX_9/CDirect3DSurface.c",
    "src/Mac/DirectX_9/D3DXShader.c",
    "src/platform/macos_audio.c",
]
DIRECTIVE = re.compile(r"^(\s*)#\s*(if|ifdef|ifndef|elif|else|endif)\b\s*(.*?)\s*$")
HOSTED_ONLY = re.compile(r"^(?:defined\s*\(\s*__EMSCRIPTEN__\s*\)|defined\s+__EMSCRIPTEN__|__EMSCRIPTEN__)$")
HOSTED_FEATURE = re.compile(r"^(?:defined\s*\(\s*)?__EMSCRIPTEN_[A-Z]\w*__\s*\)?$")
BROWSER_NAME = re.compile(
    r"__EMSCRIPTEN\w*|__wasm\w*|\bWEB_[A-Z]\w*|\bEM_(?:ASM|JS)\w*|\bemscripten_\w+|\bEMSCRIPTEN_\w+"
    r"|\bwebgl2_\w+|\bWeb_[A-Z]\w*|\bweb[A-Z]\w*|[\"<]web/")


def strip_comment(expr):
    return re.sub(r"/\*.*?\*/", "", expr.split("//", 1)[0]).strip()


def hosted_branch(word, expr):
    """True if this #if/#ifdef/#elif opens a branch only the browser takes."""
    expr = strip_comment(expr)
    if word == "ifdef":
        return expr == "__EMSCRIPTEN__"
    if word in ("if", "elif"):
        return bool(HOSTED_ONLY.match(expr))
    return False


def code_lines(lines):
    return sum(1 for line in lines if line.strip() and not line.strip().startswith(("/*", "*", "//")))


def blocks(lines):
    """Yield (open, branches, close) for every conditional; branches are (index, word, expr)."""
    stack = []
    for index, line in enumerate(lines):
        match = DIRECTIVE.match(line)
        if not match:
            continue
        word, expr = match.group(2), match.group(3)
        if word in ("if", "ifdef", "ifndef"):
            stack.append([(index, word, expr)])
        elif word in ("elif", "else"):
            if stack:
                stack[-1].append((index, word, expr))
        elif stack:
            branches = stack.pop()
            yield branches, index


PLATFORM = re.compile(r'^#\s*include\s*"(?:[\w./]*/)?(?:common_types|cod2_platform|cod2_types|cod2_defs|cod2_fwd)\.h"')


def first_platform_line(relative, lines):
    """COD2_HOSTED is defined from here on; a file in FILES includes it before its first block."""
    if relative in FILES:
        return 0
    for index, line in enumerate(lines):
        if PLATFORM.match(line):
            return index + 1
    return len(lines)


def rewrite(relative, text, existing):
    lines = text.split("\n")
    visible = first_platform_line(relative, lines)
    stem = Path(relative).stem
    number = max(existing, default=0)
    edits = []  # (start, end, replacement lines, fragment)
    taken = []
    for branches, close in sorted(blocks(lines), key=lambda item: item[0][0][0]):
        start = branches[0][0]
        if start < visible or any(a < start < b for a, b in taken):
            continue
        bounds = [b[0] for b in branches] + [close]
        word, expr = branches[0][1], strip_comment(branches[0][2])
        if len(branches) == 1 and word in ("ifdef", "if") and HOSTED_FEATURE.match(expr):
            # A browser feature test (threads): the whole block moves.
            number += 1
            name = f"{stem}/{number:02d}.inc"
            indent = DIRECTIVE.match(lines[start]).group(1)
            edits.append((start, close + 1, [f"{indent}#if COD2_HOSTED", f'{indent}#include "{name}"',
                                             f"{indent}#endif"], (name, lines[start:close + 1])))
            taken.append((start, close + 1))
            continue
        for position, (index, word, expr) in enumerate(branches):
            if word == "ifndef" and strip_comment(expr) == "__EMSCRIPTEN__":
                indent = DIRECTIVE.match(lines[index]).group(1)
                edits.append((index, index + 1, [f"{indent}#if !COD2_HOSTED"], None))
                continue
            if not hosted_branch(word, expr):
                continue
            body = lines[index + 1:bounds[position + 1]]
            indent = DIRECTIVE.match(lines[index]).group(1)
            head = f"{indent}#{'if' if word in ('if', 'ifdef') else 'elif'} COD2_HOSTED"
            if code_lines(body) <= 3 and not any(BROWSER_NAME.search(line) for line in body):
                edits.append((index, index + 1, [head], None))
                continue
            number += 1
            name = f"{stem}/{number:02d}.inc"
            edits.append((index, bounds[position + 1], [head, f'{indent}#include "{name}"'], (name, body)))
            taken.append((index, bounds[position + 1]))
    if not edits:
        return text, []
    fragments = []
    for start, end, replacement, fragment in sorted(edits, key=lambda e: e[0], reverse=True):
        lines[start:end] = replacement
        if fragment:
            name, body = fragment
            fragments.append((name, anchored(native_free(
                f"/* Included by {relative} in the browser build (COD2_HOSTED). */\n" + "\n".join(body) + "\n"),
                relative)))
    return "\n".join(lines), fragments


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("files", nargs="*", default=FILES)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--shared", action="store_true",
                        help="also every shared engine .c file (src, outside src/web) with a browser block")
    args = parser.parse_args()
    if args.shared:
        tracked = subprocess.run(["git", "ls-files", "src/*.c"], cwd=ROOT, capture_output=True, text=True).stdout
        extra = [p for p in tracked.split() if not p.startswith("src/web/") and p not in args.files
                 and re.search(r"__EMSCRIPTEN__", (ROOT / p).read_text(encoding="latin1"))]
        args.files = list(args.files) + sorted(extra)
    changed = False
    for fragment in sorted(SEAMS.glob("*/*.inc")):
        text = fragment.read_text(encoding="latin1")
        origin = re.match(r"/\* Included by (\S+) ", text)
        tidy = native_free(text)
        tidy = anchored(tidy, origin.group(1)) if origin else tidy
        if tidy != text:
            changed = True
            print(f"{fragment.relative_to(ROOT)}: tidied")
            if not args.check:
                fragment.write_text(tidy, encoding="latin1")
    for relative in args.files:
        path = ROOT / relative
        text = path.read_text(encoding="latin1")
        folder = SEAMS / Path(relative).stem
        existing = [int(p.stem) for p in folder.glob("*.inc")] if folder.is_dir() else []
        new, fragments = rewrite(relative, text, existing)
        if new == text:
            continue
        changed = True
        print(f"{relative}: {len(fragments)} blocks moved to {folder.relative_to(ROOT)}")
        if args.check:
            continue
        folder.mkdir(parents=True, exist_ok=True)
        for name, body in fragments:
            (SEAMS / name).write_text(body, encoding="latin1")
        path.write_text(new, encoding="latin1")
    return 1 if args.check and changed else 0


if __name__ == "__main__":
    sys.exit(main())
