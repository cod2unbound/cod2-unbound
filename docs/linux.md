# Building the Linux game

The optional x86-64 client uses SDL for its window, sound and input. DXVK Native
presents the game's Direct3D 9 frames through Vulkan. The [dedicated server](server.md)
builds independently and requires none of these libraries.

The client checks for a 64-bit Vulkan loader and a graphics driver supporting
Vulkan 1.3 or later before starting DXVK. The version alone does not establish
device compatibility. If startup reports an older driver, check the device
API version with `vulkaninfo --summary` and update the driver for that GPU.

## Local build inputs

Use a Linux x86-64 build environment with GCC and G++ 14, CMake, Ninja, GNU make,
Bison, Flex, pkg-config, Perl with JSON, Python 3 and the development files for zlib,
curl, OpenGL, X11, Wayland, Vulkan, ALSA, PulseAudio and PipeWire. The compatibility
library and DXVK must use the same SDL 3 runtime.

Place these files in one directory. The [build script](../scripts/build-linux-client-deps.sh)
checks each SHA-256 before extraction and does not fetch files.

| Component | Archive |
| --- | --- |
| [SDL](https://www.libsdl.org/release/SDL3-3.4.10.tar.gz) | `SDL3-3.4.10.tar.gz` |
| [SDL 2 compatibility](https://www.libsdl.org/release/sdl2-compat-2.32.72.tar.gz) | `sdl2-compat-2.32.72.tar.gz` |
| [vkd3d](https://dl.winehq.org/vkd3d/source/vkd3d-2.1.tar.xz) | `vkd3d-2.1.tar.xz` |
| [Vulkan headers](https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/vulkan-sdk-1.4.363.0.tar.gz) | `Vulkan-Headers-vulkan-sdk-1.4.363.0.tar.gz` |
| [SPIR-V headers](https://github.com/KhronosGroup/SPIRV-Headers/archive/refs/tags/vulkan-sdk-1.4.363.0.tar.gz) | `SPIRV-Headers-vulkan-sdk-1.4.363.0.tar.gz` |
| [DXVK Native](https://github.com/doitsujin/dxvk/releases/download/v3.1.1/dxvk-native-3.1.1-steamrt-sniper.tar.gz) | `dxvk-native-3.1.1-steamrt-sniper.tar.gz` |

From the repository root, choose a fresh writable installation directory with
no spaces. Use separate build directories for the two editions.

```sh
export CC=gcc-14 CXX=g++-14
export CMAKE_PREFIX_PATH="$HOME/cod2-client-sdk"
bash scripts/build-linux-client-deps.sh /path/to/archives "$CMAKE_PREFIX_PATH"
(cd "$CMAKE_PREFIX_PATH" && sha256sum --strict -c installed.sha256)
export LD_LIBRARY_PATH="$CMAKE_PREFIX_PATH/lib"
cmake -G Ninja -S . -B build/linux-plain -DCOD2_X64=ON -DCOD2_LINUX_CLIENT=ON
cmake -G Ninja -S . -B build/linux-codx -DCOD2_X64=ON -DCOD2_LINUX_CLIENT=ON \
    -DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1
for edition in plain codx; do
    cmake --build "build/linux-$edition" --parallel 3 --target cod2_linux cod2_lnxded
done
```

## Local smoke test

Run inside an isolated Linux environment with only loopback networking, an
X server, a Vulkan driver and a read-only copy of the licensed stock archives
under `main/`. Use a fresh private output directory outside the data folder.
The example uses a virtual X server and silent audio.

```sh
dir=build/linux-plain
SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy \
    xvfb-run -a -s '-screen 0 1280x720x24 -nolisten tcp' \
    python3 -B tests/linux/client.py "$dir/cod2_linux" "$dir/cod2_lnxded" \
        --data /path/to/game --output /path/to/new-results
```

The test creates disposable profiles, captures the menu and a local map,
then checks the dedicated server's reply on loopback before connecting.
It requires a snapshot, an active player on the server and clean shutdowns.
Inspect the three screenshots separately for visual correctness. Keep the
screenshots, logs and profiles private. The CoD2x version requires access to
hardware information that can be unavailable in a container.

## Checking graphics, input and sound

Use the SDK prefix and build directories from above. Install the virtual display
and audio test tools in a disposable Linux environment. The controller check
requires a guest without physical input devices. The audio check starts its
own PulseAudio server with a virtual sink and a monitor source. It neither
selects a microphone nor plays through the desktop's default device.

```sh
export COD2_PREFIX="$CMAKE_PREFIX_PATH"
export PKG_CONFIG_PATH="$COD2_PREFIX/lib/pkgconfig"
export DXVK_CONFIG="dxvk.numCompilerThreads = 2"
bash tests/linux/gamepad.sh
for test in gamma input; do
    xvfb-run -a -s '-screen 0 1280x720x24 -noreset -nolisten tcp' \
        bash "tests/linux/$test.sh"
done
for edition in plain codx; do
    db="build/linux-$edition/compile_commands.json"
    python3 -B tests/linux/vertex_colors.py --compile-db "$db" --output "build/linux-$edition/colors"
    python3 -B tests/linux/frame_cap.py --compile-db "$db" --output "build/linux-$edition/timing"
    python3 -IB tests/linux/audio.py --compile-db "$db" --driver dummy
    python3 -IB tests/linux/audio.py --compile-db "$db" --driver pulseaudio
done
```

The timing test measures the frame loop without rendering. Its wake times
describe the current machine. The gamma test sends all 256 channel values
through the presentation pass and reads them back before and after a device
reset. The input test injects SDL events, including four-byte text, synthetic
paste data, wheel movement and a change of focus. To repeat the two display
tests on Wayland, start a private compositor, set both `SDL_VIDEO_DRIVER`
and `SDL_VIDEODRIVER` to `wayland` and run the same scripts directly.

The window check needs the same isolated game data as the smoke test. It
runs a single client through two video restarts, checking the SDL mode and
dimensions after each change. Use a private 1280×720 X11 session with
xdotool and a window manager that supports fullscreen requests. A bare Xvfb
display may leave the game in windowed mode.

```sh
SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy \
    python3 -B tests/linux/window.py build/linux-plain/cod2_linux \
        --driver x11 --data /path/to/game --output /path/to/new-window-results
```

For Wayland, use `--driver wayland` and supply the compositor's logical size
with `--desktop` and its integer scale with `--scale`. Use a new output
directory each time. Verify exclusive fullscreen, hotplug with physical
devices, sound quality and desktop scaling on the target machine as well.
