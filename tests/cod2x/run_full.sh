#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
work=$(mktemp -d "${TMPDIR:-/tmp}/cod2x-full.XXXXXX")
cleanup() {
    if [ -d "$work/apps.noindex/URLProbe.app" ]; then
        /System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister \
            -u "$work/apps.noindex/URLProbe.app" || true
    fi
    /bin/rm -rf "$work"
}
trap cleanup EXIT HUP INT TERM
flags="-std=gnu11 -g -ffp-contract=off -DCOD2_X64=1 -DCOD2_CODX=1 -Isrc/headers -Isrc -I. -Isrc/PC/qcommon -Isrc/platform -Wno-duplicate-decl-specifier -Wno-implicit-function-declaration -Wno-int-conversion -Wno-incompatible-pointer-types -Wno-deprecated-non-prototype -Wno-pointer-to-int-cast"
if [ "${COD2X_SANITIZERS:-0}" = 1 ]; then
    flags="$flags -fsanitize=address,undefined -fno-omit-frame-pointer"
fi
sh tests/cod2x/run.sh
# export-begin: app
sh tests/cod2x/run_menu147.sh
clang $flags -DCOD2_CODX_147=1 -DCOD2_WIN32_D3D9=1 -Wl,-dead_strip tests/cod2x/test_xray147.c -o "$work/xray147"
"$work/xray147"
clang $flags -DCOD2_CODX_147=1 tests/cod2x/test_board147.c -o "$work/board147"
"$work/board147"
clang $flags -DCOD2_CODX_147=1 tests/cod2x/test_data147.c src/PC/client_mp/cl_cod2x_data147.c -o "$work/data147"
"$work/data147"
clang $flags -DCOD2_CODX_147=1 tests/cod2x/test_tune147.c -o "$work/tune147"
"$work/tune147"
clang $flags -DCOD2_CODX_147=1 -Wl,-dead_strip tests/cod2x/test_language147.c src/PC/qcommon/cod2x_http.c src/PC/qcommon/cod2x_http_parse.c src/PC/qcommon/cod2x_json.c -lcurl -lz -o "$work/language147"
python3 -B tests/cod2x/test_language147.py "$work/language147"
clang $flags tests/cod2x/test_history147.c -o "$work/history147"
(cd "$work" && ./history147)
clang $flags tests/cod2x/test_timer147.c -o "$work/timer147"
"$work/timer147"
clang $flags -DCOD2_CODX_147=1 tests/cod2x/test_join147.c -o "$work/join147"
"$work/join147"
clang $flags -DCOD2_CODX_147=1 tests/cod2x/test_hudstrings147.c -o "$work/hudstrings147"
"$work/hudstrings147"
clang $flags -DCOD2_CODX_147=1 -Wl,-dead_strip tests/cod2x/test_messages147.c src/PC/cgame_mp/cg_main_mp.c -o "$work/messages147"
"$work/messages147"
clang $flags -DCOD2_CODX_147=1 tests/cod2x/test_strings147.c -o "$work/strings147"
"$work/strings147"
clang $flags tests/cod2x/test_hud147.c -o "$work/hud147"
"$work/hud147"
clang $flags -DCOD2_CODX_147=1 -Wl,-dead_strip tests/cod2x/test_radar_engine.c -o "$work/radar-engine147"
"$work/radar-engine147"
# export-end
clang $flags -Wno-deprecated-declarations tests/cod2x/test_cod2x.c tests/cod2x/test_identity_sdk.c \
    src/PC/qcommon/cod2x_identity.c src/PC/qcommon/cod2x_protocol.c \
    src/stubs/iokit_stubs.c src/stubs/carbon_stubs.c -framework IOKit \
    -framework CoreFoundation -framework OpenGL -o "$work/identity-engine-stubs"
"$work/identity-engine-stubs"
for test in policy features mouse url dvar_pool info; do
    case "$test" in
        policy) source=src/PC/qcommon/cod2x_policy.c ;;
        features) source= ;;
        mouse) source=src/platform/cod2x_native_mouse.c ;;
        url) source=src/PC/qcommon/cod2x_url.c ;;
        dvar_pool) source=src/PC/universal/dvar.c ;;
        info) source=src/PC/universal/q_shared.c ;;
    esac
    clang $flags -Wl,-dead_strip "tests/cod2x/test_$test.c" $source -o "$work/$test"
    "$work/$test"
done
clang $flags tests/cod2x/test_features_engine.c src/PC/qcommon/cod2x_features.c src/PC/qcommon/cod2x_text.c src/PC/qcommon/cod2x_protocol.c \
    src/PC/qcommon/cod2x_policy.c src/PC/qcommon/cod2x_json.c -o "$work/features-engine"
"$work/features-engine"
clang $flags -DCOD2_CODX_147=1 tests/cod2x/test_features_engine.c src/PC/qcommon/cod2x_features.c src/PC/qcommon/cod2x_text.c src/PC/qcommon/cod2x_protocol.c \
    src/PC/qcommon/cod2x_policy.c src/PC/qcommon/cod2x_json.c -o "$work/features-engine147"
