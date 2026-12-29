#!/usr/bin/env bash
# Run in a private X11 or Wayland display. No game files are needed.
set -euo pipefail
cd "$(dirname "$0")/../.."
work=$(mktemp -d)
trap 'rm -r -- "$work"' EXIT
cc=${CC:-cc}
flags=(-std=gnu11 -D_GNU_SOURCE -D__cdecl= -D__stdcall= -DCOD2_X64=1
       -DCOD2_WIN32_D3D9=1 -DCOD2_LINUX_D3D9=1 -DCOD2_LINUX_CLIENT=1
       -ffunction-sections -fdata-sections -fcommon -I. -Isrc -Isrc/headers -Isrc/PC/speex
       "-I$(pkg-config --variable=includedir sdl2)")
read -ra libs <<< "$(pkg-config --libs sdl2)"
check_input() {
    echo "Testing $1"
    shift
    "$cc" "${flags[@]}" -DSDL_PeepEvents=Input_PeepEvents -DSDL_GetWindowFlags=Input_GetWindowFlags \
        -DSDL_GetClipboardText=Input_GetClipboardText -DSDL_SetRelativeMouseMode=Input_SetRelativeMouseMode \
        -c src/unix/linux_input.c -o "$work/events.o"
    "$cc" "${flags[@]}" tests/linux/input.c src/PC/cgame_mp/cg_newDraw_mp.c src/Mac/Main/mac_main.c src/platform/linux_rawmouse.c \
        "$@" "$work/events.o" -Wl,--gc-sections "${libs[@]}" -ldl -o "$work/input"
    timeout 20s "$work/input"
    timeout 20s "$work/input" --denied
    timeout 20s "$work/input" --cached
}
check_input 'Original 1.3'
# export-begin: codx
flags+=(-DCOD2_CODX=1)
check_input 'CoD2x' src/platform/cod2x_native_mouse.c
# export-end
