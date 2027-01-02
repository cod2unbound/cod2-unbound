#!/bin/bash
# Shared source-build prerequisites and the app build.
check_prerequisites() {
    if [[ $(/usr/bin/uname -s) != Darwin || $(/usr/bin/uname -m) != arm64 ]]; then
        printf 'CoD2 Unbound requires an Apple silicon Mac running macOS 26 or later.\n' >&2
        return 1
    fi
    local os_version
    os_version=$(/usr/bin/sw_vers -productVersion)
    if [[ ${os_version%%.*} -lt 26 ]]; then
        printf 'CoD2 Unbound requires macOS 26 or later; this Mac runs %s.\n' "$os_version" >&2
        return 1
    fi
    if ! /usr/bin/xcode-select -p >/dev/null 2>&1 || ! /usr/bin/xcrun --find clang >/dev/null 2>&1 || ! /usr/bin/xcrun --find swiftc >/dev/null 2>&1; then
        printf 'Install the Xcode Command Line Tools: xcode-select --install\n' >&2
        return 1
    fi
    if ! command -v cargo >/dev/null 2>&1; then
        printf 'Install Rust (the Metal renderer is built with it): brew install rust, or https://rustup.rs\n' >&2
        return 1
    fi
    if ! command -v cmake >/dev/null 2>&1; then
        printf 'Install CMake from https://cmake.org/download/ (add its bin directory to PATH), or run: brew install cmake\n' >&2
        return 1
    fi
    local swift_major
    swift_major=$(/usr/bin/xcrun swiftc --version | /usr/bin/sed -n 's/.*Swift version \([0-9][0-9]*\).*/\1/p' | /usr/bin/head -n 1)
    if [[ -z "$swift_major" || "$swift_major" -lt 6 ]]; then
        printf 'Source builds need Swift 6 (Xcode 26 or later). The prebuilt app runs on macOS 26 or later. Update your developer tools.\n' >&2
        return 1
    fi
    local sdk_version
    sdk_version=$(/usr/bin/xcrun --sdk macosx --show-sdk-version)
    if [[ ${sdk_version%%.*} -lt 26 ]]; then
        printf 'Source builds need the macOS 26 SDK or later (Xcode 26+); the selected SDK is %s. Update your developer tools.\n' "$sdk_version" >&2
        return 1
    fi
    python=$(/usr/bin/xcrun --find python3)
    if ! "$python" -c 'import sys; sys.exit(sys.version_info < (3, 9))'; then
        printf 'The build needs Python 3.9 or later from the current Xcode Command Line Tools. Update the tools with: xcode-select --install\n' >&2
        return 1
    fi
}

# Full speed by default; COD2_BUILD_BACKGROUND=1 keeps builds on efficiency cores.
run_build() {
    if [[ ${COD2_BUILD_BACKGROUND:-0} == 1 ]]; then
        /usr/sbin/taskpolicy -b /usr/bin/nice -n 19 "$@"
    else
        "$@"
    fi
}