"$work/features-engine147"
clang $flags -Wl,-dead_strip tests/cod2x/test_radar_engine.c -o "$work/radar-engine"
"$work/radar-engine"
clang $flags tests/cod2x/test_pose.c -o "$work/pose"
"$work/pose"
clang $flags tests/cod2x/test_demo.c src/PC/qcommon/cod2x_demo.c -lcurl -o "$work/demo"
"$work/demo"
clang $flags -Wl,-dead_strip tests/cod2x/test_demo_playback.c src/PC/qcommon/cod2x_demo.c -lcurl -o "$work/playback"
"$work/playback"
clang $flags -I"$(sdl2-config --prefix)/include" $(sdl2-config --cflags) -Wl,-dead_strip \
    -DSDL_GetRelativeMouseMode=Test_GetRelativeMouseMode -DSDL_SetRelativeMouseMode=Test_SetRelativeMouseMode \
    -DSDL_SetWindowGrab=Test_SetWindowGrab -DSDL_GetWindowFlags=Test_GetWindowFlags \
    -DSDL_IsTextInputActive=Test_IsTextInputActive -DSDL_StartTextInput=Test_StartTextInput \
    -DSDL_PollEvent=Test_PollEvent tests/cod2x/test_mouse_input.c src/unix/linux_input.c \
    src/platform/cod2x_native_mouse.c -o "$work/input"
"$work/input"
clang $flags -fobjc-arc -Wl,-headerpad_max_install_names tests/cod2x/test_url_native.m src/platform/cod2x_native_macos.m \
    src/platform/cod2x_native_shaders.m src/PC/qcommon/cod2x_url.c \
    -framework AppKit -framework Foundation -lz -o "$work/native-url"
"$work/native-url"
# Synthetic placeholders satisfy first-run data validation; no licensed assets.
mkdir -p "$work/game/main" "$work/home"
index=0
while [ "$index" -lt 16 ]; do
    touch "$work/game/main/$(printf 'iw_%02d.iwd' "$index")"
    index=$((index + 1))
done
mkdir -p "$work/apps.noindex"
# The packager refuses an engine whose library is not in the bundle. The sanitizer's belongs to the
# compiler: name it by its full path in the packaged copy, so that the app still runs sanitized.
cp "$work/native-url" "$work/probe"
if [ "${COD2X_SANITIZERS:-0}" = 1 ]; then
    asan=libclang_rt.asan_osx_dynamic.dylib
    install_name_tool -change "@rpath/$asan" "$(clang -print-file-name="$asan")" "$work/probe"
fi
python3 tools/cod2x/make_macos_app.py "$work/probe" "$work/apps.noindex/URLProbe.app" --engine-only --game-dir "$work/game"
plutil -lint "$work/apps.noindex/URLProbe.app/Contents/Info.plist"
expected_game=$(cd "$work/game" && pwd -P)
HOME="$work/home" CFFIXED_USER_HOME="$work/home" COD2_SETUP_NONINTERACTIVE=1 COD2_SETUP_CD_KEY=000000000000000086D3 \
    WS10_EXPECT_GAME="$expected_game" "$work/apps.noindex/URLProbe.app/Contents/MacOS/cod2_macos"
/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister \
    -u "$work/apps.noindex/URLProbe.app" || true
codesign --verify --deep --strict "$work/apps.noindex/URLProbe.app"
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests/cod2x -p test_extract_iwd.py
PYTHONDONTWRITEBYTECODE=1 python3 tests/cod2x/test_demo_https.py
if [ "${COD2X_SANITIZERS:-0}" != 1 ]; then
    clang $flags -Wl,-dead_strip tests/cod2x/test_native_freeze.c src/platform/cod2x_native.c \
        src/PC/qcommon/crash_handler.c src/PC/qcommon/cod2x_layer_start.c src/PC/qcommon/cod2x_protocol.c \
        src/PC/qcommon/cod2x_report.c src/PC/qcommon/cod2x_layer_stop.c src/PC/qcommon/cod2x_json.c -lcurl -o "$work/freeze"
    "$work/freeze" "$work" > "$work/freeze.log" 2>&1
    python3 - "$work" <<'PY'
from pathlib import Path
import resource
import stat
import subprocess
import sys
directory = Path(sys.argv[1])
freeze = list(directory.glob("cod2x_freeze.*.log"))
assert len(freeze) == 1
assert "PC=0x" in freeze[0].read_text() and "X28=0x" in freeze[0].read_text()
assert stat.S_IMODE(freeze[0].stat().st_mode) == 0o600
resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
crash = subprocess.run([str(directory / "freeze"), str(directory), "--crash"], capture_output=True)
assert crash.returncode != 0
reports = list(directory.glob("cod2x_crash.*.log"))
assert len(reports) == 1 and "PC=0x" in reports[0].read_text() and "X28=0x" in reports[0].read_text()
assert stat.S_IMODE(reports[0].stat().st_mode) == 0o600
received = (directory / "receiver.txt").read_text()
assert freeze[0].name + "|main thread heartbeat stopped" in received and reports[0].name + "|SIGABRT" in received
assert not list(directory.glob("*.pending.json"))
print("CoD2x watchdog heartbeat/disable/stall and native crash report: passed")
PY
fi
