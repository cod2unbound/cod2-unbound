#!/bin/sh
# Menu files with mistakes, through the game's whole menu code. Needs only clang.
# run_menufiles.sh [original|codx]: one edition, or both without a name.
set -eu
cd "$(dirname "$0")/../../.."
work=$(mktemp -d "${TMPDIR:-/tmp}/cod2-menufiles.XXXXXX")
trap '/bin/rm -r "$work"' EXIT HUP INT TERM
sources="tests/lp64/ui/menufiles.c src/PC/ui_mp/ui_shared_mp.c src/PC/ui/ui_shared_obj.c src/PC/ui/ui_utils.c
    src/PC/botlib/l_precomp.c src/PC/botlib/l_script.c src/PC/universal/dvar.c src/PC/universal/q_shared.c
    src/PC/universal/q_parse.c src/PC/universal/com_shared.c
    src/PC/qcommon/cmd.c src/PC/client_mp/cl_input.c tests/lp64/ui/menu_client.c
    src/PC/qcommon/msg_mp.c src/PC/qcommon/huffman.c"
# A pattern in every variable that is not set makes reading one show.
flags="-std=gnu11 -g -w -fwrapv -ftrivial-auto-var-init=pattern -DCOD2_X64=1 -Isrc/headers -Isrc
    -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer"
case $(uname -s) in
    Darwin) strip=-Wl,-dead_strip ;;
    *) strip="-ffunction-sections -fdata-sections -Wl,--gc-sections" ;;
esac
editions=original
# export-begin: codx
editions="$editions codx"
# export-end
for edition in ${1:-$editions}; do
    case $edition in
    # export-begin: codx
    codx) feature="-DCOD2_CODX=1 src/PC/qcommon/cod2x_policy.c" ;;
    # export-end
    *) feature= ;;
    esac
    # shellcheck disable=SC2086
    clang $flags $feature $sources $strip -lm -o "$work/menufiles"
    "$work/menufiles"
done
