#!/bin/bash
# Stands in for the game binary when tools/parity/record.py runs a Windows build under Wine:
#   COD2_EXE=/path/to/cod2_win32_ded.exe tools/parity/record.py --binary tools/windows/wine-binary.sh ...
# record.py passes literal quotes around paths, which Wine would escape. Drop them.
# A CoD2x build asks CoD2x's services at every start.
# shellcheck source=/dev/null
. "$(dirname "$0")/../cod2x/standin_env.sh"
export WINEDEBUG="${WINEDEBUG:--all}" WINEDLLOVERRIDES="mscoree,mshtml="
args=()
previous=
for arg in "$@"; do
    arg="${arg#\"}"
    arg="${arg%\"}"
    if [[ $previous == fs_homepath && $arg == "$WINEPREFIX/drive_c/"* ]]; then
        arg="${arg#"$WINEPREFIX/drive_c"}"
        arg="C:${arg//\//\\}"
    fi
    args+=("$arg")
    previous="$arg"
done
if [[ ${COD2_WINE_HEADLESS_CHECK:-0} == 1 ]]; then
    args=(+set developer 0 "${args[@]}")
fi
exec wine "$COD2_EXE" "${args[@]}"
