#!/bin/sh
# Recordings in Library › Demos: the program's answer, the rows' memory and the page's content, without a window.
# COD2_DEMOFACTS (the built program) and COD2_RECORDINGS (a folder with our eleven recordings) add the real run.
set -eu
root=$(CDPATH='' cd -- "$(dirname "$0")/../.." && pwd)
out="${COD2_LAUNCHER_TEST_OUTPUT:-$root/output/ws28/unit}/recording-page"
mkdir -p "$out"
sdk=$(/usr/bin/xcrun --sdk macosx --show-sdk-path)
target=arm64-apple-macos26
scratch=$(mktemp -d "${TMPDIR:-/tmp}/cod2-recording-page.XXXXXX")
trap 'rm -rf "$scratch"' EXIT INT TERM
/usr/bin/xcrun clang -target "$target" -isysroot "$sdk" -fobjc-arc -DCOD2_X64=1 -DCOD2_CODX=1 -c "$root/launcher/NativeSetup.m" -o "$out/NativeSetup.o"
/usr/bin/xcrun clang -target "$target" -isysroot "$sdk" -fobjc-arc -DCOD2_X64=1 -DCOD2_CODX=1 -c "$root/src/platform/cod2x_native_shaders.m" -o "$out/NativeShaders.o"
/usr/bin/xcrun clang -target "$target" -isysroot "$sdk" -DCOD2_X64=1 -DCOD2_CODX=1 -c "$root/src/PC/qcommon/cod2x_url.c" -o "$out/URL.o"
/usr/bin/xcrun swiftc -j 1 -swift-version 6 -strict-concurrency=complete -warnings-as-errors -parse-as-library \
    -target "$target" -sdk "$sdk" -Onone -import-objc-header "$root/launcher/NativeSetup.h" \
    "$root/launcher/Core.swift" "$root/launcher/Presentation.swift" "$root/launcher/RecordingFacts.swift" "$root/launcher/RecordingStatistics.swift" "$root/launcher/RecordingModel.swift" \
    "$root/launcher/RecordingPlaces.swift" "$root/launcher/RecordingMap.swift" "$root/launcher/RecordingMapModel.swift" "$root/launcher/MapPlans.swift" \
    "$root/tests/launcher/RecordingPageTests.swift" \
    "$out/NativeSetup.o" "$out/NativeShaders.o" "$out/URL.o" -framework AppKit -lz -o "$out/RecordingPageTests"
set -- "$root/tests/launcher/fixtures/recordings" "$scratch"
if [ -n "${COD2_DEMOFACTS:-}" ] && [ -n "${COD2_RECORDINGS:-}" ]; then set -- "$@" "$COD2_DEMOFACTS" "$COD2_RECORDINGS"; fi
CFFIXED_USER_HOME="$scratch/home" HOME="$scratch/home" "$out/RecordingPageTests" "$@"
