#!/bin/sh
# Download the curl source, once, and build a static libcurl for one MinGW target.
#   tools/windows/fetch-curl.sh CACHE_DIR TOOLCHAIN_FILE TARGET_TRIPLE
# Prints the owned cache entry, which holds install/lib/libcurl.a. HTTP and HTTPS only, with Windows'
# own TLS (Schannel), so the game needs no extra DLL.
#
# The checksum below was checked on 2026-11-10 against the release's detached
# signature (curl-8.14.1.tar.gz.asc) from the curl release key,
# 27EDEAF22F3ABCEB50DB9A125CC908FDB71E12C2, Daniel Stenberg.
set -eu
VERSION=8.14.1
SHA256=6766ada7101d292b42b8b15681120acd68effa4a9660935853cf6d61f0d984d4
ARCHIVE="curl-${VERSION}.tar.gz"
URL="https://curl.se/download/${ARCHIVE}"

toolchain=$2
target=$3
case "$target" in
    i686-w64-mingw32|x86_64-w64-mingw32) ;;
    *) echo "Unsupported libcurl target: $target" >&2; exit 2 ;;
esac
mkdir -p -- "$1"
cache=$(CDPATH= cd -- "$1" && pwd -P)
dest="$cache/curl-$VERSION-$target"
stamp=".complete-$VERSION"
complete() {
    [ ! -L "$1" ] && [ -f "$1/$stamp" ] &&
        [ -f "$1/install/lib/libcurl.a" ] && [ -f "$1/install/include/curl/curl.h" ] &&
        [ -f "$1/COPYING" ]
}
if complete "$dest"; then
    printf '%s\n' "$dest"
    exit 0
fi

scratch=$(mktemp -d "$dest.stage.XXXXXX")
stage="$scratch/new"
backup="$scratch/previous"
lock="$dest.lock"
locked=
cleanup() {
    if [ -e "$backup" ] && [ ! -e "$dest" ] && [ ! -L "$dest" ]; then
        if ! cmake -E rename "$backup" "$dest"; then
            echo "Could not restore the prior libcurl build. It is at $backup." >&2
            return
        fi
    fi
    if [ -n "$locked" ]; then rmdir "$lock"; fi
    rm -rf "$scratch"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
mkdir "$stage"
curl -fsSL -o "$scratch/$ARCHIVE" "$URL"
(cd "$scratch" && printf '%s  %s\n' "$SHA256" "$ARCHIVE" | sha256sum -c - >/dev/null)
tar -xzf "$scratch/$ARCHIVE" -C "$scratch"
cp "$scratch/curl-$VERSION/COPYING" "$stage/COPYING"
if ! cmake -S "$scratch/curl-$VERSION" -B "$scratch/build" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$toolchain" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$stage/install" -DCMAKE_INSTALL_LIBDIR=lib \
    -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON -DBUILD_CURL_EXE=OFF -DBUILD_TESTING=OFF \
    -DBUILD_LIBCURL_DOCS=OFF -DBUILD_MISC_DOCS=OFF -DENABLE_CURL_MANUAL=OFF \
    -DHTTP_ONLY=ON -DCURL_USE_SCHANNEL=ON -DCURL_USE_LIBPSL=OFF -DCURL_USE_LIBSSH2=OFF \
    -DUSE_LIBIDN2=OFF -DUSE_NGHTTP2=OFF -DCURL_ZLIB=OFF -DCURL_BROTLI=OFF -DCURL_ZSTD=OFF \
    >"$stage/configure.log" 2>&1; then
    cat "$stage/configure.log" >&2
    exit 1
fi
if ! cmake --build "$scratch/build" --parallel "${COD2_WINDOWS_JOBS:-3}" >"$stage/build.log" 2>&1 ||
   ! cmake --install "$scratch/build" >>"$stage/build.log" 2>&1; then
    cat "$stage/build.log" >&2
    exit 1
fi
touch "$stage/$stamp"
complete "$stage" || { echo "The staged libcurl install is incomplete." >&2; exit 1; }

# Keep concurrent builds independent until publication. Recheck under the lock
# in case another configure already published a complete cache entry.
attempts=0
until mkdir "$lock" 2>/dev/null; do
    if complete "$dest"; then printf '%s\n' "$dest"; exit 0; fi
    attempts=$((attempts + 1))
    [ "$attempts" -lt 10 ] || { echo "Cannot lock libcurl cache entry $dest" >&2; exit 1; }
    sleep 1
done
locked=yes
if ! complete "$dest"; then
    if [ -L "$dest" ] || { [ -e "$dest" ] && [ ! -d "$dest" ]; }; then
        echo "Libcurl cache entry is not a directory: $dest" >&2
        exit 1
    fi
    if [ -d "$dest" ]; then cmake -E rename "$dest" "$backup"; fi
    cmake -E rename "$stage" "$dest"
fi
printf '%s\n' "$dest"
