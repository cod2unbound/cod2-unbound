# Building CoD2 Unbound for Linux

The x86-64 build produces a launcher archive, an AppImage, a Flatpak bundle,
an optional Ubuntu package and a separate
[dedicated server archive](../scripts/linux/server/BUILD.md).
Each includes Original 1.3 and CoD2x. The desktop packages also contain both
servers for Hosting, the GTK 3 launcher with its .NET runtime, and the
recording and map readers shared by both editions. Game files and user settings
stay outside the build. See the [desktop guide](../scripts/linux/README.md)
and [server guide](../scripts/linux/server/README.md) for running the packages.

The client uses SDL for its window, sound and input. DXVK Native presents
Direct3D 9 frames through Vulkan. The client checks for a 64-bit loader and
Vulkan 1.3 or later with descriptor indexing. It checks each adapter until
it finds a match. DXVK then filters and ranks the devices. Check
the adapter and driver with `vulkaninfo --summary` and use the full
`vulkaninfo` output for features. See [older graphics chips](linux-graphics.md).

For a first run on a PC or Steam Deck, use the [20-minute checklist](linux-quick-check.md).

## Prepare the offline build

Use a clean checkout and a fresh Linux x86-64 build environment. The examples
use Bash from the repository root, an ordinary user and local inputs. Keep
the same shell for all the build steps. Use the same source revision, source
and build paths, tool versions, system packages and timestamp for repeat
builds. Record the output hashes before comparing runs.

- The native tools are GCC and G++ 14 at `/usr/bin/gcc-14` and
  `/usr/bin/g++-14`, CMake, Ninja, GNU make, Bison, Flex, pkg-config, Perl
  with JSON, Python 3, Git, GNU tar, gzip and xz. Include development files
  for zlib, libcurl, OpenGL, X11, Wayland, Vulkan, ALSA, PulseAudio and
  PipeWire. Use shared system zlib and libcurl.
- The launcher uses the Linux .NET SDK **10.0.404** pinned by
  [global.json](../dotnet/global.json). The SDK and the packaged runtime
  have different version numbers. The [launcher checks](../dotnet/test.sh)
  also pin the SDK image by digest. The repository includes the artwork,
  fonts, catalogues and project lock files.
- Packaging needs GNU binutils, coreutils, findutils, grep, sed, awk and
  `desktop-file-validate` from desktop-file-utils. The format-specific
  tools used here are squashfs-tools 4.6.1 with zstd and Flatpak 1.14.6.
  The Flatpak build uses a C compiler, pkg-config and GLib development
  headers to set the unsigned bundle’s timestamp to the commit time
  before hashing it. The inspection example also uses the OSTree CLI.

Prepare the following inputs before disabling network access. The commands
below assume `inputs/archives`, `inputs/feed` and `inputs/runtime-x86_64`
under a local directory of your choice. Keep the inputs outside the source
and output directories.

### Native archives

Place these six files in `archives/`. The [SDK script](../scripts/build-linux-client-deps.sh)
checks the SHA-256 of every archive and of the extracted DXVK library.
The desktop packages require the unmodified DXVK Native 3.1.1 library.
SDL 2 compatibility and DXVK use the same SDL 3 runtime.

