#!/usr/bin/env bash
# Launch the local arm64 client at 333, with no writes to licensed game data.
set -euo pipefail
repo=$(cd "$(dirname "$0")/../.." && pwd)
# A CoD2x build asks CoD2x's services at every start; COD2X_LIVE_SERVICES=1 lets it.
# shellcheck source=/dev/null
. "$repo/tools/cod2x/standin_env.sh"
binary=${COD2_BINARY:-"$repo/build-macos/cod2_macos"}
data=${COD2_DATA_DIR:-"$HOME/Games/CoD2"}
resolution=${COD2_RESOLUTION:-1920x1080}
borderless=${COD2_BORDERLESS:-1}
run_dir=${COD2_RUN_DIR:-"$repo/output/fullscreen"}
[[ -x $binary ]] || { echo "Missing executable: $binary" >&2; exit 2; }
# shellcheck source=/dev/null
. "$repo/tools/game-data.sh"
require_game_archives "$data/main"
binary=$(cd "$(dirname "$binary")" && pwd)/$(basename "$binary")
[[ $resolution =~ ^[1-9][0-9]*x[1-9][0-9]*$ ]] || { echo 'COD2_RESOLUTION must be WIDTHxHEIGHT with positive dimensions.' >&2; exit 2; }
[[ $borderless == 0 || $borderless == 1 ]] || { echo 'COD2_BORDERLESS must be 0 or 1.' >&2; exit 2; }
case "$data$run_dir" in
    *\"*|*\;*|*+*|*$'\n'*|*$'\r'*) echo 'Paths cannot contain quotes, semicolons, + or newlines.' >&2; exit 2 ;;
esac
mkdir -p "$run_dir/home"
data=$(cd "$data" && pwd)
run_dir=$(cd "$run_dir" && pwd)
cd "$run_dir"
exec "$binary" +set fs_basepath "\"$data\"" +set fs_homepath "\"$run_dir/home\"" \
    +set r_mode "$resolution" +set r_fullscreen 1 +set r_borderless "$borderless" \
    +set com_maxfps 333 +set r_swapInterval 0 +set in_rawmouse 1 \
    +set m_filter 0 +set cl_mouseAccel 0 +set logfile 0 +set developer 0 \
    +set com_introPlayed 1 "$@"
