#!/bin/bash
# The three real-app launcher tests, in order: lifecycle.py and cold_url.py
# (a launcher app with a stand-in game) and real_handoff.py (the built app
# with both real engines and your game files). They put a launcher, and in the
# last one a full-screen game, on the screen for a short time, so they are a
# release step and not part of run.sh. Run them with nothing else on the
# screen and no game running.
#
#   bash tests/launcher/real_app.sh APP GAME_DIR MAC_BINARY OUTPUT
#
# APP         a built "CoD2 Unbound.app"; all three tests use its launcher.
# GAME_DIR    your game folder, read only (for example ~/Games/CoD2).
# MAC_BINARY  the original Mac 1.3 game binary, which setup looks for.
# OUTPUT      a new folder outside the checkout for logs and private homes.
#
# Every start gets a private home inside OUTPUT and a made-up CD key, and
# CoD2x's services point at a port on this Mac that nothing listens on.
# COD2_HANDOFF_CYCLES (1 to 5, default 2) sets real_handoff.py's cycles.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd -P)
if [[ $# -ne 4 ]]; then
    sed -n '9,14p' "$0" | sed 's/^# \{0,1\}//' >&2
    exit 2
fi
app=$(cd "$1" && pwd -P)
game=$2 mac_binary=$3 output=$4
[[ -x "$app/Contents/MacOS/CoD2Launcher" ]] || { printf 'No launcher in %s.\n' "$app" >&2; exit 2; }
[[ -d "$game/main" ]] || { printf 'No main folder in %s.\n' "$game" >&2; exit 2; }
# Setup takes a folder that still holds the download tool's notes for an unfinished download.
if [[ -e "$game/.DepotDownloader" ]]; then
    printf '%s holds .DepotDownloader, so setup treats it as an unfinished download. Finish it with\n' "$game" >&2
    printf 'the launcher'\''s "Finish the Download…", or give a copy of the folder without it.\n' >&2
    exit 2
fi
[[ -f "$mac_binary" ]] || { printf 'No file at %s.\n' "$mac_binary" >&2; exit 2; }
[[ ! -e "$output" ]] || { printf '%s already exists; give a new folder.\n' "$output" >&2; exit 2; }
mkdir -p "$output"
output=$(cd "$output" && pwd -P)
case "$output/" in "$root"/*) printf 'Give a folder outside the checkout.\n' >&2; rmdir "$output"; exit 2 ;; esac
# shellcheck source=tools/cod2x/standin_env.sh
. "$root/tools/cod2x/standin_env.sh"
export COD2_LAUNCHER_TEST_OUTPUT="$output" COD2_LAUNCHER_BINARY="$app/Contents/MacOS/CoD2Launcher"
if pgrep -x 'cod2_macos(_stock)?(_metal)?' >/dev/null; then printf 'A game is running; close it first.\n' >&2; exit 1; fi
printf '== lifecycle.py\n'
python3 "$root/tests/launcher/lifecycle.py"
printf '== cold_url.py\n'
python3 "$root/tests/launcher/cold_url.py"
printf '== real_handoff.py\n'
python3 "$root/tests/launcher/real_handoff.py" "$app" --game "$game" --mac-binary "$mac_binary" \
    --output "$output/handoff" --cycles "${COD2_HANDOFF_CYCLES:-2}"
printf 'REAL APP: lifecycle.py, cold_url.py and real_handoff.py passed\n'
