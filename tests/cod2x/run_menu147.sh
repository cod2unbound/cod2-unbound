#!/bin/sh
# The menu engine of CoD2x 1.4.7, with the game's whole menu code. Also with the switch
# off, where the game's own limits and messages must stand. Needs only clang.
set -eu
cd "$(dirname "$0")/../.."
work=$(mktemp -d "${TMPDIR:-/tmp}/cod2x-menu147.XXXXXX")
trap '/bin/rm -r "$work"' EXIT HUP INT TERM
sources="tests/cod2x/test_menu147.c src/PC/ui_mp/ui_shared_mp.c src/PC/ui/ui_shared_obj.c src/PC/ui/ui_utils.c
    src/PC/botlib/l_precomp.c src/PC/botlib/l_script.c src/PC/universal/dvar.c src/PC/universal/q_shared.c
    src/PC/universal/q_parse.c src/PC/universal/com_shared.c"
flags="-std=gnu11 -g -w -fwrapv -DCOD2_X64=1 -DCOD2_CODX=1 -Isrc/headers -Isrc
    -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer"
clang $flags $sources -o "$work/off"
"$work/off"
clang $flags -DCOD2_CODX_147=1 -DCL_Cod2xDataText=CL_RealDataText -c src/PC/client_mp/cl_cod2x_data147.c -o "$work/data.o"
clang $flags -DCOD2_CODX_147=1 $sources "$work/data.o" src/PC/ui_mp/ui_cod2x_menu.c src/PC/client_mp/cl_web_address.c -o "$work/on"
MENU_PROFILE="$work" "$work/on"
