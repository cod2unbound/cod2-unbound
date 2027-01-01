#!/usr/bin/env python3
"""Stage isolated Original client loops for the kit's x64 MinGW build."""
import argparse
from pathlib import Path
import subprocess

HERE = Path(__file__).resolve().parent
BASE = "1e7947bd97f80a0eb2b2e76250a9241d8e17f212"  # v0.6.3
FIXED = "3b7bae3652fb2ecb77b038d0c9c51a41643f8a56"  # three-tick guard, experiment C


def git(*args):
    return subprocess.check_output(["git", *args], cwd=HERE, text=True)


def between(text, start, end):
    pos = text.index(start)
    return text[pos:text.index(end, pos)]


def stage(out, rev, name, qpc=False):
    def source(path):
        return git("show", f"{rev}:src/{path}")

    common = source("PC/qcommon/common.c").split("BM_NOINLINE void Com_Frame_Try_Block_Function(void)\n{", 1)[1]
    loop = between(common, "SetAnimCheck(com_animCheck->current.enabled);",
                   "\n#if COD2_APPLE_SDK && !defined(DEDICATED)\n    MacSystem_ObserveFrame")
    loop = loop.split("\n", 1)[1]
    if loop.count("while (rawMsec < minMsec)") != 1:
        raise ValueError("Review the frame loop boundaries before measuring")
    shared = source("PC/win32/win_shared.c")
    system = source("win32/win_system.c")
    net = source("PC/win32/win_net.c")
    # Keep separate clocks and helpers even when the candidate changes them.
    # The reference never called its absolute wait. Include all candidate
    # wait code so a new implementation cannot silently measure the old one.
    if name == "old":
        helpers = between(system, "void Win_SleepMs", "uint64_t MacSystem_Nanoseconds")
        clock = between(shared, "#if COD2_APPLE_SDK\nstatic uint32_t sys_timeBase;", "int Sys_MillisecondsRaw")
    else:
        helpers = between(system, "void Win_SleepMs", "char *MacSystem_HomePath")
        clock = between(shared, "#if COD2_APPLE_SDK\nstatic uint32_t sys_timeBase;", "#if COD2_RECONCILED")
        for header in ("platform/macos_system.h", "platform/frame_wait.h"):
            (out / header).write_text(source(header))
        helpers = '#include "platform/frame_wait.h"\n' + helpers
        if '#include "win_frame_wait.h"' in helpers:
            (out / f"{name}_wait.h").write_text(source("win32/win_frame_wait.h"))
            helpers = helpers.replace('"win_frame_wait.h"', f'"{name}_wait.h"')
        if qpc:
            if "Win_FrameWait(" not in loop or "int Win_FrameWait(" not in helpers:
                raise ValueError("This engine does not have the experimental QPC wait")
            helpers = "#define COD2_WIN_QPC_WAIT 1\n" + helpers
            failure = "frameTimerFailed"
            if name == "fixed" and "WinFrame_CanSleep(" not in helpers:
                raise ValueError("Expected the three-tick reserve")
            if name == "candidate" and "WinFrame_Plan(" not in helpers:
                raise ValueError("Expected the adaptive timer")
            helpers += f"\nint {name}_failed(void) {{ return {failure}; }}\n"
    sleep = between(net, "void NET_Sleep(int msec)\n{", "\n}") + "\n}\n"
    prefix = "#define PROBE_STEPS 1\n" if qpc else ""
    if name != "candidate":
        for symbol in ("Win_SleepMs", "Sys_Milliseconds", "NET_Sleep", "Sys_MillisecondsRaw",
                       "MacSystem_Nanoseconds", "MacSystem_ObserveFrame", "Win_FrameWait"):
            prefix += f"#define {symbol} {name}_{symbol}\n"
    template = (HERE / "FrameLoop.c").read_text()
    (out / f"{name}.c").write_text(template.replace("/* HELPERS */", prefix + helpers + clock + sleep)
                                  .replace("/* LOOP */", loop).replace("VARIANT", name))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine", help="engine commit used for the kit")
    parser.add_argument("output", type=Path, help="new directory for the MinGW inputs")
    parser.add_argument("--qpc", action="store_true", help="compare original, fixed and adaptive waits")
    args = parser.parse_args()
    revision = git("rev-parse", "--verify", "--end-of-options", args.engine + "^{commit}").strip()
    (args.output / "platform").mkdir(parents=True)
    stage(args.output, BASE, "old", args.qpc)
    if args.qpc:
        stage(args.output, FIXED, "fixed", True)
    stage(args.output, revision, "candidate", args.qpc)
    harness = HERE / ("qpc/Steps.c" if args.qpc else "FrameWait.c")
    (args.output / "measure.c").write_text(harness.read_text().replace("ENGINE_REVISION", revision)
                                          .replace("FIXED_REVISION", FIXED))
    print(f"A={BASE} C={FIXED} D={revision}" if args.qpc else f"A={BASE} B={revision}")
