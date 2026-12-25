#!/bin/bash
# Prove that a revision builds the same Mac, Windows and browser programs as the revisions it
# was based on, or show exactly where they differ.
#
#   tools/web/check_platforms_unchanged.sh [mac] [windows] [browser] [options]
#
#   --head REV          revision to check (default HEAD; committed state only)
#   --native-base REV   Mac and Windows reference (default: merge base of REV and origin/main)
#   --browser-base REV  browser reference (default: merge base of REV and origin/web/next)
#   --out DIR           work folder (default output/platform-proof); kept between runs, so a
#                       reference is built once and the checked revision builds incrementally
#   --metal DIR         libd3d9metal and vkd3d prefix (include/, lib/) for the Metal clients;
#                       without it the Metal configurations are skipped
#   --em-cache DIR      an Emscripten cache that holds the real SDL2 port; without it the
#                       browser objects are compiled against SDL2 headers from --sdl2-headers
#                       and linked against an empty SDL2 library (comparable, not runnable)
#   --sdl2-headers DIR  default /opt/homebrew/include/SDL2
#   --win-deps VOLUME   Docker volume holding cli64/sdl2 and cli64/curl from an earlier Windows
#                       client build (default cod2-win-build); copied once, never downloaded
#
# Both revisions are exported with git archive into the same source folder and built into
# the same build folder, so file paths, compiler flags and the build hash string ("unknown":
# there is no .git in the export) are the same on both sides. Containers run without network.
# Mac: stock and CoD2x OpenGL clients and servers, stock and CoD2x Metal clients.
# Windows (MinGW x86_64, cod2-build-win image): stock and CoD2x Direct3D 9 clients and servers.
# Browser (emscripten/emsdk:4.0.16): stock and CoD2x WasmFS release builds.
# The result of each configuration is in OUT/<platform>-<configuration>.txt and the last
# lines of the output; the exit status is 1 when anything differs.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/../.." && pwd -P)
OUT=$ROOT/output/platform-proof
HEAD_REF=HEAD
NATIVE_BASE=
BROWSER_BASE=
METAL=
EM_CACHE_SRC=
SDL2_HEADERS=/opt/homebrew/include/SDL2
WIN_DEPS=cod2-win-build
PLATFORMS=()
while [ $# -gt 0 ]; do
    case $1 in
        mac|windows|browser) PLATFORMS+=("$1") ;;
        --head) HEAD_REF=$2; shift ;;
        --native-base) NATIVE_BASE=$2; shift ;;
        --browser-base) BROWSER_BASE=$2; shift ;;
        --out) OUT=$2; shift ;;
        --metal) METAL=$2; shift ;;
        --em-cache) EM_CACHE_SRC=$2; shift ;;
        --sdl2-headers) SDL2_HEADERS=$2; shift ;;
        --win-deps) WIN_DEPS=$2; shift ;;
        -h|--help) sed -n '2,32p' "$0"; exit 0 ;;
        *) echo "unknown argument: $1" >&2; exit 2 ;;
    esac
    shift
done
[ ${#PLATFORMS[@]} -gt 0 ] || PLATFORMS=(mac windows browser)
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd -P)
HEAD_REV=$(git -C "$ROOT" rev-parse "$HEAD_REF^{commit}")
[ -n "$NATIVE_BASE" ] || NATIVE_BASE=$(git -C "$ROOT" merge-base "$HEAD_REV" origin/main)
[ -n "$BROWSER_BASE" ] || BROWSER_BASE=$(git -C "$ROOT" merge-base "$HEAD_REV" origin/web/next)
NATIVE_BASE=$(git -C "$ROOT" rev-parse "$NATIVE_BASE^{commit}")
BROWSER_BASE=$(git -C "$ROOT" rev-parse "$BROWSER_BASE^{commit}")
FAILED=0
SUMMARY=()

log() { printf '%s %s\n' "$(date +%H:%M:%S)" "$*"; }

# The Mac is shared: wait while memory is tight, stop if it is critical.
memory_gate() {
    local level waited=0
    while :; do
        level=$(/usr/sbin/sysctl -n kern.memorystatus_vm_pressure_level 2>/dev/null || echo 1)
        if [ "$level" -ge 4 ]; then
            log "memory pressure is critical ($level): stopping"
            exit 3
        fi
        [ "$level" -ge 2 ] || return 0
        [ $waited -eq 0 ] && log "memory pressure $level: waiting for it to return to 1"
        sleep 30
        waited=$((waited + 30))
    done
}

# Put REV's tree into DEST; only files whose content changed get a new timestamp.
sync_tree() {
    local rev=$1 dest=$2 stage
    stage=$(mktemp -d "$OUT/.export.XXXXXX")
    git -C "$ROOT" archive "$rev" | tar -x -C "$stage"
    mkdir -p "$dest"
    rsync -rlc --delete "$stage/" "$dest/"
    /bin/rm -r "$stage"
}

# Keep the objects and the programs of a build folder.
keep() {
    local build=$1 snap=$2
    shift 2
    mkdir -p "$snap"
    rsync -a --prune-empty-dirs --include='*/' --include='*.o' --include='*.obj' --exclude='*' \
        "$build/CMakeFiles/" "$snap/CMakeFiles/"
    local program
    for program in "$@"; do
        [ -f "$build/$program" ] && /bin/cp -f "$build/$program" "$snap/"
    done
    touch "$snap/.complete"
}

record() {
    local name=$1 status=$2 file=$3
    SUMMARY+=("$name: $(head -1 "$file")")
    [ "$status" -eq 0 ] || FAILED=1
}

# --- Mac ----------------------------------------------------------------------------------------
mac_config() {
    local config=$1 rev=$2 work=$OUT/mac
    local snap=$work/snap/$rev/$config
    [ -f "$snap/.complete" ] && return 0
    local args=(-DCOD2_X64=ON -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64
        -DCOD2_REGENERATE_TYPED_DATA=OFF -DCOD2_STABS_BINARY=/nonexistent -DCOD2_VALUES_BINARY=/nonexistent)
    local targets=(cod2_macos cod2_macos_ded)
    case $config in
        *codx*) args+=(-DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1) ;;
        *) args+=(-DCOD2_FEATURE_CFLAGS=) ;;
    esac
    case $config in
        *metal) args+=(-DCOD2_MAC_D3D9=ON "-DCOD2_D3D9METAL_DIR=$METAL"); targets=(cod2_macos) ;;
    esac
    memory_gate
    log "mac $config: building ${rev:0:10}"
    sync_tree "$rev" "$work/src"
    cmake -S "$work/src" -B "$work/build-$config" "${args[@]}" > "$work/build-$config.configure.log" 2>&1 ||
        { tail -20 "$work/build-$config.configure.log"; exit 1; }
    SOURCE_DATE_EPOCH=1 taskpolicy -b nice -n 10 cmake --build "$work/build-$config" --target "${targets[@]}" --parallel 6 \
        > "$work/build-$config.build.log" 2>&1 || { grep -m20 'error' "$work/build-$config.build.log"; exit 1; }
    keep "$work/build-$config" "$snap" "${targets[@]}"
}

