#!/usr/bin/env python3
"""Keep the browser build's code apart from the Mac and Windows code.

    python3 tools/ci/check-web-separation.py [--base REV] [--update]

Three rules, read from the files in the tree (no build, a few seconds):

1. A Mac or Windows file (src/Mac, src/platform, src/win32 except its copy of
   the SDL2 headers, launcher, dotnet) names the browser build at most as
   often as the allowance lists for it; with no entry, never.
2. A browser file (src/web, tests/browser, and the C, JavaScript and HTML
   sources in tools/web) never names a Mac or Windows build.
3. A shared engine file (the rest of src, and the CMake files) names the
   browser build at most as often as the allowance lists for it.

A browser name is the compiler's (__EMSCRIPTEN__, __wasm*), the browser
build's switches (WEB_*), Emscripten's API (EM_ASM, EM_JS, emscripten_*,
EMSCRIPTEN_*), the browser layer's functions (webgl2_*, Web_*) or a path
into src/web. Shared code tests COD2_RECONCILED, COD2_SYSTEM_SDK or
COD2_HOSTED instead (src/headers/cod2_platform.h), and the Mac and Windows
files hand browser work to the host layer (src/headers/cod2_host.h) at
COD2_HOSTED seams of at most three lines.

The allowance (tools/ci/web-separation-allowance.txt) may only go down:
the check fails when a file has more names than allowed, when it has fewer
(lower the entry; --update rewrites the file to the current counts, never
upwards), and, with --base, when an entry is higher than at that revision.
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ALLOWANCE = ROOT / "tools/ci/web-separation-allowance.txt"
SOURCE = (".c", ".h", ".inc", ".m", ".mm", ".cpp", ".cc", ".hpp", ".swift", ".cs", ".xaml")
BROWSER_SOURCE = (".c", ".h", ".inc", ".js", ".mjs", ".ts", ".tsx", ".html", ".css")
BROWSER_NAME = re.compile(
    r"__EMSCRIPTEN\w*|__wasm\w*|\bWEB_[A-Z]\w*|\bEM_(?:ASM|JS)\w*|\bemscripten_\w+|\bEMSCRIPTEN_\w+"
    r"|\bwebgl2_\w+|\bWeb_[A-Z]\w*|[\"<]web/")
NATIVE_NAME = re.compile(
    r"\b(?:__APPLE__|_WIN32|_WIN64|__linux__|_MSC_VER|COD2_X64|COD2_APPLE_SDK|COD2_WINDOWS_NATIVE"
    r"|COD2_MAC_D3D9|COD2_WIN32_D3D9|MAC_METAL_NATIVE)\b")
SEAM = re.compile(r"^\s*#\s*(?:if|elif)\b(.*)$")
NESTING = re.compile(r"^\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b")


def native_file(path):
    return (path.startswith(("src/Mac/", "src/platform/", "launcher/", "dotnet/"))
            or path.startswith("src/win32/") and not path.startswith("src/win32/sdl2/"))


def browser_file(path):
    return (path.startswith(("src/web/", "tests/browser/"))
            or path.startswith("tools/web/") and path.endswith(BROWSER_SOURCE))


def tracked():
    out = subprocess.run(["git", "ls-files", "-z"], cwd=ROOT, capture_output=True, check=True).stdout
    return sorted(p for p in out.decode().split("\0") if p)


def read_allowance(text):
    allowed = {}
    for line in text.splitlines():
        line = line.split("#", 1)[0].strip()
        if line:
            count, path = line.split(None, 1)
            allowed[path] = int(count)
    return allowed


def long_seams(text):
    """COD2_HOSTED blocks of more than three lines (a seam hands work over, it does not do it)."""
    lines = text.splitlines()
    found = []
    for index, line in enumerate(lines):
        match = SEAM.match(line)
        if not match or not re.search(r"(?<!!)\bCOD2_HOSTED\b", match.group(1)) or "||" in match.group(1):
            continue
        depth, body = 0, 0
        for following in lines[index + 1:]:
            nest = NESTING.match(following)
            if nest:
                word = nest.group(1)
                if word in ("if", "ifdef", "ifndef"):
                    depth += 1
                elif word == "endif" and depth:
                    depth -= 1
                elif depth == 0:
                    break
                continue
            if following.strip() and not following.strip().startswith(("/*", "*", "//")):
                body += 1
        if body > 3:
            found.append((index + 1, body))
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--base", help="fail if an allowance is higher than at this revision")
    parser.add_argument("--update", action="store_true", help="lower the allowance to the current counts")
    args = parser.parse_args()
    allowed = read_allowance(ALLOWANCE.read_text()) if ALLOWANCE.exists() else {}
    failures, counts = [], {}
    for path in tracked():
        if path.startswith("tools/ci/") or not (path.endswith(SOURCE + BROWSER_SOURCE) or
                                                path.endswith(("CMakeLists.txt", ".cmake"))):
            continue
        full = ROOT / path
        if not full.is_file():
            continue
        text = full.read_text(errors="replace")
        if browser_file(path):
            for number, line in enumerate(text.splitlines(), 1):
                if NATIVE_NAME.search(line):
                    failures.append(f"{path}:{number}: a browser file names a Mac or Windows build")
            continue
        if not (native_file(path) or path.startswith("src/") or path.endswith(("CMakeLists.txt", ".cmake"))):
            continue
        found = len(BROWSER_NAME.findall(text))
        if found:
            counts[path] = found
        if native_file(path):
            for number, body in long_seams(text):
                failures.append(f"{path}:{number}: a COD2_HOSTED seam of {body} lines; move the work to src/web")
    for path in sorted(counts.keys() | allowed.keys()):
        have, may = counts.get(path, 0), allowed.get(path, 0)
        kind = "Mac or Windows file" if native_file(path) else "shared file"
        if have > may:
            failures.append(f"{path}: {have} browser names, allowance {may} ({kind}); "
                            "test a name from cod2_platform.h or move the code to src/web")
        elif have < may and not args.update:
            failures.append(f"{path}: {have} browser names, allowance {may}: lower the allowance "
                            "(tools/ci/check-web-separation.py --update)")
    if args.base:
        old = subprocess.run(["git", "show", f"{args.base}:{ALLOWANCE.relative_to(ROOT).as_posix()}"],
                             cwd=ROOT, capture_output=True, text=True)
        # A revision from before the allowance existed has nothing to compare against.
        before = read_allowance(old.stdout) if old.returncode == 0 else None
        for path, may in (allowed.items() if before is not None else ()):
            if may > before.get(path, 0):
                failures.append(f"{path}: allowance raised from {before.get(path, 0)} to {may} since {args.base}")
    if args.update:
        lines = [ALLOWANCE.read_text().split("\n\n", 1)[0].rstrip() + "\n"] if ALLOWANCE.exists() else [""]
        for path in sorted(allowed):
            lines.append(f"{min(allowed[path], counts.get(path, 0))} {path}\n" if counts.get(path) else "")
        ALLOWANCE.write_text(lines[0] + "\n" + "".join(lines[1:]))
    native = sum(n for p, n in counts.items() if native_file(p))
    shared = sum(n for p, n in counts.items() if not native_file(p))
    print(f"browser names: {native} in {sum(1 for p in counts if native_file(p))} Mac or Windows files, "
          f"{shared} in {sum(1 for p in counts if not native_file(p))} shared files; {len(failures)} problems")
    for failure in failures:
        print(failure)
    return bool(failures)


if __name__ == "__main__":
    sys.exit(main())
