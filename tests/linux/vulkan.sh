#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
prefix=${COD2_PREFIX:?Set COD2_PREFIX to the client SDK directory}
work=$(mktemp -d "${TMPDIR:-/tmp}/cod2-vulkan.XXXXXXXX")
trap 'rm -r -- "$work"' EXIT
"${CC:-gcc-14}" -std=gnu11 -Wall -Wextra -Werror -Wundef -I"$root/src" -isystem "$prefix/include" \
    -ffunction-sections -Wl,--gc-sections "$root/tests/linux/vulkan.c" -o "$work/vulkan"
"$work/vulkan"
# A late failure after the Vulkan probe must not escape through the C interface.
cat > "$work/throw.cpp" <<'CPP'
#include <cstdint>
#include <d3d9.h>
extern "C" IDirect3D9 *LinuxDXVK_Create() noexcept;
extern "C" IDirect3D9 *WINAPI Direct3DCreate9(UINT) { throw 42; }
int main() { return LinuxDXVK_Create() != nullptr; }
CPP
"${CXX:-g++-14}" -std=c++17 -isystem "$prefix/include/dxvk" \
    "$root/src/platform/linux_dxvk.cpp" "$work/throw.cpp" -o "$work/throw"
"$work/throw"
echo 'PASS: Direct3DCreate9 exception returned a null interface'
