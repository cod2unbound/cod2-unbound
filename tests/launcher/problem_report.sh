#!/bin/sh
# Save Problem Report…: the blanking, the ZIP and how saving fails. The saved file is read back here and by Python's ZIP reader.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
scratch=$(mktemp -d "${TMPDIR:-/tmp}/cod2-problem-report.XXXXXX")
trap 'rm -rf "$scratch"' EXIT INT TERM
taskpolicy -b nice -n 19 bash "$root/scripts/build-launcher.sh" "$scratch/core" --test
taskpolicy -b nice -n 19 /usr/bin/xcrun swiftc -j 1 -swift-version 6 -strict-concurrency=complete -warnings-as-errors \
    -target arm64-apple-macos26 -sdk "$(/usr/bin/xcrun --sdk macosx --show-sdk-path)" -O -parse-as-library \
    -import-objc-header "$root/launcher/NativeSetup.h" \
    "$root/launcher/Core.swift" "$root/launcher/Presentation.swift" "$root/launcher/ProblemReport.swift" "$root/tests/launcher/ProblemReportTests.swift" \
    "$scratch/core/NativeSetup.o" "$scratch/core/NativeShaders.o" "$scratch/core/URL.o" \
    -framework AppKit -lz -o "$scratch/ProblemReportTests"
"$scratch/ProblemReportTests" "$scratch/run"
python3 - "$scratch/run/Desktop" <<'PYTHON'
import pathlib, sys, zipfile
(path,) = pathlib.Path(sys.argv[1]).glob("*.zip")
with zipfile.ZipFile(path) as report:
    assert report.testzip() is None, "a damaged entry"
    names = report.namelist()
    text = "\n".join(names) + "".join(report.read(name).decode("utf-8") for name in names)
for secret in ("86d3", "adminword", "clientword", "letmein", "alice", "203.0.113.7"):
    assert secret not in text.lower(), secret
assert "about-this-report.txt" in names and len(names) == 15, names
print(f"PASS: a second ZIP reader opens the report ({len(names)} files) and finds no secret")
PYTHON
if [ -n "${COD2_PROBLEM_REPORT_MEASURE:-}" ]; then "$scratch/ProblemReportTests" "$scratch/measure" measure; fi
