#!/bin/sh
set -eu
root=$(CDPATH='' cd -- "$(dirname "$0")/../.." && pwd)
# Keep review captures and temporary builds in task-private directories when requested.
out="${COD2_LAUNCHER_TEST_OUTPUT:-$root/output/ws28/unit}"
mkdir -p "$out"
"$root/scripts/build-launcher.sh" "$out" --test
"$out/LauncherTests" "$root/tests/launcher/fixtures"

python3 "$root/tests/launcher/network.py"
sh "$root/tests/launcher/server_refresh.sh"
sh "$root/tests/launcher/launch_setup.sh"
sh "$root/tests/launcher/game_link.sh"
sh "$root/tests/launcher/artwork.sh"
COD2_MATCH_TEST_OUTPUT="${COD2_MATCH_TEST_OUTPUT:-$out/matches.noindex}" sh "$root/tests/launcher/match_summaries.sh"
sh "$root/tests/launcher/recording_page.sh"
sh "$root/tests/launcher/config_document.sh"
sh "$root/tests/launcher/config_profiles.sh"
sh "$root/tests/launcher/config_launch.sh"
sh "$root/tests/launcher/config_studio.sh"
sh "$root/tests/launcher/config_catalog.sh"
sh "$root/tests/launcher/config_import.sh"
sh "$root/tests/launcher/config_import_session.sh"
sh "$root/tests/launcher/config_directory.sh"
sh "$root/tools/config-directory/test.sh"
sh "$root/tests/launcher/config_rules.sh"
sh "$root/tests/launcher/config_checker.sh"
sh "$root/tests/launcher/config_checkup.sh"
sh "$root/tests/launcher/config_bindings.sh"
sh "$root/tests/launcher/config_ready_check.sh"
sh "$root/tests/launcher/input_devices.sh"
sh "$root/tests/launcher/config_chains.sh"
sh "$root/tests/launcher/config_discover.sh"
sh "$root/tests/launcher/config_share.sh"
sh "$root/tests/launcher/hosting.sh"
sh "$root/tests/launcher/game_files.sh"
sh "$root/tests/launcher/uninstall.sh"
sh "$root/tests/launcher/problem_report.sh"
sh "$root/tests/launcher/player_report.sh"
sh "$root/tests/launcher/steam_download.sh"
COD2_USAGE_TEST_OUTPUT="${COD2_USAGE_TEST_OUTPUT:-$out/usage.noindex}" sh "$root/tests/launcher/usage_data.sh"
"$root/scripts/fetch-launcher-fonts.sh" --check

# One shape system: buttons take their style from Theme.swift (capsules, or circles for a lone
# symbol) or are plain text and glyph buttons. The review harness checks the rendered geometry.
if grep -n -E '\.buttonStyle\(|\.buttonBorderShape\(' "$root"/launcher/*.swift |
    grep -v -E 'launcher/Theme\.swift:|\.buttonStyle\(\.plain\)|\.buttonStyle\(RowButtonStyle'; then
    echo "FAIL: button styles outside launcher/Theme.swift" >&2
    exit 1
fi
echo "PASS: every button style comes from launcher/Theme.swift"

# Keep the material rendering path typechecked for accessibility and explicit fallback captures.
sdk=$(/usr/bin/xcrun --sdk macosx --show-sdk-path)
views=""
for file in "$root"/launcher/*.swift; do
    views="$views $file"
done
# shellcheck disable=SC2086
taskpolicy -b nice -n 19 /usr/bin/xcrun swiftc -j 1 -typecheck -swift-version 6 -strict-concurrency=complete -warnings-as-errors \
    -target arm64-apple-macos26 -sdk "$sdk" -import-objc-header "$root/launcher/NativeSetup.h" $views
echo "PASS: views typecheck without COD2_LIQUID_GLASS (material rendering branch)"

# The snapshot runner's own tests are headless.
python3 "$root/tests/launcher/test_snapshots_script.py"
if [ "${COD2_LAUNCHER_SKIP_WINDOWS:-0}" = 1 ]; then
    echo "SKIP: launcher window phases"
    exit 0
fi

# Render every screen in both appearances through the review harness and check the images.
# COD2_LAUNCHER_SNAPSHOT_GROUP=home|servers|library|configs|settings|shell captures that group only,
# for a change to one page. A release needs the full run, without it.
if [ -n "${COD2_LAUNCHER_SNAPSHOT_GROUP:-}" ]; then
    python3 "$root/tests/launcher/snapshots.py" "${COD2_LAUNCHER_SNAPSHOT_OUTPUT:-$out/snapshots}" --group "$COD2_LAUNCHER_SNAPSHOT_GROUP"
else
    python3 "$root/tests/launcher/snapshots.py" "${COD2_LAUNCHER_SNAPSHOT_OUTPUT:-$out/snapshots}"
fi
