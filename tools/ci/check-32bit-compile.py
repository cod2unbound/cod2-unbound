#!/usr/bin/env python3
"""Compile the engine's C files as the original's 32-bit builds do, without the port.

  python3 tools/ci/check-32bit-compile.py [--root TREE] [FILE ...]

Those builds are the reference of the original, and nobody builds them here any more: a change made for the port
can break them without a sign. legacy.py compares the text of each file, but it leaves out #include lines, so a
macro whose header only the port includes passes there. This check asks clang about every file, for both versions
of the game and for 32-bit Linux, with the few system headers in tools/ci/i386. It makes no object files.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.worker_limit import workers  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
SYSTEM = Path(__file__).resolve().parent / 'i386'
FOLDERS = ('PC', 'Mac', 'stubs', 'blobs', 'unix')   # as the native Linux target in CMakeLists.txt
HEADERS = '''GLES3/gl3 arpa/inet assert ctype dirent dlfcn endian errno execinfo fcntl fnmatch malloc math netdb
    netinet/in pthread sched setjmp signal stdio stdlib string strings sys/ioctl sys/mman sys/param sys/resource sys/select sys/socket sys/stat
    sys/time sys/types sys/utsname sys/wait time ucontext unistd'''.split()
VERSIONS = {'1.3': [], '1.0': ['-DCOD2_PATCH_10=1']}
SERVER_TOO = ('src/Mac/Main/mac_main.c', 'src/PC/qcommon/common.c')   # built once more for the dedicated server
# Left out by that target itself: the system's zlib takes their place.
NOT_BUILT = re.compile(r'/(inflate|infblock|infcodes|inffast|inftrees|infutil|adler32|zutil)\.c$')
# What does not compile here for a reason of its own: the errors that belong to it, and the reason. Any other
# error in these files counts, and one that compiles has to leave the list.
KNOWN = {
    'src/PC/game_mp/g_main_mp.c': (r"'cod2_off_assert_\d+' declared as an array with a negative size"
                                   r"|conflicting types for 'SL_ConvertToString'",
                                   'layout checks of bgs_t and two declarations, wrong before the port already'),
    'src/PC/qcommon/cm_trace.c': (r"conflicting types for 'CM_SightTraceThroughBrush'|expected single argument 'brush'",
                                  'three declarations of one function, wrong before the port already'),
    'src/stubs/macos_compat.c': (r"'windows\.h' file not found",
                                 'nothing of it is looked at: it needs the headers of X11 and of SDL for Linux'),
}
# Without its window, which needs the headers of X11.
SERVER_ONLY = 'src/PC/qcommon/crash_handler.c'
# A macro or a browser function that no header declares looks like a call of an unknown function.
OURS = re.compile(r"(?:undeclared function|implicit declaration of function) '((?:COD2_|Web_|Host_)\w+)'")


def compile_file(root, headers, path, defines):
    command = ['clang', '-target', 'i386-unknown-linux-gnu', '-std=gnu99', '-fsyntax-only', '-march=i686',
               '-fms-extensions', '-ferror-limit=0', '-Wno-everything', '-Wimplicit-function-declaration',
               '-Wno-error=implicit-function-declaration', '-Wno-error=implicit-int', '-Wno-error=int-conversion',
               '-Wno-error=incompatible-pointer-types', '-Wno-error=return-type', '-DSDL_DISABLE_IMMINTRIN_H',
               '-DCOD2_GIT_HASH=""', f'-I{headers}', '-Isrc/PC/speex', '-Isrc', '-Isrc/headers', '-I.',
               '-Isrc/win32/sdl2/include', *defines, path]
    # A Linux host's stdint.h pulls in architecture-specific glibc headers
    # which may exist only for x86-64. Use Clang's target headers alongside
    # the declarations in tools/ci/i386, even without an i386 sysroot.
    if sys.platform == 'linux':
        command.insert(1, '-nostdlibinc')
    result = subprocess.run(command, cwd=root, capture_output=True, text=True, errors='replace')
    lines = result.stderr.splitlines()
    reasons = [line for line in lines if OURS.search(line)]
    if result.returncode:
        errors = [line for line in lines if re.search(r'\berror: ', line)]
        reasons += errors or lines[:3] or [f'clang exited {result.returncode} without diagnostics']
    return reasons


# Only these five assertions fail in the original game initialization file.
# Match their declarations, since the diagnostic includes the line number
# in the generated typedef and new assertions can fail in the same file.
BGS_OFFSETS = dict(anim_user=740328, GetXModel=740332, CreateDObj=740336,
                   SafeDObjFree=740340, AllocXAnim=740344)


def reviewed_error(root, path, reason, pattern):
    if not re.search(pattern, reason):
        return False
    if path != 'src/PC/game_mp/g_main_mp.c':
        return True
    location = re.match(re.escape(path) + r':(\d+):', reason)
    if not location:
        return False
    line = (root / path).read_text().splitlines()[int(location[1]) - 1].strip()
    if 'cod2_off_assert_' in reason:
        field = re.fullmatch(r'COD2_ASSERT_FIELD\(struct bgs_t,\s*(\w+),\s*(\d+)\);', line)
        return bool(field and BGS_OFFSETS.get(field[1]) == int(field[2]))
    return line == 'extern const char *SL_ConvertToString(unsigned short index);'


def check(root, paths, known=KNOWN):
    """The failures as (path, version, reasons), and the files of the list that compile after all."""
    jobs = [(path, name + server, defines + ['-DDEDICATED'] * bool(server))
            for path in paths for name, defines in VERSIONS.items()
            for server in ((' server',) if path == SERVER_ONLY else ('', ' server') if path in SERVER_TOO else ('',))]
    with tempfile.TemporaryDirectory() as folder:
        for name in HEADERS:
            header = Path(folder) / f'{name}.h'
            header.parent.mkdir(parents=True, exist_ok=True)
            header.write_text(f'#include "{SYSTEM}/system.h"\n')
        # The engine's list of imported names declares a function errno. Here it is the system's variable.
        names = Path(folder) / 'imports/libc.h'
        names.parent.mkdir()
        names.write_text((root / 'src/imports/libc.h').read_text().replace('\nint errno();\n', '\n'))
        with ThreadPoolExecutor(workers(min(8, os.cpu_count() or 1))) as pool:
            results = list(pool.map(lambda job: compile_file(root, folder, job[0], job[2]), jobs))
    failed, broken = [], set()
    for (path, version, _), reasons in zip(jobs, results):
        if reasons:
            broken.add(path)
        if path in known:
            reasons = [reason for reason in reasons if not reviewed_error(root, path, reason, known[path][0])]
        if reasons:
            failed.append((path, version, reasons))
    return failed, sorted(path for path in paths if path in known and path not in broken)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--root', type=Path, default=ROOT, help='another checkout to look at')
    parser.add_argument('files', nargs='*', help='only these, as src/...')
    args = parser.parse_args()
    started = time.time()
    root = args.root.resolve()
    paths = args.files or sorted(str(path.relative_to(root)) for folder in FOLDERS
                                 for path in (root / 'src' / folder).rglob('*.c')
                                 if not NOT_BUILT.search(str(path)))
    if not paths:
        sys.exit(f'no C files in {root}/src')
    for path in sorted(KNOWN.keys() - set(paths)) if not args.files else ():
        sys.exit(f'{path} is in KNOWN and does not exist')
    failed, stale = check(root, paths)
    for path, version, reasons in failed:
        print(f'{path}, version {version}, does not compile for 32 bits:')
        print(*('    ' + reason for reason in reasons[:3]), sep='\n')
    for path in stale:
        print(f'{path} compiles now: take it out of KNOWN')
    for path in paths:
        if path in KNOWN and path not in stale:
            print(f'known: {path}, {KNOWN[path][1]}')
    if SERVER_ONLY in paths:
        print(f'known: {SERVER_ONLY}, looked at without its X11 window')
    broken = len({path for path, _, _ in failed})
    print(f'{len(paths)} files, versions {" and ".join(VERSIONS)}: {broken} broken, {time.time() - started:.0f} s')
    return bool(failed or stale)


if __name__ == '__main__':
    raise SystemExit(main())
