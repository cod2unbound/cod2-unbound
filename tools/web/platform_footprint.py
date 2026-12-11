#!/usr/bin/env python3
"""Map what one revision changes in source that the browser shares with the Mac and Windows builds.

    python3 tools/web/platform_footprint.py BASE HEAD [--details DIR]

Every changed C-family file outside the browser's own folders is read at both
revisions and reduced to three views with the export tool's conditional
remover: the Mac view (COD2_X64 on Apple), the Windows view (COD2_X64 under
MinGW) and the browser view (wasm32).  Symbols a view does not decide, such as
CoD2x or the dedicated server, stay in the text, so a view keeps every variant
of its platform.

For each file the tool reports
  browser-only lines added and removed: lines the browser view keeps and
      neither a native view nor the original i386 build does;
  native changes: lines that differ between the two revisions in the Mac or
      the Windows view, which are the changes that can alter those builds.
With --details it writes each native change as a unified diff of the views.
The source of truth for "does a build change" is the build itself; see
tools/web/check_platforms_unchanged.sh.
"""
import argparse
import difflib
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "export"))
import conditionals  # noqa: E402

C_FAMILY = (".c", ".h", ".inc", ".m", ".mm", ".cpp", ".cc", ".hpp")
BROWSER_FOLDERS = ("src/web/", "web/", "tools/web/", "tests/browser/", "build/web_gen/")
BROWSER_SYMBOLS = {"__EMSCRIPTEN__", "__EMSCRIPTEN_PTHREADS__", "__wasm__", "__wasm32__",
                   "WEB_BUILD", "WEB_WASMFS", "WEB_WORKERFS"}
NATIVE_ONLY = {"COD2_X64", "COD2_APPLE_SDK", "COD2_WINDOWS_NATIVE", "__APPLE__", "_WIN32", "_WIN64",
               "__linux__", "COD2_MAC_D3D9", "MAC_METAL_NATIVE", "COD2_WIN32_D3D9", "_MSC_VER"}
# (defined, undefined) for each view; value macros the platform header sets to 0 count as undefined.
VIEWS = {
    "mac": ({"COD2_X64", "__APPLE__", "COD2_APPLE_SDK", "COD2_RECONCILED_UI", "COD2_RECONCILED", "COD2_SYSTEM_SDK"},
            BROWSER_SYMBOLS | {"_WIN32", "_WIN64", "COD2_WINDOWS_NATIVE", "__linux__", "COD2_WIN32_D3D9", "_MSC_VER",
                               "COD2_HOSTED"}),
    "windows": ({"COD2_X64", "_WIN32", "COD2_WINDOWS_NATIVE", "COD2_APPLE_SDK", "COD2_RECONCILED_UI", "COD2_RECONCILED", "COD2_SYSTEM_SDK"},
                BROWSER_SYMBOLS | {"__APPLE__", "__linux__", "COD2_MAC_D3D9", "MAC_METAL_NATIVE", "_MSC_VER",
                                   "COD2_HOSTED"}),
    "browser": ({"__EMSCRIPTEN__", "__wasm__", "__wasm32__", "WEB_BUILD", "COD2_RECONCILED_UI", "COD2_RECONCILED", "COD2_SYSTEM_SDK",
                 "COD2_HOSTED"},
                NATIVE_ONLY),
    # The original i386 build: neither the reconciled engine nor the browser.
    "legacy": (set(), NATIVE_ONLY | BROWSER_SYMBOLS | {"COD2_RECONCILED_UI", "COD2_RECONCILED", "COD2_SYSTEM_SDK",
                                                       "COD2_HOSTED"}),
}
TAG = re.compile(r"^\x01(\d+)\x02")


def git(*args):
    return subprocess.run(["git", *args], cwd=ROOT, capture_output=True, text=True, errors="replace")


def show(rev, path):
    result = git("show", f"{rev}:{path}")
    return result.stdout if result.returncode == 0 else ""


def tagged(text):
    """Prefix each line that is not part of a directive with a numbered tag."""
    out, continued = [], False
    for number, line in enumerate(text.splitlines(keepends=True)):
        directive = continued or line.lstrip().startswith("#")
        out.append(line if directive else f"\x01{number}\x02{line}")
        continued = directive and line.rstrip("\r\n").endswith("\\")
    return "".join(out)


def view(text, name):
    defined, undefined = VIEWS[name]
    try:
        return conditionals.strip(tagged(text), frozenset(undefined), defined=frozenset(defined))
    except conditionals.Unsupported as error:
        raise SystemExit(f"cannot reduce: {error}")


def kept(text):
    return {int(m.group(1)) for m in map(TAG.match, text.splitlines()) if m}


def untag(text):
    return [TAG.sub("", line) for line in text.splitlines()]


def browser_only(text):
    lines = text.splitlines()
    native = kept(view(text, "mac")) | kept(view(text, "windows")) | kept(view(text, "legacy"))
    web = kept(view(text, "browser"))
    return [lines[n] for n in sorted(web - native)]


def files(base, head):
    names = git("diff", "--name-only", "--diff-filter=AMDR", base, head).stdout.split()
    return [n for n in names if n.endswith(C_FAMILY) and not n.startswith(BROWSER_FOLDERS)]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("base")
    parser.add_argument("head")
    parser.add_argument("--details", type=Path, help="write each native change as a diff here")
    args = parser.parse_args()
    if args.details:
        args.details.mkdir(parents=True, exist_ok=True)
    rows = []
    for path in files(args.base, args.head):
        old, new = show(args.base, path), show(args.head, path)
        before, after = browser_only(old), browser_only(new)
        native = {}
        for name in ("mac", "windows"):
            a, b = untag(view(old, name)), untag(view(new, name))
            diff = list(difflib.unified_diff(a, b, f"{args.base}/{path}", f"{args.head}/{path}", lineterm="", n=1))
            changed = sum(1 for line in diff if line[:1] in "+-" and line[:3] not in ("+++", "---"))
            native[name] = (changed, diff)
        rows.append((path, len(after), len(before), native["mac"][0], native["windows"][0]))
        if args.details and (native["mac"][0] or native["windows"][0]):
            name = path.replace("/", "__")
            for platform in ("mac", "windows"):
                if native[platform][0]:
                    (args.details / f"{name}.{platform}.diff").write_text("\n".join(native[platform][1]) + "\n")
    print("browser+  browser-  mac+-  win+-  file")
    for path, added, removed, mac, win in rows:
        print(f"{added:8d} {removed:8d} {mac:6d} {win:6d}  {path}")
    total = [sum(r[i] for r in rows) for i in range(1, 5)]
    touched = sum(1 for r in rows if r[3] or r[4])
    print(f"{len(rows)} files; browser-only lines {total[0]} now, {total[1]} before; "
          f"{touched} files change the Mac or Windows view ({total[2]} Mac lines, {total[3]} Windows lines)")


if __name__ == "__main__":
    main()