run_mac() {
    local configs=(stock-gl codx-gl) config
    if [ -n "$METAL" ]; then configs+=(stock-metal codx-metal); else SUMMARY+=("mac metal: skipped (no --metal)"); fi
    for config in "${configs[@]}"; do
        mac_config "$config" "$NATIVE_BASE"
        mac_config "$config" "$HEAD_REV"
        local result=$OUT/mac-$config.txt status=0
        python3 "$ROOT/tools/web/compare_programs.py" --kind macho \
            "$OUT/mac/snap/$NATIVE_BASE/$config" "$OUT/mac/snap/$HEAD_REV/$config" \
            --explain 'objdump -d --no-show-raw-insn --no-leading-addr {}' --objdump objdump \
            --details "$OUT/mac-$config.details" > "$result" || status=$?
        record "mac $config" $status "$result"
    done
}

# --- Windows ------------------------------------------------------------------------------------
win_docker() {
    docker run --rm --platform linux/amd64 --network none --cpus 4 -v "$OUT/win:/w" cod2-build-win bash -c "$1"
}

win_config() {
    local config=$1 rev=$2 work=$OUT/win
    local snap=$work/snap/$rev/$config
    [ -f "$snap/.complete" ] && return 0
    local args="-DCOD2_SDL2_DIR=/w/deps/sdl2 -DCOD2_CURL_DIR=/w/deps/curl" program=cod2_win32.exe
    case $config in *codx*) args="$args -DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1" ;; esac
    case $config in
        cli-*) args="$args -DCOD2_WIN32_CLIENT=ON -DCOD2_WIN32_D3D9=ON" ;;
        ded-*) program=cod2_win32_ded.exe ;;
    esac
    memory_gate
    log "windows $config: building ${rev:0:10}"
    sync_tree "$rev" "$work/src"
    win_docker "cmake -S /w/src -B /w/build-$config -G Ninja -DCMAKE_TOOLCHAIN_FILE=/w/src/cmake/toolchain-mingw64.cmake $args \
        > /w/build-$config.configure.log 2>&1 && cmake --build /w/build-$config --parallel 4 > /w/build-$config.build.log 2>&1" ||
        { tail -30 "$work/build-$config.configure.log"; grep -m20 'error' "$work/build-$config.build.log" || true; exit 1; }
    keep "$work/build-$config" "$snap" "$program"
}

run_windows() {
    mkdir -p "$OUT/win"
    if [ ! -f "$OUT/win/deps/.complete" ]; then
        log "windows: copying SDL2 and libcurl from the $WIN_DEPS volume"
        docker run --rm --platform linux/amd64 --network none -v "$WIN_DEPS:/v:ro" -v "$OUT/win:/w" cod2-build-win \
            bash -c 'mkdir -p /w/deps && cp -a /v/cli64/sdl2 /v/cli64/curl /w/deps/ && touch /w/deps/.complete'
    fi
    local config
    for config in ded-stock ded-codx cli-stock cli-codx; do
        win_config "$config" "$NATIVE_BASE"
        win_config "$config" "$HEAD_REV"
        local result=$OUT/windows-$config.txt status=0
        /bin/cp -f "$ROOT/tools/web/compare_programs.py" "$OUT/win/compare_programs.py"
        win_docker "python3 /w/compare_programs.py --kind pe /w/snap/$NATIVE_BASE/$config /w/snap/$HEAD_REV/$config \
            --explain 'x86_64-w64-mingw32-objdump -d --no-show-raw-insn {}' --objdump x86_64-w64-mingw32-objdump \
            --details /w/details-$config" \
            > "$result" || status=$?
        record "windows $config" $status "$result"
    done
}

