#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
work=$(mktemp -d "$PWD/tests/cod2x/.run.XXXXXX")
trap 'rm -rf "$work"' EXIT HUP INT TERM
clang -std=c11 -Wall -Wextra -Werror -Wno-deprecated-declarations \
    -DCOD2_CODX=1 -Isrc/PC/qcommon tests/cod2x/test_cod2x.c \
    src/PC/qcommon/cod2x_identity.c src/PC/qcommon/cod2x_protocol.c \
    -framework IOKit -framework CoreFoundation -o "$work/test_cod2x"
"$work/test_cod2x"
clang -std=c11 -Wall -Wextra -Werror -Wno-deprecated-declarations \
    -DCOD2_CODX=1 -Itests/cod2x/fixtures -Isrc/PC/qcommon \
    tests/cod2x/test_runtime.c src/PC/qcommon/cod2x_runtime.c \
    src/PC/qcommon/cod2x_identity.c src/PC/qcommon/cod2x_protocol.c \
    -framework IOKit -framework CoreFoundation -o "$work/test_runtime"
"$work/test_runtime"
clang -std=c11 -Wall -Wextra -Werror -Isrc/win32 \
    tests/cod2x/test_win_freeze_watch.c -o "$work/test_win_freeze_watch"
"$work/test_win_freeze_watch"
clang -std=c11 -Wall -Wextra -Werror -ffp-contract=off \
    tests/cod2x/test_animation.c -o "$work/test_animation"
"$work/test_animation"
