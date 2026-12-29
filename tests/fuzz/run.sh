#!/bin/sh
# Build the network-parser fuzz targets, replay every regression input, and run
# a short smoke campaign on each. Run from anywhere; needs a native build with a
# compile database (see CONTRIBUTING.md). On a shared Mac, prefix with
# `taskpolicy -b nice -n 19`.
#
#   tests/fuzz/run.sh [BUILD_DIR] [SMOKE_SECONDS]
#
# BUILD_DIR defaults to build-macos, SMOKE_SECONDS to 30. Set SMOKE_SECONDS=0 to
# replay regressions and fixed seeds only. A crash makes a target exit non-zero and stops the
# script; the offending input is written under BUILD_DIR/fuzz/crashes/.
#
# Longer campaigns (minutes to hours), reproducible from their seed:
#   build-macos/fuzz/oob -seed=1 -max_total_time=3600 -max_len=8192 \
#       -artifact_prefix=build-macos/fuzz/crashes/ build-macos/fuzz/seeds/oob
# Minimise a crash, then add it under tests/fuzz/regressions/<target>/:
#   build-macos/fuzz/oob -minimize_crash=1 \
#       -artifact_prefix=build-macos/fuzz/crashes/ <crashing-input>
#
# On a toolchain whose clang ships libFuzzer (Homebrew LLVM, not Apple clang),
# build the same targets against it and fuzz with the upstream engine:
#   tests/fuzz/build.py --libfuzzer
#   build-macos/fuzz/oob -max_total_time=3600 build-macos/fuzz/seeds/oob
set -eu

root=$(CDPATH='' cd -- "$(dirname -- "$0")/../.." && pwd)
build=${1:-"$root/build-macos"}
smoke=${2:-30}
case $smoke in
    *[!0-9]*) echo "SMOKE_SECONDS must be a non-negative integer" >&2; exit 2 ;;
esac
cd "$root"

if [ ! -f "$build/compile_commands.json" ]; then
    echo "No compile database at $build/compile_commands.json." >&2
    echo "Configure a native build first (see CONTRIBUTING.md)." >&2
    exit 2
fi

out="$build/fuzz"
seeds="$out/seeds"
crashes="$out/crashes"
mkdir -p "$crashes"

echo "== building targets =="
python3 tests/fuzz/build.py --build "$build"
if [ "$smoke" -eq 0 ]; then
    # Never replay a previous campaign's mutable corpus in the fixed run.
    seeds=$(mktemp -d "$out/fixed.XXXXXXXX")
    trap 'rm -r "$seeds"' EXIT
fi
python3 tests/fuzz/make_seeds.py "$seeds"

status=0
for source in tests/fuzz/targets/*.c; do
    [ -f "$source" ] || { echo "missing fuzz targets" >&2; exit 2; }
    target=${source##*/}
    target=${target%.c}
    exe="$out/$target"
    [ -x "$exe" ] || { echo "missing target $exe" >&2; exit 2; }

    echo "== $target: regressions =="
    regdir="tests/fuzz/regressions/$target"
    if [ -d "$regdir" ] && [ -n "$(ls -A "$regdir" 2>/dev/null)" ]; then
        "$exe" -artifact_prefix="$crashes/$target-" "$regdir"/* || status=1
    else
        echo "  (none)"
    fi

    if [ "$smoke" -eq 0 ]; then
        echo "== $target: fixed seeds =="
        set -- "$seeds/$target"/*
        for input do
            [ -f "$input" ] || { echo "missing seed for $target" >&2; exit 2; }
        done
        "$exe" -artifact_prefix="$crashes/$target-" "$@" || status=1
    elif [ "$smoke" -gt 0 ]; then
        echo "== $target: ${smoke}s smoke campaign =="
        maxlen=$(cat "$out/$target.max_len" 2>/dev/null || echo 4096)
        "$exe" -seed=1 -max_total_time="$smoke" -max_len="$maxlen" \
            -artifact_prefix="$crashes/$target-" "$seeds/$target" || status=1
    fi
done

if [ "$status" -eq 0 ]; then
    echo "== all targets passed =="
else
    echo "== FAILURES: inspect $crashes ==" >&2
fi
exit "$status"