# --- Browser ------------------------------------------------------------------------------------
web_docker() {
    # The image's configuration names its own cache folder, which EM_CACHE does
    # not override, so the prepared cache is mounted in its place.
    local cache=()
    [ -f "$OUT/web/emcache/.complete" ] && cache=(-v "$OUT/web/emcache:/emsdk/upstream/emscripten/cache")
    docker run --rm --network none --cpus 4 -v "$OUT/web:/w" ${cache[@]+"${cache[@]}"} \
        -e EMCC_CORES=4 emscripten/emsdk:4.0.16 sh -ec "$1"
}

web_cache() {
    [ -f "$OUT/web/emcache/.complete" ] && return 0
    mkdir -p "$OUT/web"
    if [ -n "$EM_CACHE_SRC" ]; then
        rsync -a "$EM_CACHE_SRC/" "$OUT/web/emcache/"
        mkdir -p "$OUT/web/fake-sdl2"
        touch "$OUT/web/emcache/.complete"
        return 0
    fi
    log "browser: preparing an Emscripten cache with SDL2 headers and an empty SDL2 library"
    mkdir -p "$OUT/web/fake-sdl2/include"
    /bin/cp -f "$SDL2_HEADERS"/*.h "$OUT/web/fake-sdl2/include/"
    web_docker 'cp -a /emsdk/upstream/emscripten/cache/. /w/emcache/
        mkdir -p /w/emcache/sysroot/include/SDL2 && cp /w/fake-sdl2/include/*.h /w/emcache/sysroot/include/SDL2/
        for d in /w/emcache/sysroot/lib/wasm32-emscripten /w/emcache/sysroot/lib/wasm32-emscripten/lto; do
            mkdir -p $d; for n in libSDL2.a libSDL2-mt.a; do emar rcs $d/$n; done; done
        # Mark the SDL2 port as fetched, so emcc neither downloads nor rebuilds it.
        version=$(sed -n "s/^VERSION = .\(.*\).$/\1/p" /emsdk/upstream/emscripten/tools/ports/sdl2.py)
        mkdir -p /w/emcache/ports/sdl2
        echo "https://github.com/libsdl-org/SDL/archive/release-$version.zip" > /w/emcache/ports/sdl2/.emscripten_url
        touch /w/emcache/.complete'
}

web_config() {
    local config=$1 rev=$2 work=$OUT/web
    local snap=$work/snap/$rev/$config
    [ -f "$snap/.complete" ] && return 0
    local args="-DCMAKE_BUILD_TYPE=Release -DCOD2_WEB_WASMFS=ON -DCMAKE_EXE_LINKER_FLAGS=-Wl,--threads=1,--lto-partitions=1"
    case $config in codx) args="$args -DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1" ;; esac
    memory_gate
    log "browser $config: building ${rev:0:10}"
    sync_tree "$rev" "$work/src"
    web_docker "emcmake cmake -S /w/src -B /w/build-$config $args > /w/build-$config.configure.log 2>&1
        cmake --build /w/build-$config --parallel 4 > /w/build-$config.build.log 2>&1" ||
        { tail -30 "$work/build-$config.configure.log"; grep -m20 'error' "$work/build-$config.build.log" || true; exit 1; }
    keep "$work/build-$config" "$snap" cod2.wasm cod2.js
}

run_browser() {
    web_cache
    local config
    for config in stock codx; do
        web_config "$config" "$BROWSER_BASE"
        web_config "$config" "$HEAD_REV"
        local result=$OUT/browser-$config.txt status=0
        /bin/cp -f "$ROOT/tools/web/compare_programs.py" "$OUT/web/compare_programs.py"
        web_docker "python3 /w/compare_programs.py --kind wasm /w/snap/$BROWSER_BASE/$config /w/snap/$HEAD_REV/$config \
            --explain '/emsdk/upstream/bin/clang --target=wasm32-unknown-emscripten -x ir -S -emit-llvm \
                -Xclang -disable-llvm-passes -o - {}' --details /w/details-$config" \
            > "$result" || status=$?
        record "browser $config" $status "$result"
    done
    [ -n "$EM_CACHE_SRC" ] || SUMMARY+=("browser: linked against an empty SDL2 library; compare only, not runnable")
}

log "head ${HEAD_REV:0:10}, Mac and Windows against ${NATIVE_BASE:0:10}, browser against ${BROWSER_BASE:0:10}"
for platform in "${PLATFORMS[@]}"; do
    "run_$platform"
done
printf '%s\n' "${SUMMARY[@]}"
exit $FAILED
