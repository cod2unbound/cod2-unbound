#!/bin/bash
# Linux x86-64 client SDK. Run offline with a directory of local archives
# and a new install prefix. The default DXVK Native release is 3.1.1.
# Use the prefix as CMAKE_PREFIX_PATH and its lib directory as LD_LIBRARY_PATH.
# Requires GCC/G++ 14, CMake, Ninja, GNU make, bison, flex, pkg-config, Perl
# with JSON, Python 3 and the SDL development dependencies for X11, Wayland,
# Vulkan, ALSA, PulseAudio and PipeWire. No display or audio device is needed.
set -euo pipefail

if (( $# < 2 || $# > 3 )); then
    echo "Usage: $0 ARCHIVE_DIR NEW_PREFIX [3.1.1|2.7.1]" >&2
    exit 2
fi
if [[ $(uname -sm) != "Linux x86_64" ]]; then
    echo "This build requires x86-64 Linux." >&2
    exit 1
fi
export LC_ALL=C TZ=UTC SOURCE_DATE_EPOCH=1704067200
export CC=/usr/bin/gcc-14 CXX=/usr/bin/g++-14
unset MAKEFLAGS MFLAGS CMAKE_PREFIX_PATH LD_LIBRARY_PATH PKG_CONFIG_PATH
jobs=${COD2_BUILD_JOBS:-3}
if [[ ! $jobs =~ ^[1-9][0-9]*$ ]]; then
    echo "COD2_BUILD_JOBS must be a positive integer." >&2
    exit 2
fi
archives=$(cd -- "$1" && pwd -P)
prefix=$(realpath -m -- "$2")
if [[ -e $prefix || -L $2 || $prefix == *[[:space:]:]* ]]; then
    echo "Choose a new prefix without spaces or colons." >&2
    exit 2
fi

dxvk=${3:-3.1.1}
case $dxvk in
    3.1.1)
        archive_sha=506fa1ea5bb6ce9a89e11436f7ab5191bc0196e8a577e0cf0b16a45bbc9991b7
        library_sha=2496ac21c894c0ce80ad29ad72cce7190d0cbfa6fe5bae3927edc7f7884cc272
        suffix=30101 ;;
    2.7.1)
        archive_sha=bf0ebbc4bcdee52811b084abbedba51ccaaa304810ec633b76554e91957d2e20
        library_sha=db8e33b252624e22cc47113261bedc872c528fe331ddaaa83b2f790d762e9221
        suffix=20701 ;;
    *) echo "Unsupported DXVK Native version: $dxvk" >&2; exit 2 ;;
esac
archive=dxvk-native-$dxvk-steamrt-sniper.tar.gz
library=libdxvk_d3d9.so.0.$suffix

work=$(mktemp -d /tmp/cod2-client-deps.XXXXXXXX)
trap 'rm -r -- "$work"' EXIT
cd "$work"
# Verify a private copy of every input before extracting any of them.
# Source pins match build-sdl.sh and build-vkd3d.sh. Linux uses system
# make and bison. The native SDK supplies the unmodified x86-64 D3D9 library.
cat > archives.sha256 <<'SUMS'
12b34280415ec8418c864408b93d008a20a6530687ee613d60bfbd20411f2785  SDL3-3.4.10.tar.gz
a14d2f78dad8e83ef1039b6534ace4d14f11f5b11d023af989affd70ac1bb35e  sdl2-compat-2.32.72.tar.gz
7510146aff2adfb4ae07ab890701a607e5ff7c66e57100cfc9f630ec92eeda6a  vkd3d-2.1.tar.xz
4a078be12bef21cfebc09d878b77a63cff9d68f899254a0b00d0e37ef73e7f7e  Vulkan-Headers-vulkan-sdk-1.4.363.0.tar.gz
5b3a0d099f5c7649e29c0938476c462e71d66ad89a0bde42fa1ba3eb476956c9  SPIRV-Headers-vulkan-sdk-1.4.363.0.tar.gz
SUMS
printf '%s  %s\n' "$archive_sha" "$archive" >> archives.sha256
while read -r _ name; do
    cp -- "$archives/$name" .
