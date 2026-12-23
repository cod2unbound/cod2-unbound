#!/bin/sh
# Settings › Advanced › Uninstall…: what is removed, what is kept and what is refused, in homes made up here.
# The Trash and the keychain are stand-ins, and the app is a copy of this test inside a small bundle of its own.
# Then the sheet's own flow through the launcher's model, with a stand-in server. No window is shown.
set -eu
root=$(CDPATH='' cd -- "$(dirname "$0")/../.." && pwd)
mkdir -p "$root/output"
scratch=$(mktemp -d "$root/output/cod2-uninstall.XXXXXX")
trap '/bin/chmod -R u+rwX "$scratch"; /usr/bin/chflags -R nouchg "$scratch"; rm -rf "$scratch"' EXIT INT TERM
sdk=$(/usr/bin/xcrun --sdk macosx --show-sdk-path)
clang="/usr/bin/xcrun clang -target arm64-apple-macos26 -isysroot $sdk -DCOD2_X64=1 -DCOD2_CODX=1"
$clang -fobjc-arc -c "$root/launcher/NativeSetup.m" -o "$scratch/setup.o"
$clang -fobjc-arc -c "$root/src/platform/cod2x_native_shaders.m" -o "$scratch/shaders.o"
$clang -c "$root/src/PC/qcommon/cod2x_url.c" -o "$scratch/url.o"
taskpolicy -b nice -n 19 /usr/bin/xcrun swiftc -j 1 -swift-version 6 -strict-concurrency=complete -warnings-as-errors -Onone -parse-as-library \
    -target arm64-apple-macos26 -sdk "$sdk" -import-objc-header "$root/launcher/NativeSetup.h" \
    "$root/launcher/Core.swift" "$root/launcher/Presentation.swift" "$root/launcher/Uninstall.swift" "$root/tests/launcher/UninstallTests.swift" \
    "$scratch/setup.o" "$scratch/shaders.o" "$scratch/url.o" -framework AppKit -lz -o "$scratch/UninstallTests"
app="$scratch/app.noindex/CoD2 Unbound.app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources" "$scratch/run" "$scratch/account"
cp "$scratch/UninstallTests" "$app/Contents/MacOS/"
/usr/bin/plutil -create xml1 "$app/Contents/Info.plist"
/usr/bin/plutil -insert CFBundleIdentifier -string com.cod2unbound.app.test.uninstall "$app/Contents/Info.plist"
/usr/bin/plutil -insert CFBundleExecutable -string UninstallTests "$app/Contents/Info.plist"
printf 'read after the move\n' > "$app/Contents/Resources/late.txt"
export HOME="$scratch/account" CFFIXED_USER_HOME="$scratch/account"
"$scratch/UninstallTests" "$scratch/run"
"$app/Contents/MacOS/UninstallTests" --moves-itself "$scratch/run"

views=
for file in "$root"/launcher/*.swift; do
    case ${file##*/} in Main.swift) ;; *) views="$views ${file##*/}" ;; esac
done
# The names in launcher/ hold no spaces, so this splits into one argument each.
(cd "$root/launcher" && taskpolicy -b nice -n 19 /usr/bin/xcrun swiftc -j 1 -swift-version 6 -strict-concurrency=complete -warnings-as-errors -Onone \
    -whole-module-optimization -parse-as-library -target arm64-apple-macos26 -sdk "$sdk" -import-objc-header NativeSetup.h \
    $views "$root/tests/launcher/UninstallFlowTests.swift" "$scratch/setup.o" "$scratch/shaders.o" "$scratch/url.o" \
    -framework AppKit -framework SwiftUI -framework Network -lz -o "$scratch/UninstallFlowTests")
flow="$scratch/flow.noindex/CoD2 Unbound.app"
mkdir -p "$flow/Contents/MacOS" "$flow/Contents/Resources" "$scratch/flow-home"
cp "$scratch/UninstallFlowTests" "$flow/Contents/MacOS/"
cp -R "$root/launcher/Resources/Fonts" "$root"/launcher/Resources/*.json "$flow/Contents/Resources/"
/usr/bin/plutil -create xml1 "$flow/Contents/Info.plist"
/usr/bin/plutil -insert CFBundleIdentifier -string com.cod2unbound.app.test.uninstall "$flow/Contents/Info.plist"
/usr/bin/plutil -insert CFBundleExecutable -string UninstallFlowTests "$flow/Contents/Info.plist"
export HOME="$scratch/flow-home" CFFIXED_USER_HOME="$scratch/flow-home"
export COD2X_TEST_SERVICE_URL=http://127.0.0.1:9 COD2X_TEST_UPDATER_ADDRESS=127.0.0.1:9
export COD2X_TEST_UPDATER_URL=http://127.0.0.1:9/api/updater/check
python3 -B "$root/tests/launcher/hosted_update_fixture.py" "$scratch" "$flow/Contents/MacOS/UninstallFlowTests" > "$scratch/flow.txt" || { cat "$scratch/flow.txt"; exit 1; }
cat "$scratch/flow.txt"
# A run that ended early with 0 is no pass.
/usr/bin/grep -q '^PASS: the Uninstall sheet' "$scratch/flow.txt" || { echo "FAIL: the sheet's checks did not reach their end"; exit 1; }
