#!/bin/sh
# Drive the real server browser with controlled replies. No network or windows.
set -eu
root=$(CDPATH='' cd -- "$(dirname "$0")/../.." && pwd)
scratch=$(mktemp -d "${TMPDIR:-/tmp}/cod2-server-refresh.XXXXXX")
trap 'rm -rf "$scratch"' EXIT INT TERM
# macOS ends TMPDIR in a slash and reaches it through a link. The tests compare whole paths.
scratch=$(CDPATH='' cd -- "$scratch" && pwd)
mkdir "$scratch/home"
taskpolicy -b nice -n 19 bash "$root/scripts/build-launcher.sh" "$scratch" --server-refresh-test
HOME="$scratch/home" CFFIXED_USER_HOME="$scratch/home" COD2_SETUP_NONINTERACTIVE=1 \
    COD2_SETUP_GAME_DIR="$scratch/no-game-data" "$scratch/LauncherServerRefreshTests"
