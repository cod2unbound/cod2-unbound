#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
scratch=$(mktemp -d "${TMPDIR:-/tmp}/cod2-config-bindings.XXXXXX")
trap 'rm -rf "$scratch"' EXIT INT TERM
python3 "$root/tests/launcher/engine_keymap.py" "$scratch"
sdk=$(/usr/bin/xcrun --sdk macosx --show-sdk-path)
taskpolicy -b nice -n 19 /usr/bin/xcrun clang -target arm64-apple-macos26 -isysroot "$sdk" -fobjc-arc -DCOD2_X64=1 -DCOD2_CODX=1 -c "$root/launcher/NativeSetup.m" -o "$scratch/NativeSetup.o"
taskpolicy -b nice -n 19 /usr/bin/xcrun clang -target arm64-apple-macos26 -isysroot "$sdk" -fobjc-arc -DCOD2_X64=1 -DCOD2_CODX=1 -c "$root/src/platform/cod2x_native_shaders.m" -o "$scratch/NativeShaders.o"
taskpolicy -b nice -n 19 /usr/bin/xcrun clang -target arm64-apple-macos26 -isysroot "$sdk" -DCOD2_X64=1 -DCOD2_CODX=1 -c "$root/src/PC/qcommon/cod2x_url.c" -o "$scratch/URL.o"
taskpolicy -b nice -n 19 /usr/bin/xcrun swiftc \
    -swift-version 6 -strict-concurrency=complete -warnings-as-errors -j 2 \
    -target arm64-apple-macos26 -sdk "$sdk" -O -import-objc-header "$root/launcher/NativeSetup.h" \
    "$root/launcher/Core.swift" "$root/launcher/Presentation.swift" \
    "$root/launcher/ConfigProfiles.swift" "$root/launcher/ConfigHistory.swift" "$root/launcher/ConfigCatalog.swift" \
    "$root/launcher/ConfigDocument.swift" "$root/launcher/InputDevices.swift" "$root/launcher/ConfigBindings.swift" \
    "$root/tests/launcher/InputDevicesTests.swift" "$root/tests/launcher/ConfigBindingsTests.swift" \
    "$scratch/NativeSetup.o" "$scratch/NativeShaders.o" "$scratch/URL.o" \
    -framework AppKit -lz -o "$scratch/ConfigBindingsTests"
TMPDIR="$scratch" taskpolicy -b nice -n 19 "$scratch/ConfigBindingsTests" "$scratch/engine-keymap.tsv" "$root/launcher/Resources/ConfigCatalog.json" \
    "$root/tests/launcher/fixtures/game-keys.json" "$@"
