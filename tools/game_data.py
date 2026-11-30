"""Common exit result for checks that need the player's game archives."""

import stat


def skip_no_game_data():
    print("SKIP: no game data", flush=True)
    raise SystemExit(77)


def require_archives(main, pattern="*.iwd"):
    """Return the available archives without turning access errors into skips."""
    try:
        entries = list(main.expanduser().iterdir())
    except (FileNotFoundError, NotADirectoryError):
        skip_no_game_data()
    archives = []
    for path in entries:
        if path.match(pattern):
            try:
                if stat.S_ISREG(path.stat().st_mode):
                    archives.append(path)
            except FileNotFoundError:
                pass  # A broken symlink supplies no archive.
    if not archives:
        skip_no_game_data()
    return sorted(archives)
