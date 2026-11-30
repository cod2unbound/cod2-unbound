# Shared by Bash and POSIX sh game-data checks.
require_game_archives() (
    if [ -d "$1" ] && { [ ! -r "$1" ] || [ ! -x "$1" ]; }; then
        printf 'Cannot read game data: %s\n' "$1" >&2
        return 1
    fi
    for game_archive in "$1"/*.iwd; do
        if [ -f "$game_archive" ]; then return 0; fi
    done
    printf 'SKIP: no game data\n'
    return 77
)
