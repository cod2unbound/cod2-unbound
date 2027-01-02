#!/usr/bin/env bash
# Run in a Linux desktop session or under xvfb-run. Use the caller's Vulkan driver.
set -euo pipefail
umask 077
ulimit -c 0
root=$(cd "$(dirname "$0")/../.." && pwd)
prefix=${COD2_PREFIX:?Set COD2_PREFIX to the client SDK directory}
dxvk=${DXVK_PREFIX:-$prefix}
work=$(mktemp -d "${TMPDIR:-/tmp}/cod2-gamma.XXXXXXXX")
cd "$work"
work=$PWD
trap 'rm -r -- "$work"' EXIT
export TMPDIR="$PWD" XDG_CACHE_HOME="$PWD/cache" DXVK_LOG_PATH="$PWD"
export DXVK_WSI_DRIVER=SDL3 DXVK_STATE_CACHE=0
export LD_LIBRARY_PATH="$prefix/lib:$dxvk/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
includes=(-I"$root/src" -I"$prefix/include" -isystem "$dxvk/include/dxvk")
"${CC:-gcc-14}" -std=gnu11 -O2 -DCOD2_LINUX_D3D9=1 -DCOD2_WIN32_D3D9=1 "${includes[@]}" \
    -ffunction-sections -c "$root/src/platform/linux_d3d9.c" "$root/src/platform/linux_gamma.c" "$root/src/platform/d3d9_shader_readback.c"
"${CXX:-g++-14}" -std=c++17 -O2 -Wall -Wextra "${includes[@]}" "$root/tests/linux/gamma.cpp" \
    -Wl,--gc-sections linux_d3d9.o linux_gamma.o d3d9_shader_readback.o -L"$prefix/lib" -L"$dxvk/lib" \
    -lSDL2 -l:libdxvk_d3d9.so.0 -lvkd3d-shader -o gamma
./gamma
# export-begin: app
# Exercise the CoD2x spectator mask on the same display and Vulkan driver.
"${CC:-gcc-14}" -std=gnu99 -O2 -ffunction-sections -DCOD2_CODX=1 -DCOD2_CODX_147=1 -DCOD2_X64=1 \
    -DCOD2_LINUX_CLIENT=1 -DCOD2_LINUX_D3D9=1 -DCOD2_WIN32_D3D9=1 -D__cdecl= -D__stdcall= \
    -I"$root/src" -I"$root/src/headers" -I"$root" -c "$root/tests/cod2x/xray_device147.c" \
    "$root/src/PC/gfx_d3d/r_cod2x_xray.c"
"${CXX:-g++-14}" -std=c++17 -O2 -Wall -Wextra "${includes[@]}" "$root/tests/cod2x/xray_device147.cpp" \
    -Wl,--gc-sections linux_d3d9.o d3d9_shader_readback.o xray_device147.o r_cod2x_xray.o \
    -L"$prefix/lib" -L"$dxvk/lib" -lSDL2 -l:libdxvk_d3d9.so.0 -lvkd3d-shader -o xray
./xray
# export-end
