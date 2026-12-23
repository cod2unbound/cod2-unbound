#!/usr/bin/env bash
# Usage: run.sh GAME_DIRECTORY [engine arguments...]
# Draws with the original shaders (tools/macos/game-window.sh); COD2_SHADERS=approximate
# chooses approximate ones by name, with "approximate" in COD2_RUN_DIR.
set -euo pipefail
if [[ $# -lt 1 ]]; then
    echo 'Usage: run.sh GAME_DIRECTORY [engine arguments...]' >&2
    exit 2
fi
repo=$(cd "$(dirname "$0")/../.." && pwd)
# A CoD2x build asks CoD2x's services at every start; COD2X_LIVE_SERVICES=1 lets it.
# shellcheck source=/dev/null
. "$repo/tools/cod2x/standin_env.sh"
binary=${COD2_BINARY:-"$repo/output/build-macos/cod2_macos"}
[[ -x $binary ]] || { echo "Missing executable: $binary" >&2; exit 2; }
# shellcheck source=/dev/null
. "$repo/tools/game-data.sh"
require_game_archives "$1/main"
data=$(cd "$1" && pwd)
shift
run_dir=${COD2_RUN_DIR:-"$repo/output/macos-run-$(date -u +%Y%m%dT%H%M%SZ)-$$"}
mkdir -p "$run_dir/home"
run_dir=$(cd "$run_dir" && pwd)
# The legacy main concatenates argv without quoting. Preserve paths through
# that second parse by putting literal double quotes in the engine arguments.
case "$data$run_dir" in
    *\"*|*\;*|*+*|*$'\n'*|*$'\r'*) echo 'Paths cannot contain quotes, semicolons, + or newlines' >&2; exit 2 ;;
esac
args=(+set fs_basepath "\"$data\"" +set fs_homepath "\"$run_dir/home\""
      +set logfile 2 +set com_maxfps 250 +set r_swapInterval 0 +set m_filter 0 +set cl_mouseAccel 0)
{
    date -u
    uname -a
    printf 'binary=%s\ndata=%s\n' "$binary" "$data"
    printf 'argv:'
    printf ' %q' "${args[@]}" "$@"
    printf '\n'
} > "$run_dir/launch.txt"
. "$repo/tools/macos/game-window.sh"
game_window_shaders "$run_dir" "$data" "$binary"
printf 'Logs and writable home: %s\n' "$run_dir"
# Caller arguments come last so settings can be overridden explicitly.
status=0
"$binary" "${args[@]}" "$@" 2>&1 | tee "$run_dir/console.log" || status=$?
game_window_check "$run_dir" "$run_dir/console.log"
exit "$status"
