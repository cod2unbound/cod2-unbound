# Linux mouse and presentation check

Private test of the Original client for #1277. Keep this instrumented client
and all results out of releases. It requires the same clean game archives and
graphics support as the regular client. It runs only in an offline test session.

## Run on the laptop

Disconnect networking, including any VM adapter. Use a disposable desktop
account with a local display, no remote access and no other work running.
Leave a 1920 × 1080 window visible. Keep the same power source, display
refresh and scale for each comparison. In the kit directory run

    python3 -B run.py /absolute/path/to/clean/game wayland
    python3 -B run.py /absolute/path/to/clean/game x11

Run the second command in an X11 session for native X11 results. In a
Wayland session this tests Xwayland. Keep each results directory with
its session type. Do not move the mouse or use the keyboard during these
automated runs. The client joins its own local map, chooses a team and
moves to the same view. Each run uses a temporary home and a synthetic
key. The archive folder remains unchanged. Sound is disabled.

The eight runs per driver cover both presentation settings and both queue
limits, then repeat in reverse order. A background thread posts alternating
64-count turns to the SDL event queue at irregular intervals. The normal
input path must turn both the command and rendered view in that frame.
Both variants set dxvk.tearFree to True. Interval zero requests mailbox
and interval one requests FIFO. The test checks the actual presentation
mode and whether DXVK acknowledged the one-frame setting. A missing mode, different mode, loss
of focus or unpaired event invalidates the comparison. If a driver cannot
provide one mode, keep its log and report the gap.

For a separate physical mouse check, add `--physical` to one command.
Move the mouse gently back and forth horizontally for 15 seconds once the
map opens. No synthetic turns run during this check. Repeat on the same
driver with the touchpad, labelling the results separately. The client
cannot distinguish devices reliably. Only motion is measured.

Run `python3 -B read_queue.py queue-DRIVER-ID` to verify the full set again.
Use `--physical` on the reader for a physical run. The separate `--smoke`
option on the runner checks one small window and produces no timing verdict.

## Interpret the results

The first line in queue.csv gives status, SDL driver, counter frequency,
frame count, width, height, cap, swap interval, GPU sync mode, SDL system
scaling and integer mode, physical mode and number of successful pushes.
Each row gives watch time, poll time, CL_Input entry, command completion,
view calculation, Present entry and return in counter ticks, then SDL age at
poll in milliseconds, motion count, total horizontal and vertical counts,
raw path, command and view changes, and outstanding draws at input and
before Present. The first motion in each frame supplies its timestamps.
Queries are checked without flushing. They cover rendering through the
brightness pass. They do not measure compositor depth or scanout.

Summaries show median and 95th percentile in milliseconds. Compare the
two limits **within each driver and actual presentation mode**, including
mean frame time and both repeats. Check busy.json for GPU load over time
where the driver exports it. Entry to the SDL event watch is a lower bound
on physical latency. On X11 the pinned SDL passes the X server timestamp
directly to the motion handler, so the reader omits physical source age.
An inconsistent clock also suppresses source age on Wayland. A physical
run can contain several events in one frame or motions that cancel out.

In SDL 3.4.10, system scaling defaults to off (`SDL_mouse.c`). Normal
relative mode on Wayland selects dx_unaccel and dy_unaccel in
`SDL_waylandevents.c`. XInput2 uses XI_RawMotion and raw_values in
`SDL_x11xinput2.c`. SDL2 compatibility 2.32.72 sets SDL_MOUSE_INTEGER_MODE
to 1, so SDL accumulates fractional motion before passing integer counts
to the game. This does not bypass all touchpad processing. See
[Linux input and presentation](../../../docs/linux.md) and the
[Windows comparison](../../windows/laptop-kit/queue/README.md).

## Build in a private working directory

Use the pinned Linux SDK from docs/linux.md, an empty work directory and a
full source snapshot. Start in the repository root with SDK and WORK set
to absolute paths. Use a local, offline build environment.

    kit=$PWD/tools/linux/queue
    mkdir "$WORK/src" "$WORK/kit" "$WORK/kit/lib"
    git archive HEAD | tar xf - -C "$WORK/src"
    touch "$WORK/src/.private-linux-queue"
    python3 -B "$kit/prepare.py" "$WORK/src"
    export CC=gcc-14 CXX=g++-14 LD_LIBRARY_PATH="$SDK/lib" CMAKE_PREFIX_PATH="$SDK"
    export PKG_CONFIG_PATH="$SDK/lib/pkgconfig"
    cmake -G Ninja -S "$WORK/src" -B "$WORK/build" -DCOD2_X64=ON -DCOD2_LINUX_CLIENT=ON \
        -DCMAKE_SKIP_RPATH=ON -DCOD2_GIT_HASH="$(git rev-parse --short HEAD)" \
        -DSDL2_DIR="$SDK/lib/cmake/SDL2" -DCOD2_DXVK_D3D9="$SDK/lib/libdxvk_d3d9.so" \
        -DCOD2_DXVK_INCLUDE="$SDK/include/dxvk" -DCOD2_VKD3D_SHADER="$SDK/lib/libvkd3d-shader.so" \
        -DCOD2_VKD3D_INCLUDE="$SDK/include"
    cmake --build "$WORK/build" --parallel 3 --target cod2_linux
    strip -o "$WORK/kit/cod2_linux" "$WORK/build/cod2_linux"
    for lib in libSDL2-2.0.so.0 libSDL3.so.0 libdxvk_d3d9.so.0 libvkd3d-shader.so.1; do
        cp -L "$SDK/lib/$lib" "$WORK/kit/lib/"
    done
    cp "$kit"/{run.py,read_queue.py,README.md} "$WORK/kit/"
    (cd "$WORK/kit" && sha256sum cod2_linux lib/* > checksums.txt)
    python3 -B "$kit/test_queue.py"
    gcc-14 -std=gnu11 -Wall -Wextra -Werror -I"$WORK/src/src" -I"$SDK/include" \
        -isystem "$SDK/include/dxvk" -ffunction-sections -fdata-sections "$kit/event_test.c" \
        -o "$WORK/events" -L"$SDK/lib" -Wl,--gc-sections -lSDL2 -ldl
    "$WORK/events"