done < archives.sha256
sha256sum --strict -c archives.sha256
tar --no-same-owner -xf "$archive" usr/include/dxvk/ "usr/lib/$library"
printf '%s  usr/lib/%s\n' "$library_sha" "$library" | sha256sum --strict -c -
while read -r _ name; do
    if [[ $name != "$archive" ]]; then
        tar --no-same-owner -xf "$name"
    fi
done < archives.sha256

"$CC" --version
cmake --version
make --version
bison --version
flex --version
perl -MJSON -e1
mkdir -p -- "$(dirname -- "$prefix")"
mkdir -- "$prefix"
export CFLAGS="-ffile-prefix-map=$work=/build" CXXFLAGS="-ffile-prefix-map=$work=/build"
common=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix"
        -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_EXPORT_PACKAGE_REGISTRY=OFF
        -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF -DFETCHCONTENT_FULLY_DISCONNECTED=ON)
cmake -S SDL3-3.4.10 -B sdl3-build "${common[@]}" \
    -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TESTS=OFF -DSDL_TEST_LIBRARY=OFF \
    -DSDL_INSTALL=ON -DSDL_VIDEO=ON -DSDL_X11=ON -DSDL_WAYLAND=ON -DSDL_VULKAN=ON \
    -DSDL_AUDIO=ON -DSDL_ALSA=ON -DSDL_PULSEAUDIO=ON -DSDL_PIPEWIRE=ON
config=$(find sdl3-build -name SDL_build_config.h -print -quit)
test -s "$config"
grep -E '^#define SDL_VIDEO_VULKAN[[:space:]]+1' "$config"
cmake --build sdl3-build --parallel "$jobs"
cmake --install sdl3-build

export PKG_CONFIG_PATH="$prefix/lib/pkgconfig"
export LD_LIBRARY_PATH="$prefix/lib"
cmake -S sdl2-compat-2.32.72 -B sdl2-build "${common[@]}" \
    -DCMAKE_PREFIX_PATH="$prefix" -DSDL2COMPAT_TESTS=OFF -DSDL2COMPAT_INSTALL=ON
cmake --build sdl2-build --parallel "$jobs"
cmake --install sdl2-build

mkdir -p headers vkd3d-build "$prefix/licenses"
cp -R Vulkan-Headers-vulkan-sdk-1.4.363.0/include/{vulkan,vk_video} \
      SPIRV-Headers-vulkan-sdk-1.4.363.0/include/spirv headers/
(
    cd vkd3d-build
    "$work/vkd3d-2.1/configure" --prefix="$prefix" --disable-tests --disable-demos \
        --disable-doxygen-doc --disable-static BISON=/usr/bin/bison \
        SONAME_LIBVULKAN=libvulkan.so.1 CPPFLAGS="-I$work/headers" CFLAGS="-O2 $CFLAGS"
    make include/private/vkd3d_version.h
    make -j"$jobs" libvkd3d-shader.la
)
cp -L vkd3d-build/.libs/libvkd3d-shader.so.1 "$prefix/lib/"
ln -s libvkd3d-shader.so.1 "$prefix/lib/libvkd3d-shader.so"
cp vkd3d-2.1/include/{vkd3d_shader.h,vkd3d_types.h} "$prefix/include/"
# Keep the exact, verified shader library source with the SDK for redistribution.
cp vkd3d-2.1.tar.xz "$prefix/licenses/"
cp SDL3-3.4.10/LICENSE.txt "$prefix/licenses/SDL3-LICENSE.txt"
cp sdl2-compat-2.32.72/LICENSE.txt "$prefix/licenses/sdl2-compat-LICENSE.txt"
for name in COPYING LICENSE AUTHORS; do
    cp "vkd3d-2.1/$name" "$prefix/licenses/vkd3d-$name.txt"
done

