#!/bin/sh
# Early boxes and links to a game that is starting, without a window: the boxes' words before the text file is
# loaded, the game's link queue in both editions, and the answer the launcher waits for.
set -eu
root=$(CDPATH='' cd -- "$(dirname "$0")/../.." && pwd)
scratch=$(mktemp -d "${TMPDIR:-/tmp}/cod2-game-link.XXXXXX")
trap 'rm -rf "$scratch"' EXIT INT TERM
sdk=$(/usr/bin/xcrun --sdk macosx --show-sdk-path)
tests="$root/tests/launcher/game_link"
compile() { /usr/bin/xcrun clang -target arm64-apple-macos26 -isysroot "$sdk" -DCOD2_X64=1 -I"$root/src" -I"$root/src/headers" "$@"; }

refs=$(sed -n 's/.*Win_LocalizeRef("\([A-Z_]*\)").*/"\1",/p' "$root/src/Mac/Main/mac_main.c" | sort -u | tr -d '\n')
[ -n "$refs" ] || { echo "FAIL: the start-up code names no messages" >&2; exit 1; }
for build in mac windows; do
    flag=-DCOD2_TEST_BUILD=1
    [ "$build" = mac ] || flag=-DCOD2_WINDOWS_NATIVE=1
    compile -w "$flag" "-DREFERENCES=$refs" "$tests/startup_text.c" "$root/src/PC/win32/win_localize.c" -o "$scratch/text-$build"
    "$scratch/text-$build"
done

for edition in 0 1; do
    for program in link_queue receiver; do
        compile -fobjc-arc -DCOD2_MAC_D3D9=1 -DCOD2_MAC_APP_URL=1 "-DCOD2_CODX=$edition" "$tests/$program.m" \
            "$root/src/platform/cod2x_native_macos.m" "$root/src/platform/cod2x_native_shaders.m" "$root/src/PC/qcommon/cod2x_url.c" \
            -framework AppKit -framework Carbon -lz -o "$scratch/$program-$edition"
    done
    "$scratch/link_queue-$edition"
done

compile -fobjc-arc -DCOD2_CODX=1 -c "$root/launcher/NativeSetup.m" -o "$scratch/NativeSetup.o"
compile -fobjc-arc -DCOD2_CODX=1 -c "$root/src/platform/cod2x_native_shaders.m" -o "$scratch/NativeShaders.o"
compile -DCOD2_CODX=1 -c "$root/src/PC/qcommon/cod2x_url.c" -o "$scratch/URL.o"
/usr/bin/xcrun swiftc -j 1 -parse-as-library -swift-version 6 -strict-concurrency=complete -warnings-as-errors \
    -target arm64-apple-macos26 -sdk "$sdk" -Onone -import-objc-header "$root/launcher/NativeSetup.h" \
    "$root/launcher/Core.swift" "$root/launcher/Presentation.swift" "$root/tests/launcher/GameLinkTests.swift" \
    "$scratch/NativeSetup.o" "$scratch/NativeShaders.o" "$scratch/URL.o" -framework AppKit -lz -o "$scratch/GameLinkTests"
for edition in 0 1; do "$scratch/GameLinkTests" "$scratch/receiver-$edition"; done
