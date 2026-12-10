#!/usr/bin/env python3
"""Replace platform pairs in shared preprocessor conditions with the engine path they mean.

    python3 tools/web/name_capabilities.py [--check] [PATH ...]

The browser build joins code paths that were written for the reconciled engine by
adding its compiler's name to their conditions. src/headers/cod2_platform.h names
those paths; this tool rewrites the conditions to test the names instead:

    defined(COD2_X64) || defined(__EMSCRIPTEN__)       -> COD2_RECONCILED
    !defined(COD2_X64) && !defined(__EMSCRIPTEN__)     -> !COD2_RECONCILED
    COD2_APPLE_SDK || defined(__EMSCRIPTEN__)          -> COD2_SYSTEM_SDK
    !COD2_APPLE_SDK && !defined(__EMSCRIPTEN__)        -> !COD2_SYSTEM_SDK

with the spellings and orders found in the tree. A pair is only replaced where it is
a whole operand of || (or of && for the negated forms), so the meaning of the whole
condition never changes; the build proof (tools/web/check_platforms_unchanged.sh)
shows that every build compiles to the same code. The browser's own folders and the
header that defines the names are left alone. A second run changes nothing, so the
tool can be run again after merging a branch that added new pairs.

--check changes nothing and exits 1 when a file would change.
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
C_FAMILY = (".c", ".h", ".inc", ".m", ".mm", ".cpp", ".cc", ".hpp")
SKIP = ("src/web/", "src/headers/cod2_platform.h",
        # Included ahead of the platform header (see the top of com_math.c).
        "src/headers/com_random.h")
# A source file sees the names once it has included one of these at its top level.
PLATFORM_HEADERS = {"common_types.h", "cod2_platform.h", "cod2_types.h", "cod2_defs.h", "cod2_fwd.h"}
INCLUDE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*["<]([^">]+)[">]', re.M)
NESTING = re.compile(r"^[ \t]*#[ \t]*(if|ifdef|ifndef|endif)\b", re.M)
DIRECTIVE = re.compile(r"^([ \t]*#[ \t]*(?:if|elif)\b)((?:[^\n\\]|\\.|\\\n)*)", re.M)

S = r"\s*"
X64 = (r"(?:\(\s*defined\s*\(\s*COD2_X64\s*\)\s*&&\s*COD2_X64\s*\)"
       r"|defined\s*\(\s*COD2_X64\s*\)(?:\s*&&\s*COD2_X64\b)?|defined\s+COD2_X64\b|\bCOD2_X64\b)")
WEB = r"(?:defined\s*\(\s*__EMSCRIPTEN__\s*\)|defined\s+__EMSCRIPTEN__\b|\b__EMSCRIPTEN__\b)"
# COD2_APPLE_SDK is only ever 1 in COD2_X64 builds (COD2_WINDOWS_NATIVE comes from
# cmake/windows-native.cmake, which only COD2_X64 builds use), so the
# parenthesised pair below means COD2_APPLE_SDK.
SDK = r"(?:\(\s*defined\s*\(\s*COD2_X64\s*\)\s*&&\s*COD2_APPLE_SDK\s*\)|\bCOD2_APPLE_SDK\b)"
NOT_X64 = r"(?:!\s*defined\s*\(\s*COD2_X64\s*\)|!\s*COD2_X64\b)"
NOT_WEB = r"(?:!\s*defined\s*\(\s*__EMSCRIPTEN__\s*\)|!\s*__EMSCRIPTEN__\b)"
NOT_SDK = r"!\s*COD2_APPLE_SDK\b"
# Where an operand of || may stand: the start, an open parenthesis or another ||.
OR_LEFT, OR_RIGHT = r"(?:^|(?<=\()|(?<=\|\|))", r"(?=\s*(?:$|\)|\|\|))"
AND_LEFT, AND_RIGHT = r"(?:^|(?<=\()|(?<=\|\|)|(?<=&&))", r"(?=\s*(?:$|\)|\|\||&&))"
RULES = [
    (re.compile(OR_LEFT + S + X64 + S + r"\|\|" + S + WEB + OR_RIGHT), " COD2_RECONCILED"),
    (re.compile(OR_LEFT + S + WEB + S + r"\|\|" + S + X64 + OR_RIGHT), " COD2_RECONCILED"),
    (re.compile(AND_LEFT + S + NOT_X64 + S + "&&" + S + NOT_WEB + AND_RIGHT), " !COD2_RECONCILED"),
    (re.compile(AND_LEFT + S + NOT_WEB + S + "&&" + S + NOT_X64 + AND_RIGHT), " !COD2_RECONCILED"),
    (re.compile(OR_LEFT + S + SDK + S + r"\|\|" + S + WEB + OR_RIGHT), " COD2_SYSTEM_SDK"),
    (re.compile(OR_LEFT + S + WEB + S + r"\|\|" + S + SDK + OR_RIGHT), " COD2_SYSTEM_SDK"),
    (re.compile(AND_LEFT + S + NOT_SDK + S + "&&" + S + NOT_WEB + AND_RIGHT), " !COD2_SYSTEM_SDK"),
    (re.compile(AND_LEFT + S + NOT_WEB + S + "&&" + S + NOT_SDK + AND_RIGHT), " !COD2_SYSTEM_SDK"),
    # A name left alone in parentheses: (COD2_RECONCILED) -> COD2_RECONCILED.
    (re.compile(r"\(\s*(!?COD2_(?:RECONCILED|SYSTEM_SDK))\s*\)"), r"\1"),
]


def rewrite_expression(expression):
    # Comments stay where they are; only the code before one is rewritten.
    code, comment = expression, ""
    cut = re.search(r"/\*|//", expression)
    if cut:
        code, comment = expression[:cut.start()], expression[cut.start():]
    trailing = code[len(code.rstrip()):]
    code = code.rstrip()
    while True:
        before = code
        for pattern, replacement in RULES:
            code = pattern.sub(replacement, code)
        if code == before:
            break
    code = re.sub(r"\(\s+(?=!?COD2_(?:RECONCILED|SYSTEM_SDK)\b)", "(", code)
    code = re.sub(r"^\s+", " ", code)
    return code + trailing + comment


# Headers known to be included only after the platform header. Any other header
# is rewritten only below its own top-level include of a platform header.
AFTER_PLATFORM = {
    "src/PC/script/yyparse_impl.h",
    "src/PC/server_mp/cod2x_stop_gametype.h",
    "src/headers/PC/EffectsCore/fx_public.h",
    "src/headers/PC/bgame/bg_funcs.h",
}


def platform_visible_from(text, relative):
    """Offset after which the names are defined: the end of the first top-level
    include of a platform header (0 for the headers listed above)."""
    if relative in AFTER_PLATFORM:
        return 0
    depth = 0
    for match in sorted(list(INCLUDE.finditer(text)) + list(NESTING.finditer(text)), key=lambda m: m.start()):
        if match.re is NESTING:
            depth += -1 if match.group(1) == "endif" else 1
        elif depth == 0 and Path(match.group(1)).name in PLATFORM_HEADERS:
            return match.end()
    return None


def rewrite(text, relative=""):
    start = platform_visible_from(text, relative)
    if start is None:
        return text

    def one(match):
        if match.start() < start:
            return match.group(0)
        if "\\\n" in match.group(2):
            # Rewriting would join the lines and move __LINE__ below; leave these to a person.
            return match.group(0)
        return match.group(1) + rewrite_expression(match.group(2))
    return DIRECTIVE.sub(one, text)


def candidates(paths):
    if paths:
        for path in paths:
            yield Path(path).resolve()
        return
    for path in sorted((ROOT / "src").rglob("*")):
        if path.suffix in C_FAMILY and path.is_file():
            yield path


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("paths", nargs="*")
    args = parser.parse_args()
    changed = 0
    for path in candidates(args.paths):
        relative = path.relative_to(ROOT).as_posix()
        if relative.startswith(SKIP):
            continue
        text = path.read_text(errors="surrogateescape")
        new = rewrite(text, relative)
        if new != text:
            changed += 1
            print(relative)
            if not args.check:
                path.write_text(new, errors="surrogateescape")
    print(f"{changed} files {'would change' if args.check else 'changed'}", file=sys.stderr)
    return 1 if args.check and changed else 0


if __name__ == "__main__":
    sys.exit(main())
