#!/bin/sh
# Exercise launcher actions and setup's import transaction without windows or an engine.
set -eu
root=$(CDPATH='' cd -- "$(dirname "$0")/../.." && pwd)
scratch=$(mktemp -d "${TMPDIR:-/tmp}/cod2-launch-setup.XXXXXX")
trap 'rm -rf "$scratch"' EXIT INT TERM
mkdir "$scratch/home"
"$root/scripts/build-launcher.sh" "$scratch" --launch-setup-test
export HOME="$scratch/home" CFFIXED_USER_HOME="$scratch/home"
export COD2X_TEST_SERVICE_URL=http://127.0.0.1:9 COD2X_TEST_UPDATER_ADDRESS=127.0.0.1:9
export COD2X_TEST_UPDATER_URL=http://127.0.0.1:9/api/updater/check
if [ -n "${COD2_TEST_UPDATE_FEED:-}" ] && [ -n "${COD2_TEST_HOSTING_GAME_BUNDLE:-}" ]; then
    "$scratch/LauncherFlowTests"
else
    python3 -B "$root/tests/launcher/hosted_update_fixture.py" "$scratch" "$scratch/LauncherFlowTests"
fi