# Only the D3D9 runtime, SDK headers and their MinGW notice are required.
cp -R usr/include/dxvk "$prefix/include/"
cp usr/include/dxvk/COPYING.MinGW-w64.txt "$prefix/licenses/"
install -m 755 "usr/lib/$library" "$prefix/lib/$library"
ln -s "$library" "$prefix/lib/libdxvk_d3d9.so.0"
ln -s libdxvk_d3d9.so.0 "$prefix/lib/libdxvk_d3d9.so"
cp archives.sha256 "$prefix/"
test -s "$prefix/lib/cmake/SDL2/SDL2Config.cmake"
test -s "$prefix/include/dxvk/d3d9.h"

# Enumerate compiled drivers without opening a display or an audio device.
pkg-config --modversion sdl3 sdl2
python3 -IB - "$prefix/lib" <<'PY'
import ctypes as c
from pathlib import Path
import sys
lib = Path(sys.argv[1])
dxvk = c.CDLL(str(lib / 'libdxvk_d3d9.so'))
getattr(dxvk, 'Direct3DCreate9')
sdl3 = c.CDLL(str(lib / 'libSDL3.so.0'))
sdl2 = c.CDLL(str(lib / 'libSDL2-2.0.so.0'))
for api in (sdl3, sdl2):
    getattr(api, 'SDL_Vulkan_CreateSurface')
    getattr(api, 'SDL_Vulkan_GetInstanceExtensions')
for kind, required in [('Video', {'x11', 'wayland'}), ('Audio', {'alsa', 'pulseaudio', 'pipewire'})]:
    count = getattr(sdl3, 'SDL_GetNum' + kind + 'Drivers')()
    driver = getattr(sdl3, 'SDL_Get' + kind + 'Driver')
    driver.argtypes = [c.c_int]
    driver.restype = c.c_char_p
    available = {driver(i).decode() for i in range(count)}
    print(kind, sorted(available))
    if required - available:
        raise SystemExit('Missing SDL drivers ' + str(sorted(required - available)))
PY

# Exercise the exact HLSL to D3D9 bytecode API used by the source tree.
cat > probe.c <<'C'
#include <stdio.h>
#include <stdint.h>
#include <SDL2/SDL.h>
#include <vkd3d_shader.h>
int main(void)
{
    SDL_version version;
    SDL_GetVersion(&version);
    printf("SDL compatibility library %u.%u.%u\n", version.major, version.minor, version.patch);
    if (version.major != 2) return 1;
    const char shader[] = "float4 main() : COLOR0 { return float4(1,0,0,1); }";
    struct vkd3d_shader_hlsl_source_info hlsl = {
        .type = VKD3D_SHADER_STRUCTURE_TYPE_HLSL_SOURCE_INFO, .entry_point = "main", .profile = "ps_2_0"
    };
    struct vkd3d_shader_compile_info info = {
        .type = VKD3D_SHADER_STRUCTURE_TYPE_COMPILE_INFO, .next = &hlsl,
        .source = {shader, sizeof(shader) - 1}, .source_type = VKD3D_SHADER_SOURCE_HLSL,
        .target_type = VKD3D_SHADER_TARGET_D3D_BYTECODE, .log_level = VKD3D_SHADER_LOG_ERROR
    };
    struct vkd3d_shader_code code = {0};
    char *messages = NULL;
    int result = vkd3d_shader_compile(&info, &code, &messages);
    if (messages) fputs(messages, stderr);
    vkd3d_shader_free_messages(messages);
    if (result != VKD3D_OK || code.size < 8 || *(const uint32_t *)code.code != 0xffff0200u)
        return 2;
    printf("ps_2_0 bytecode %zu bytes\n", code.size);
    vkd3d_shader_free_shader_code(&code);
    return 0;
}
C
"$CC" -std=gnu11 -I"$prefix/include" probe.c -L"$prefix/lib" -lSDL2 -lvkd3d-shader -o probe
./probe
cd "$prefix"
sha256sum lib/libSDL3.so.0 lib/libSDL2-2.0.so.0 lib/libvkd3d-shader.so.1 \
    lib/libdxvk_d3d9.so.0 licenses/*.txt licenses/vkd3d-2.1.tar.xz | tee installed.sha256
echo "Linux client dependencies ready in $prefix (DXVK Native $dxvk)"