| Component | Archive |
| --- | --- |
| [SDL](https://www.libsdl.org/release/SDL3-3.4.10.tar.gz) | `SDL3-3.4.10.tar.gz` |
| [SDL 2 compatibility](https://www.libsdl.org/release/sdl2-compat-2.32.72.tar.gz) | `sdl2-compat-2.32.72.tar.gz` |
| [vkd3d](https://dl.winehq.org/vkd3d/source/vkd3d-2.1.tar.xz) | `vkd3d-2.1.tar.xz` |
| [Vulkan headers](https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/vulkan-sdk-1.4.363.0.tar.gz) | `Vulkan-Headers-vulkan-sdk-1.4.363.0.tar.gz` |
| [SPIR-V headers](https://github.com/KhronosGroup/SPIRV-Headers/archive/refs/tags/vulkan-sdk-1.4.363.0.tar.gz) | `SPIRV-Headers-vulkan-sdk-1.4.363.0.tar.gz` |
| [DXVK Native](https://github.com/doitsujin/dxvk/releases/download/v3.1.1/dxvk-native-3.1.1-steamrt-sniper.tar.gz) | `dxvk-native-3.1.1-steamrt-sniper.tar.gz` |

### Launcher feed and AppImage runtime

Put these four files directly in `feed/`. The [launcher script](../scripts/linux/launcher.sh)
checks their SHA-256 values before restore. The DXVK license is a separate
file from the header notices in the native archive.

| Source | Local file |
| --- | --- |
| [NuGet runtime](https://api.nuget.org/v3-flatcontainer/microsoft.netcore.app.runtime.linux-x64/10.0.15/microsoft.netcore.app.runtime.linux-x64.10.0.15.nupkg) | `microsoft.netcore.app.runtime.linux-x64.10.0.15.nupkg` |
| [NuGet app host](https://api.nuget.org/v3-flatcontainer/microsoft.netcore.app.host.linux-x64/10.0.15/microsoft.netcore.app.host.linux-x64.10.0.15.nupkg) | `microsoft.netcore.app.host.linux-x64.10.0.15.nupkg` |
| [Bouncy Castle](https://api.nuget.org/v3-flatcontainer/bouncycastle.cryptography/2.7.0/bouncycastle.cryptography.2.7.0.nupkg) | `bouncycastle.cryptography.2.7.0.nupkg` |
| [DXVK v3.1.1 license](https://raw.githubusercontent.com/doitsujin/dxvk/v3.1.1/LICENSE) | `dxvk-3.1.1-LICENSE.txt` |

For AppImage, place the static [type 2 runtime](https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64)
at `inputs/runtime-x86_64`. The continuous release can change. The
[image script](../scripts/linux/appimage.sh) requires asset 657374641 at
revision `fedfad51acc2860b2916a1eef32ba4a500ff31ef`, 944,632 bytes,
SHA-256 `617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46`.
Keep the matching file with the build inputs.

## Build the native programs

Choose an output path without spaces or colons. Use new paths for the
output and both CMake builds. The SDK script uses its fixed timestamp of
1704067200. The game and packagers below use the source commit time.
If building from a full source snapshot without Git metadata, supply
the matching revision and Unix timestamp directly.

```bash
set -euo pipefail
umask 022
inputs=/path/to/inputs
out="$PWD/output/linux-0.7.0"
version=0.7.0
revision=$(git rev-parse --short=8 HEAD)
SOURCE_DATE_EPOCH=$(git log -1 --format=%ct)
export SOURCE_DATE_EPOCH TZ=UTC LC_ALL=C
mkdir -p "$PWD/output"
mkdir "$out"
sdk="$out/client-sdk"
bash scripts/build-linux-client-deps.sh "$inputs/archives" "$sdk" 3.1.1
(cd "$sdk" && sha256sum --strict -c installed.sha256)

export CC=gcc-14 CXX=g++-14 CMAKE_PREFIX_PATH="$sdk"
export PKG_CONFIG_PATH="$sdk/lib/pkgconfig" LD_LIBRARY_PATH="$sdk/lib"
for edition in plain codx; do
    flags=
    if [[ $edition == codx ]]; then flags=-DCOD2_CODX=1; fi
    dir="build/linux-$edition"
    test ! -e "$dir"
    cmake -G Ninja -S . -B "$dir" \
        -DCOD2_X64=ON -DCOD2_LINUX_CLIENT=ON -DCOD2_FEATURE_CFLAGS="$flags" \
        -DCMAKE_SKIP_RPATH=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
        -DCOD2_GIT_HASH="$revision" -DSDL2_DIR="$sdk/lib/cmake/SDL2" \
        -DCOD2_DXVK_D3D9="$sdk/lib/libdxvk_d3d9.so" \
        -DCOD2_DXVK_INCLUDE="$sdk/include/dxvk" \
        -DCOD2_VKD3D_SHADER="$sdk/lib/libvkd3d-shader.so" \
        -DCOD2_VKD3D_INCLUDE="$sdk/include"
    cmake --build "$dir" --parallel 3 --target cod2_linux cod2_lnxded
done
cmake --build build/linux-plain --parallel 3 --target cod2_demofacts cod2_mapplan
test -x build/linux-plain/demofacts
test -x build/linux-plain/mapplan
```

The build-tree executables use `LD_LIBRARY_PATH` to find the client SDK.
The package scripts reject native executables containing `RPATH` or
`RUNPATH`. The recording and map readers build as `demofacts` and
`mapplan` at the top of the Original build directory. For a server-only
build omit the client SDK and client flags, build `cod2_lnxded` twice with
the same edition flags, then follow the [server packaging instructions](../scripts/linux/server/BUILD.md).

## Publish the launcher and assemble the packages

Use the full checkout so the launcher can copy its shared resources and
notices. The script checks the portable lock files in a temporary copy,
restores for `linux-x64` from the local feed, then publishes a self-contained
Release build with .NET 10.0.15. Keep its output directory dedicated to this
build. The package script copies its runtime files and assets by extension.

```bash
unset LD_LIBRARY_PATH
export DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_GENERATE_ASPNET_CERTIFICATE=false DOTNET_NOLOGO=1
(cd dotnet && test "$(dotnet --version)" = 10.0.404)
bash scripts/linux/launcher.sh "$inputs/feed" "$sdk/licenses" "$out/launcher"

plain=build/linux-plain
codx=build/linux-codx
bash scripts/linux/server/package.sh "$version" "$plain/cod2_lnxded" \
    "$codx/cod2_lnxded" "$out/dedicated"
bash scripts/linux/package.sh "$version" "$out/launcher" "$sdk" \
    "$plain" "$codx" "$out/client"
stem="CoD2-Unbound-$version-linux-x86_64"
stage="$out/client/$stem"
bash scripts/linux/appimage.sh "$stage" "$version" "$out/formats" "$inputs/runtime-x86_64"
bash scripts/linux/flatpak.sh "$stage" "$version" "$out/formats"
```

For Ubuntu 24.04 amd64, use `dpkg-deb` from that distribution. Set
`DEB_MAINTAINER` to the package maintainer's name and email in
`Name <email>` format before running the optional step.

```bash
bash scripts/linux/deb.sh "$stage" "$version" "$out/formats"
```

The [client packager](../scripts/linux/package.sh) leaves the staged
installation beside its archive.
Keep that tree unchanged for the format scripts. The entry point
`bin/cod2-unbound` sets up the packaged libraries for the launcher,
display probe and games.

| Output relative to `$out` | Contents |
| --- | --- |
| `client/CoD2-Unbound-0.7.0-linux-x86_64.tar.gz` | Complete desktop tree with optional per-user integration scripts |
| `dedicated/CoD2-Unbound-0.7.0-linux-x86_64-server.tar.gz` | Two headless servers, sample config, dependency list and notices |
| `formats/CoD2-Unbound-0.7.0-x86_64.AppImage` | Static runtime, AppRun and compressed desktop tree |
| `formats/CoD2-Unbound-0.7.0-x86_64.flatpak` | Unsigned single-file bundle for `com.cod2unbound.App`, stable branch |
| `formats/cod2-unbound_0.7.0_amd64.deb` | Optional unsigned Ubuntu 24.04 desktop package |

Each file has a matching `.sha256` file. No signing or upload occurs.
The [Flatpak script](../scripts/linux/flatpak.sh) exports without an installed
SDK, runtime or remote. It targets `org.gnome.Platform/x86_64/50` for
execution. Use the normal sandboxed icon check on a desktop. In an
already isolated offline build container that cannot create nested user
namespaces, set `COD2_ISOLATED_ICON_CHECK=1` for this script only. That
mode checks the three exact icon hashes before running the export check
without its nested sandbox. It leaves application permissions unchanged.

## Check the packages

Run the following with the same shell variables in a private Linux
environment. The checks use each package’s own libraries. Verify the
archive checksums before extracting and keep results outside the payloads.

```bash
for folder in client dedicated formats; do
    (cd "$out/$folder" && sha256sum --strict -c ./*.sha256)
done
check="$out/check"
mkdir -m 700 "$check"
tar -xzf "$out/client/$stem.tar.gz" -C "$check"
tar -xzf "$out/dedicated/$stem-server.tar.gz" -C "$check"
(cd "$check/$stem-server" && sha256sum --strict -c SHA256SUMS)
kit="$check/$stem"
app="$kit/lib/cod2-unbound"
cmp "$inputs/archives/vkd3d-2.1.tar.xz" "$app/notices/vkd3d-2.1.tar.xz"
cmp scripts/build-linux-client-deps.sh "$app/notices/build-linux-client-deps.sh"
cmp scripts/linux/engine-notices.txt "$app/notices/opencod2.txt"
for binary in "$app"/engine/{plain,codx}/{cod2_linux,cod2_lnxded} "$app"/{demofacts,mapplan}; do
    LD_LIBRARY_PATH="$app/lib" ldd "$binary" > "$check/dependencies"
    if grep -F -e 'not found' -e "$sdk" "$check/dependencies"; then exit 1; fi
done
```

To compare the portable desktop payloads offline, extract the AppImage
in its own directory and import the Flatpak into a fresh local
OSTree repository. This runs the AppImage extraction code. Only use
artifacts from your trusted build.

```bash
mkdir "$check/image"
(cd "$check/image" && "$out/formats/CoD2-Unbound-$version-x86_64.AppImage" --appimage-extract)
repo="$check/repo"
ostree --repo="$repo" init --mode=archive-z2
flatpak build-import-bundle "$repo" "$out/formats/CoD2-Unbound-$version-x86_64.flatpak"
ostree --repo="$repo" fsck
ostree --repo="$repo" checkout --user-mode app/com.cod2unbound.App/x86_64/stable "$check/bundle"
cat "$check/bundle/metadata"
image="$check/image/squashfs-root/usr"
bundle="$check/bundle/files"
test -f "$image/lib/cod2-unbound/appimage"
test -f "$bundle/lib/cod2-unbound/flatpak"
for prefix in "$image" "$bundle"; do
    for binary in CoD2Unbound.Linux.App demofacts mapplan engine/{plain,codx}/{cod2_linux,cod2_lnxded}; do
        cmp "$app/$binary" "$prefix/lib/cod2-unbound/$binary"
    done
done
```

When building the Ubuntu package, inspect the dependencies and compare
its installed files with the same archive. The absence of a portable
package marker tells the launcher to use the system package manager.

```bash
deb="$out/formats/cod2-unbound_${version}_amd64.deb"
dpkg-deb --info "$deb"
dpkg-deb --extract "$deb" "$check/deb"
diff -r "$kit/bin" "$check/deb/usr/bin"
test ! -e "$check/deb/usr/lib/cod2-unbound/archive"
diff -r --exclude=archive "$kit/lib" "$check/deb/usr/lib"
diff -r --exclude=doc "$kit/share" "$check/deb/usr/share"
```

### Launcher and local play

Use a disposable guest with only loopback networking, an unprivileged user,
Python 3, GTK 3, librsvg, fontconfig and fonts, Xvfb, xauth, xdotool,
`dbus-run-session`, `gdbus` and AT-SPI 2. The system also supplies libcurl,
ICU, OpenSSL, zlib, the GCC runtime, X11 and graphics libraries. The Ubuntu
24.04 native build requires glibc 2.38 or newer. Check symbol requirements
again when changing the build environment.

The first test uses synthetic archives and a temporary home. It runs setup,
reopens the launcher and checks reviews for recordings, configurations and
server links. The local match test needs the Vulkan loader, a suitable driver
and a read-only licensed stock game folder containing `main/`. It starts
Original 1.3 through the launcher and joins a server on loopback with
synthetic credentials. The last two runs exercise both packaged dedicated
servers independently.

```bash
game=/path/to/read-only-game
python3 -IB tests/linux/desktop.py "$kit" --output "$check/desktop"
# Optional archive integration check with GIO, desktop-file-utils and shared-mime-info
python3 -IB tests/linux/desktop.py "$kit" --registered --output "$check/registered"
python3 -IB tests/linux/desktop_match.py "$kit" --data "$game" --output "$check/match"
# On a machine with the hardware information required by CoD2x:
python3 -IB tests/linux/desktop_match.py "$kit" --edition codx --data "$game" --output "$check/match-codx"
for edition in plain codx; do
    python3 -IB tests/linux/server.py "$check/$stem-server/engine/$edition/cod2_lnxded" \
        --data "$game" --output "$check/server-$edition"
done
```

Repeat the desktop check with `"$image"` and `"$bundle"` and fresh
output paths to test their extracted files. Keep captures, profiles
and logs private. For headless software rendering, set `VK_DRIVER_FILES`
to the absolute path of the system’s Mesa lavapipe ICD JSON file.

Test a mounted AppImage and an installed Flatpak separately on a Linux
desktop. The Flatpak needs its matching GNOME runtime and desktop portals.
Check game folder access, desktop link and file activation, sound and input,
and both game editions in each installed format. Extracted files alone
cannot demonstrate FUSE mounting, sandbox permissions or GPU compatibility.

For the installed Flatpak, record the host Flatpak version and test a
normal launch first. If controller input fails, follow the [one-launch
controller test](../scripts/linux/README.md#test-a-controller-in-flatpak)
on Flatpak 1.16 or later. The optional `--device=input` exposes all input
devices under `/dev/input`, including keyboards, subject to host permissions.
Record movement, aim, button presses and reconnect separately for each run.
Keep the default result even if the second run succeeds. Use the extracted
archive for comparison with the same controller and Steam Input layout.

### Verify Steam Deck on retail hardware

Physical Deck checks remain open. Follow the [Steam shortcut and artwork
instructions](../scripts/linux/README.md#add-to-steam-on-steam-deck) on a
retail Steam Deck. Keep a separate result for each package, mode and edition.
Record the commit, package SHA-256, Deck model, SteamOS and Steam versions,
GPU driver, resolution, scale and Steam Input layout.

1. In Desktop Mode, test the extracted archive, mounted AppImage and installed
   Flatpak in turn. Confirm the shortcut opens the correct launcher, the game
   folder stays accessible after restart and all four artwork slots render.
   Record whether desktop mappings turn the controls into mouse or key events.
2. In Gaming Mode, reopen each shortcut. Check the launcher fits at 1280×800.
   Use touch or a trackpad, focus a text field, type sample text with
   **Steam + X** and cancel. Check the gamepad layout sends stick and button
   input in game.
3. In both modes run Original 1.3 and CoD2x on a local map with licensed data.
   Check movement, aim, menus, sound, brightness, fullscreen, focus, frame
   pacing and return to Steam. Record failures and skipped checks separately.
   Keep captures private and exclude account details, keys and passwords.

A virtual controller or a desktop session alone cannot verify the handheld
controls or Gaming Mode. These instructions imply no Steam Deck Verified rating.

## Smoke test the build directory

Run inside an isolated Linux environment with only loopback networking, an
X server, a Vulkan driver and a read-only copy of the licensed stock archives
under `main/`. Use a fresh private output directory outside the data folder.
The example uses a virtual X server and silent audio. Repeat with
`dir=build/linux-codx` and a fresh results directory for CoD2x.

```sh
export LD_LIBRARY_PATH="$CMAKE_PREFIX_PATH/lib"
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
hardware information that can be unavailable in a container. The check exits
with 0 for success, 77 for unsupported graphics and 1 for a runtime fault.
Run `python3 -B tests/linux/client_outcomes.py` to check the result codes
and dialog cleanup. Run `python3 -B tests/linux/cod2x_disk.py` on x86-64
Linux to check disk identity using synthetic mounts.

## Checking graphics, input and sound

Use the SDK prefix and build directories from above. Install the virtual display
and audio test tools in a disposable Linux environment. The controller check
requires a guest without physical input devices. The audio check starts its
own PulseAudio server with a virtual sink and a monitor source. It neither
selects a microphone nor plays through the desktop's default device.

```sh
export COD2_PREFIX="$CMAKE_PREFIX_PATH"
export LD_LIBRARY_PATH="$COD2_PREFIX/lib"
export PKG_CONFIG_PATH="$COD2_PREFIX/lib/pkgconfig"
export DXVK_CONFIG="dxvk.numCompilerThreads = 2"
bash tests/linux/vulkan.sh
python3 -B tests/linux/present_latency.py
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

With `developer 1`, look for one `Linux mouse` line when gameplay first
requests capture. It shows the video driver, SDL2 relative mode, the SDL3
game window’s relative mode (`unknown` if unavailable), the game’s raw input
path and SDL’s system scaling hint. The window flag confirms SDL’s state.
It cannot confirm a compositor lock or identify the physical device.
On Wayland, SDL normally uses [unaccelerated relative motion](https://wayland.app/protocols/relative-pointer-unstable-v1).
A touchpad still goes through [touchpad processing](https://wayland.freedesktop.org/libinput/doc/latest/pointer-acceleration.html#pointer-acceleration-on-touchpads)
before the game sees pointer movement. Gestures and typing can affect it.

The client requests one back buffer. [DXVK Native 3.1.1](https://github.com/doitsujin/dxvk/blob/v3.1.1/src/d3d9/d3d9_swapchain.cpp#L1061-L1072)
therefore sets a default latency limit of two frames, regardless of the
number of swapchain images. The default adaptive `r_gpuSync` also checks
the previous draw’s GPU event before issuing the next one. That event
precedes gamma and presentation. [Mailbox mode](https://github.com/doitsujin/dxvk/blob/v3.1.1/src/dxvk/dxvk_presenter.cpp#L1216-L1244)
skips the wait for display. The latency test runs the engine waits against
a simulated clock, GPU and mailbox. It compares default, two and one frame
from input sampling through submission, GPU completion and the next
simulated refresh. It cannot measure a real display’s delay.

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