build_app() {
    local root=$1 build=$2 app=$3 version=$4 mac_binary=$5 stabs_binary=$6
    check_prerequisites
    # The committed build/lp64_gen snapshot needs no private input. When both
    # reference binaries are supplied, CMake regenerates and verifies it instead.
    local datagen_args=()
    if [[ -n "$mac_binary" || -n "$stabs_binary" ]]; then
        if [[ ! -f "$mac_binary" || ! -f "$stabs_binary" ]]; then
            printf 'Snapshot verification needs both --mac-binary and --stabs-binary as existing files.\nOmit both to build from the committed snapshot.\n' >&2
            return 1
        fi
        datagen_args=("-DCOD2_REGENERATE_TYPED_DATA=ON" "-DCOD2_STABS_BINARY=$stabs_binary" "-DCOD2_VALUES_BINARY=$mac_binary")
    else
        datagen_args=("-DCOD2_REGENERATE_TYPED_DATA=OFF" "-DCOD2_STABS_BINARY=" "-DCOD2_VALUES_BINARY=")
    fi
    local catalog=ConfigCatalog.json preview=OFF
    if [[ ${COD2_CODX_147:-0} == 1 ]]; then
        catalog=ConfigCatalog147.json
        preview=ON
    fi
    "$python" "$root/tools/catalog/catalog.py" check --source-root "$root" --catalog "$root/launcher/Resources/$catalog" --mode stock
    "$python" "$root/tools/catalog/catalog.py" check --source-root "$root" --catalog "$root/launcher/Resources/$catalog" --mode cod2x
    "$root/scripts/build-sdl.sh" "$build/deps"
    "$root/scripts/build-vkd3d.sh" "$build/vkd3d"
    "$root/scripts/build-d3d9metal.sh" "$build/d3d9metal"
    local prefix="$build/deps/install" sdk
    sdk=$(/usr/bin/xcrun --sdk macosx --show-sdk-path)
    # Two engines from the same sources: CoD2x (client) and the original 1.3 (client-stock),
    # which players choose between in the launcher's Settings.
    local configure=(-DCOD2_X64=ON -DCMAKE_BUILD_TYPE=Release
        -DCMAKE_OSX_DEPLOYMENT_TARGET=26.0 "-DCMAKE_OSX_SYSROOT=$sdk"
        -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DCOD2_MACOS_RELEASE=ON "-DCOD2_MACOS_SDL_PREFIX=$prefix"
        "-DCOD2_RELEASE_VERSION=$version"
        "-DCMAKE_PREFIX_PATH=$prefix" "-DCMAKE_IGNORE_PREFIX_PATH=/opt/homebrew;/usr/local"
        "-DZLIB_LIBRARY=$sdk/usr/lib/libz.tbd" "-DZLIB_INCLUDE_DIR=$sdk/usr/include"
        "-DCOD2_CURL_LIBRARY=$sdk/usr/lib/libcurl.tbd" "-DCOD2_VKD3D_PREFIX=$build/vkd3d/install"
        "${datagen_args[@]}" "-DPython3_EXECUTABLE=$python")
    run_build cmake -S "$root" -B "$build/client" -DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1 "-DCOD2_CODX_147=$preview" \
        "${configure[@]}" "-DCOD2_TYPED_DATA_DIR=$build/typed"
    run_build cmake -S "$root" -B "$build/client-stock" -DCOD2_FEATURE_CFLAGS= \
        "${configure[@]}" "-DCOD2_TYPED_DATA_DIR=$build/typed-stock"
    # The same two engines once more, drawing with Metal (libd3d9metal) instead of OpenGL.
    local metal=(-DCOD2_MAC_D3D9=ON "-DCOD2_D3D9METAL_DIR=$build/d3d9metal/install")
    run_build cmake -S "$root" -B "$build/client-metal" -DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1 "-DCOD2_CODX_147=$preview" \
        "${configure[@]}" "${metal[@]}" "-DCOD2_TYPED_DATA_DIR=$build/typed-metal"
    run_build cmake -S "$root" -B "$build/client-stock-metal" -DCOD2_FEATURE_CFLAGS= \
        "${configure[@]}" "${metal[@]}" "-DCOD2_TYPED_DATA_DIR=$build/typed-stock-metal"
    # Each engine also builds its dedicated server, which Servers › Hosting starts.
    run_build cmake --build "$build/client" --target cod2_macos cod2_macos_ded cod2_shadergen cod2_demofacts cod2_mapplan --parallel "${COD2_BUILD_JOBS:-$(/usr/sbin/sysctl -n hw.ncpu)}"
    run_build cmake --build "$build/client-stock" --target cod2_macos cod2_macos_ded --parallel "${COD2_BUILD_JOBS:-$(/usr/sbin/sysctl -n hw.ncpu)}"
    run_build cmake --build "$build/client-metal" --target cod2_macos --parallel "${COD2_BUILD_JOBS:-$(/usr/sbin/sysctl -n hw.ncpu)}"
    run_build cmake --build "$build/client-stock-metal" --target cod2_macos --parallel "${COD2_BUILD_JOBS:-$(/usr/sbin/sysctl -n hw.ncpu)}"
    run_build cmake --build "$build/client" --target cod2_launcher --parallel "${COD2_BUILD_JOBS:-3}"
    local component_args=()
    if [[ ${COD2_CHECK_RELEASE_CONTENT:-0} == 1 ]]; then
        component_args=(--component-manifest "$build/components.json")
    fi
    run_build "$python" "$root/tools/cod2x/make_macos_app.py" \
        "$build/client/cod2_macos" "$app" --replace --launcher "$build/client/launcher/CoD2Launcher" --frameworks "$prefix" \
        --stock-engine "$build/client-stock/cod2_macos" \
        --metal-engine "$build/client-metal/cod2_macos" --stock-metal-engine "$build/client-stock-metal/cod2_macos" \
        --d3d9metal "$build/d3d9metal/install" \
        --server-engine "$build/client/cod2_macos_ded" --stock-server-engine "$build/client-stock/cod2_macos_ded" \
        --demofacts "$build/client/demofacts" --mapplan "$build/client/mapplan" --shadergen "$build/client/cod2-shadergen" --vkd3d "$build/vkd3d/install" --version "$version" \
        ${component_args[@]+"${component_args[@]}"} \
        ${COD2_SENTRY_DSN:+--sentry-dsn "$COD2_SENTRY_DSN"} \
        ${COD2_POSTHOG_KEY:+--posthog-key "$COD2_POSTHOG_KEY"}
}
