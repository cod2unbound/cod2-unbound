# shellcheck shell=bash
# Sourced by bash tools that start a Mac game window: `. tools/macos/game-window.sh`.
# The shell side of tools/macos/game_window.py (read it for the rules).
#
#   game_window_shaders OUTPUT [GAME [ENGINE]]
#       Original shaders: exports COD2_MAC_SHADER_CACHE to a cache found or built in a
#       private home (COD2_SHADER_HOME, default $TMPDIR/cod2-unbound-shader-home), never the
#       owner's own app folder and never inside the repository.
#       COD2_SHADERS=approximate chooses approximate shaders by name instead; OUTPUT
#       must then say "approximate". Writes OUTPUT/shaders.txt.
#   game_window_check OUTPUT LOG...
#       Fails when a log shows a refused start, or approximate shaders where the
#       original ones were asked for. Run it after the game.
game_window_tool="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/game_window.py"

game_window_shaders() {
    local output=$1 data=${2:-} engine=${3:-} lines
    local args=(prepare --output "$output")
    [[ -n $data ]] && args+=(--data "$data")
    [[ -n $engine ]] && args+=(--binary "$engine")
    case ${COD2_SHADERS:-original} in
        original) ;;
        approximate) args+=(--approximate) ;;
        *) printf 'COD2_SHADERS is original or approximate, not %s\n' "$COD2_SHADERS" >&2; return 2 ;;
    esac
    lines=$(python3 "$game_window_tool" "${args[@]}") || return 1
    eval "$lines"
    printf 'Shaders: %s\n' "$(tr '\n' ' ' < "$output/shaders.txt")"
}

game_window_check() {
    python3 "$game_window_tool" check --output "$@"
}
