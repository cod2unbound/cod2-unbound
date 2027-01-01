#!/usr/bin/env python3
"""Stage two isolated Original client loops for the kit's x64 MinGW build."""
import argparse
from pathlib import Path
import subprocess

HERE = Path(__file__).resolve().parent
BASE = "1e7947bd97f80a0eb2b2e76250a9241d8e17f212"  # v0.6.3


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
            (out / "win_frame_wait.h").write_text(source("win32/win_frame_wait.h"))
        if qpc:
            if "Win_FrameWait(" not in loop or "int Win_FrameWait(" not in helpers:
                raise ValueError("This engine does not have the experimental QPC wait")
            helpers = "#define COD2_WIN_QPC_WAIT 1\n" + helpers
            helpers += "\nint candidate_failed(void) { return frameTimerFailed || !frameClock.cap; }\n"
    sleep = between(net, "void NET_Sleep(int msec)\n{", "\n}") + "\n}\n"
    prefix = "".join(f"#define {symbol} old_{symbol}\n" for symbol in
                     ("Win_SleepMs", "Sys_Milliseconds", "NET_Sleep")) if name == "old" else ""
    template = (HERE / "FrameLoop.c").read_text()
    (out / f"{name}.c").write_text(template.replace("/* HELPERS */", prefix + helpers + clock + sleep)
                                  .replace("/* LOOP */", loop).replace("VARIANT", name))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine", help="engine commit used for the kit")
    parser.add_argument("output", type=Path, help="new directory for the MinGW inputs")
    parser.add_argument("--qpc", action="store_true", help="compare the experimental QPC client with 0.6.3")
    args = parser.parse_args()
    revision = git("rev-parse", "--verify", "--end-of-options", args.engine + "^{commit}").strip()
    (args.output / "platform").mkdir(parents=True)
    stage(args.output, BASE, "old")
    stage(args.output, revision, "candidate", args.qpc)
    harness = (HERE / "FrameWait.c").read_text().replace("ENGINE_REVISION", revision)
    if args.qpc:
        harness = "#define COD2_WIN_QPC_WAIT 1\n" + harness
        harness = harness.replace(f"B={revision} ", f"B={revision}+qpc ")
    (args.output / "measure.c").write_text(harness)
    print(f"A={BASE} B={revision}")
