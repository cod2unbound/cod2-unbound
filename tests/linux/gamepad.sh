#!/usr/bin/env bash
# Run in a private Linux guest with no host input devices or game files.
set -euo pipefail
cd "$(dirname "$0")/../.."
if compgen -G '/dev/input/*' >/dev/null || compgen -G '/dev/hidraw*' >/dev/null; then
    echo "Use a guest without physical input devices." >&2
    exit 1
fi
work=$(mktemp -d)
trap 'rm -r -- "$work"' EXIT
cc=${CC:-cc}
flags=(-std=gnu11 -D_GNU_SOURCE -D__cdecl= -D__stdcall= -DCOD2_X64=1
       -DCOD2_WIN32_D3D9=1 -DCOD2_LINUX_D3D9=1 -DCOD2_LINUX_CLIENT=1
       -DCOD2_FEATURE_GAMEPAD=1 -DCOD2_FEATURE_RUMBLE=0
       -I. -Isrc -Isrc/headers -Isrc/PC/speex "-I$(pkg-config --variable=includedir sdl2)")
read -ra libs <<< "$(pkg-config --libs sdl2)"
export HOME="$work" SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_JOYSTICK_HIDAPI=0
check_gamepad() {
    echo "Testing $1"
    "$cc" "${flags[@]}" -DSDL_GetWindowFlags=Pad_WindowFlags src/PC/client_mp/cl_gamepad.c \
        tests/linux/gamepad.c "${libs[@]}" -lm -o "$work/gamepad"
    timeout 20s "$work/gamepad"
}
check_gamepad 'Original 1.3'
# export-begin: codx
flags+=(-DCOD2_CODX=1)
check_gamepad 'CoD2x'
# export-end
