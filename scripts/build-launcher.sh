#!/bin/bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd -P)
out=${1:?usage: build-launcher.sh OUTPUT [--test]}
mkdir -p "$out"
sdk=$(/usr/bin/xcrun --sdk macosx --show-sdk-path)
sdk_version=$(/usr/bin/xcrun --sdk macosx --show-sdk-version)
if [[ ${sdk_version%%.*} -lt 26 ]]; then
    printf 'The launcher requires the macOS 26 SDK or later (Xcode 26+); the selected SDK is %s.\n' "$sdk_version" >&2
    exit 1
fi
swift_flags=(-DCOD2_LIQUID_GLASS)
if [[ ${COD2_CODX_147:-0} == 1 ]]; then
    swift_flags+=(-DCOD2_CODX_147)
fi
clang=(/usr/bin/xcrun clang -target arm64-apple-macos26 -isysroot "$sdk" -fobjc-arc -DCOD2_X64=1 -DCOD2_CODX=1)
"${clang[@]}" -c "$root/launcher/NativeSetup.m" -o "$out/NativeSetup.o"
"${clang[@]}" -c "$root/src/platform/cod2x_native_shaders.m" -o "$out/NativeShaders.o"
/usr/bin/xcrun clang -target arm64-apple-macos26 -isysroot "$sdk" -DCOD2_X64=1 -DCOD2_CODX=1 -c "$root/src/PC/qcommon/cod2x_url.c" -o "$out/URL.o"
sources=("$root/launcher/Core.swift" "$root/launcher/Presentation.swift")
# Every other launcher source: models, views and Config Studio. A new file in launcher/ is built
# without editing this script; Main.swift is the app's entry point and joins only the app build.
views=()
for file in "$root"/launcher/*.swift; do
    case ${file##*/} in Core.swift|Presentation.swift|Main.swift) ;; *) views+=("$file") ;; esac
done
name=CoD2Launcher
if [[ ${2:-} == --test ]]; then
    sources+=("$root/tests/launcher/CoreTests.swift")
    name=LauncherTests
elif [[ ${2:-} == --snapshots ]]; then
    # Review harness: every launcher view with a test-only window that can capture real glass.
    # Like an app bundle, it names its accent colour in an embedded Info.plist and finds the
    # compiled Assets.car beside the executable.
    swift_flags+=(-DCOD2_LAUNCHER_SNAPSHOTS)
    sources+=("${views[@]}" "$root"/tests/launcher/Snapshots*.swift "$root/tests/launcher/DirectoryFixture.swift" "$root/tests/launcher/SteamQRFixture.swift")
    name=LauncherSnapshots
    /usr/bin/plutil -create xml1 "$out/Info.plist"
    /usr/bin/plutil -insert CFBundleIdentifier -string com.cod2unbound.app.snapshots "$out/Info.plist"
    if "$root/scripts/compile-launcher-icon.sh" "$out/assets" >/dev/null; then
        cp "$out/assets/Assets.car" "$out/Assets.car"
        /usr/bin/plutil -insert NSAccentColorName -string AccentColor "$out/Info.plist"
    else
        printf 'Rendering with the system accent: this toolchain cannot compile the asset catalog.\n' >&2
    fi
    swift_flags+=(-Xlinker -sectcreate -Xlinker __TEXT -Xlinker __info_plist -Xlinker "$out/Info.plist")
elif [[ ${2:-} == --network-test ]]; then
    sources+=("$root/launcher/Network.swift" "$root/tests/launcher/NetworkTests.swift")
    name=LauncherNetworkTests
elif [[ ${2:-} == --server-refresh-test ]]; then
    sources+=("${views[@]}" "$root/tests/launcher/ServerRefreshTests.swift")
    swift_flags+=(-Onone -whole-module-optimization)
    name=LauncherServerRefreshTests
elif [[ ${2:-} == --launch-setup-test ]]; then
    sources+=("${views[@]}" "$root/tests/launcher/LaunchSetupTests.swift" "$root/tests/launcher/ArchiveFixture.swift")
    swift_flags+=(-Onone -whole-module-optimization)
    name=LauncherFlowTests
elif [[ ${2:-} == --steam-download-test ]]; then
    sources+=("${views[@]}" "$root/tests/launcher/SteamDownloadTests.swift" "$root/tests/launcher/ArchiveFixture.swift" "$root/tests/launcher/SteamNotesFixture.swift" "$root/tests/launcher/SteamQRFixture.swift")
    swift_flags+=(-Onone -whole-module-optimization -parse-as-library)
    name=SteamDownloadTests
else
    sources+=("${views[@]}" "$root/launcher/Main.swift")
    version=$(/usr/bin/xcrun python3 -B "$root/tools/build-version.py")
    /usr/bin/plutil -create xml1 "$out/LauncherInfo.plist"
    /usr/bin/plutil -insert CFBundleShortVersionString -string "${version%%+*}" "$out/LauncherInfo.plist"
    /usr/bin/plutil -insert CFBundleVersion -string 1 "$out/LauncherInfo.plist"
    if [[ $version == *+* ]]; then
        /usr/bin/plutil -insert CoD2BuildVersion -string "$version" "$out/LauncherInfo.plist"
    fi
    swift_flags+=(-Xlinker -sectcreate -Xlinker __TEXT -Xlinker __info_plist -Xlinker "$out/LauncherInfo.plist")
fi
/usr/bin/xcrun swiftc -j 1 -swift-version 6 -strict-concurrency=complete -warnings-as-errors \
    -target arm64-apple-macos26 -sdk "$sdk" -O -import-objc-header "$root/launcher/NativeSetup.h" \
    ${swift_flags[@]+"${swift_flags[@]}"} "${sources[@]}" "$out/NativeSetup.o" "$out/NativeShaders.o" "$out/URL.o" \
    -framework AppKit -framework SwiftUI -framework Network -lz -o "$out/$name"
# Development builds find the bundled OFL fonts and Config Studio's data files beside the executable;
# app bundles use Resources.
mkdir -p "$out/Fonts"
cp "$root"/launcher/Resources/Fonts/* "$out/Fonts/"
catalog=ConfigCatalog.json
if [[ ${COD2_CODX_147:-0} == 1 ]]; then
    catalog=ConfigCatalog147.json
fi
cp "$root/launcher/Resources/$catalog" "$out/ConfigCatalog.json"
cp "$root/launcher/Resources/ConfigRulesets.json" "$root/launcher/Resources/ConfigOptimizer.json" \
    "$root/launcher/Resources/WeaponNames.json" "$out/"
