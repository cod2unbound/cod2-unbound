#!/bin/sh
# Exercise launcher actions and setup's import transaction without windows or an engine.
# For many games that end at random moments: LauncherFlowTests --game-ends COUNT, with COD2_TEST_LOOK_MICROSECONDS=5000 for a look as long as the real one.
set -eu
root=$(CDPATH='' cd -- "$(dirname "$0")/../.." && pwd)
# Setup's search for a game folder follows no link, and macOS reaches its own temporary folders through one.
temporary=$(CDPATH='' cd -- "${TMPDIR:-/tmp}" && pwd -P)
case $temporary in
    /private/*) temporary=$root/output; mkdir -p "$temporary" ;;
esac
scratch=$(mktemp -d "$temporary/cod2-launch-setup.XXXXXX")
trap 'rm -rf "$scratch"' EXIT INT TERM
mkdir "$scratch/home" "$scratch/display-home" "$scratch/override-home"
"$root/scripts/build-launcher.sh" "$scratch" --launch-setup-test
HOME="$scratch/display-home" CFFIXED_USER_HOME="$scratch/display-home" "$scratch/LauncherFlowTests" --display-defaults spaces
# Run the same headless executable inside a private bundle to exercise Bundle.main.
app="$scratch/display.noindex/Display.app"
mkdir -p "$app/Contents/MacOS"
cp "$scratch/LauncherFlowTests" "$app/Contents/MacOS/"
/usr/bin/plutil -create xml1 "$app/Contents/Info.plist"
/usr/bin/plutil -insert CFBundleIdentifier -string com.cod2unbound.app.test.display "$app/Contents/Info.plist"
/usr/bin/plutil -insert CFBundleExecutable -string LauncherFlowTests "$app/Contents/Info.plist"
/usr/bin/plutil -insert CoD2DefaultFullscreen -string exclusive "$app/Contents/Info.plist"
HOME="$scratch/override-home" CFFIXED_USER_HOME="$scratch/override-home" "$app/Contents/MacOS/LauncherFlowTests" --display-defaults exclusive
export HOME="$scratch/home" CFFIXED_USER_HOME="$scratch/home"
export COD2X_TEST_SERVICE_URL=http://127.0.0.1:9 COD2X_TEST_UPDATER_ADDRESS=127.0.0.1:9
export COD2X_TEST_UPDATER_URL=http://127.0.0.1:9/api/updater/check
if [ -n "${COD2_TEST_UPDATE_FEED:-}" ] && [ -n "${COD2_TEST_HOSTING_GAME_BUNDLE:-}" ]; then
    "$scratch/LauncherFlowTests"
else
    python3 -B "$root/tests/launcher/hosted_update_fixture.py" "$scratch" "$scratch/LauncherFlowTests"
fi
