#!/bin/sh
# Settings › Game Data › Game files: the quick look, the full check, its remembered result and its words, on
# archives made up here.
#
#   game_files.sh --data <game folder>   checks a real copy instead, read only, and prints the times.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
# The disc reader refuses links. macOS can shorten /private/var back to /var.
temporary=$(CDPATH='' cd -- "${TMPDIR:-/tmp}" && pwd -P)
case $temporary in
    /private/*) temporary=$root/output; mkdir -p "$temporary" ;;
esac
scratch=$(mktemp -d "$temporary/cod2-game-files.XXXXXX")
trap 'chmod -R u+rw "$scratch"; rm -rf "$scratch"' EXIT INT TERM
sdk=$(/usr/bin/xcrun --sdk macosx --show-sdk-path)
clang="/usr/bin/xcrun clang -target arm64-apple-macos26 -isysroot $sdk -DCOD2_X64=1 -DCOD2_CODX=1"
$clang -fobjc-arc -c "$root/launcher/NativeSetup.m" -o "$scratch/setup.o"
$clang -fobjc-arc -c "$root/src/platform/cod2x_native_shaders.m" -o "$scratch/shaders.o"
$clang -c "$root/src/PC/qcommon/cod2x_url.c" -o "$scratch/url.o"
/usr/bin/xcrun swiftc -j 1 -swift-version 6 -strict-concurrency=complete -warnings-as-errors -O -parse-as-library \
    -target arm64-apple-macos26 -sdk "$sdk" -import-objc-header "$root/launcher/NativeSetup.h" \
    "$root/launcher/Core.swift" "$root/launcher/Presentation.swift" "$root/launcher/Hosting.swift" "$root/launcher/HostingCustom.swift" \
    "$root/launcher/GameFilesCheck.swift" "$root/launcher/SetupCheck.swift" "$root/launcher/DiscInstall.swift" \
    "$root/tests/launcher/DiscInstallTests.swift" "$root/tests/launcher/ArchiveFixture.swift" "$root/tests/launcher/GameFilesTests.swift" \
    "$scratch/setup.o" "$scratch/shaders.o" "$scratch/url.o" -framework AppKit -lz -o "$scratch/GameFilesTests"
if [ "${1:-}" = --data ]; then
    "$scratch/GameFilesTests" --data "${2:?usage: game_files.sh --data <game folder>}"
else
    mkdir "$scratch/run"
    "$scratch/GameFilesTests" "$scratch/run"
fi
