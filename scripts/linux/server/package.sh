#!/usr/bin/env bash
# Package the two existing Linux server targets. No installation, network access
# or execution of the input programs. See BUILD.md for the required tools.
set -euo pipefail
export LC_ALL=C TZ=UTC
unset TAR_OPTIONS GZIP
umask 022

fail() { printf '%s\n' "$*" >&2; exit 1; }
[[ $# == 4 ]] || fail "Usage: $0 VERSION PLAIN/cod2_lnxded CODX/cod2_lnxded OUTPUT"
version=$1
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[a-zA-Z0-9.]+)?$ && ${#version} -le 40 ]] || fail 'Expected a version such as 0.7.0'
[[ ${SOURCE_DATE_EPOCH:-} =~ ^[0-9]{1,10}$ ]] || fail 'Set SOURCE_DATE_EPOCH to the build timestamp in seconds'
here=$(cd -- "$(dirname -- "$0")" && pwd -P)
name="CoD2-Unbound-$version-linux-x86_64-server"
archive="$name.tar.gz"
mkdir -p -- "$4"
output=$(cd -- "$4" && pwd -P)
for file in "$archive" "$archive.sha256"; do
    [[ ! -e "$output/$file" && ! -L "$output/$file" ]] || fail "Output already exists: $file"
done
stage=$(mktemp -d -- "$output/.server.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
tree="$stage/$name"
mkdir -p "$tree/engine/plain" "$tree/engine/codx"
cp -- "$here/../../../LICENSE" "$here/NOTICE.md" "$here/THIRD-PARTY.txt" \
    "$here/README.md" "$here/unbound_server.cfg" "$tree/"
chmod 0644 "$tree"/{LICENSE,NOTICE.md,THIRD-PARTY.txt,README.md,unbound_server.cfg}
printf 'Linux x86-64 dedicated server %s\n' "$version" > "$tree/dependencies.txt"

package_server() {
    local edition=$1 input=$2 binary info dependency libraries versions
    binary="$tree/engine/$edition/cod2_lnxded"
    [[ ${input##*/} == cod2_lnxded && -f $input && ! -L $input && -x $input ]] ||
        fail "Expected the built $edition cod2_lnxded executable"
    # Retain function names for crash diagnostics. Do not copy debug paths or
    # anything else from the build directory.
    objcopy --strip-debug --remove-section=.gnu_debuglink -- "$input" "$binary"
    chmod 0755 "$binary"
    info=$(readelf -Whld "$binary")
    [[ $info =~ Class:[[:space:]]+ELF64 && $info =~ Type:[[:space:]]+EXEC &&
       $info =~ Machine:[[:space:]]+Advanced[[:space:]]Micro[[:space:]]Devices[[:space:]]X86-64 &&
       $info == *'Requesting program interpreter: /lib64/ld-linux-x86-64.so.2]'* ]] ||
        fail "Expected the Linux x86-64 $edition server"
    [[ $info != *'(RPATH)'* && $info != *'(RUNPATH)'* ]] ||
        fail "$edition uses a private library search path"
    libraries=$(sed -n 's/^.*(NEEDED).*Shared library: \[\(.*\)\]$/\1/p' <<< "$info" | sort -u)
    grep -Fxq 'libc.so.6' <<< "$libraries" || fail "Missing glibc dependency for $edition"
    grep -Fxq 'libz.so.1' <<< "$libraries" || fail "Missing zlib dependency for $edition"
    if [[ $edition == codx ]]; then
        grep -Fxq 'libcurl.so.4' <<< "$libraries" || fail 'Expected a CoD2x build with shared libcurl'
    fi
    while IFS= read -r dependency; do
        case "$dependency" in
            libc.so.6|libm.so.6|libdl.so.2|libpthread.so.0|libz.so.1|libgcc_s.so.1|libstdc++.so.6|ld-linux-x86-64.so.2) ;;
            libcurl.so.4) [[ $edition == codx ]] || fail 'Unexpected libcurl in Original 1.3' ;;
            *) fail "Unexpected $edition dependency: $dependency" ;;
        esac
    done <<< "$libraries"
    versions=$(readelf -WV "$binary" | awk '/Name:/ {print $3}' | sort -Vu)
    {
        printf '\nengine/%s/cod2_lnxded\nInterpreter: /lib64/ld-linux-x86-64.so.2\n' "$edition"
        printf 'Direct system libraries:\n%s\nVersion requirements:\n%s\n' "$libraries" "$versions"
    } >> "$tree/dependencies.txt"
}
package_server plain "$2"
package_server codx "$3"
(
    cd -- "$tree"
    sha256sum LICENSE NOTICE.md README.md THIRD-PARTY.txt dependencies.txt \
        engine/codx/cod2_lnxded engine/plain/cod2_lnxded unbound_server.cfg > SHA256SUMS
    sha256sum --strict --check SHA256SUMS
)
(
    cd -- "$stage"
    tar --format=ustar --sort=name --mtime="@$SOURCE_DATE_EPOCH" --owner=0 --group=0 \
        --numeric-owner -cf - "$name" | gzip -n -9 > "$archive"
    sha256sum "$archive" > "$archive.sha256"
    # Publish both files locally without overwriting an earlier build.
    ln -T -- "$archive" "$output/$archive"
    ln -T -- "$archive.sha256" "$output/$archive.sha256"
)
printf '%s/%s\n' "$output" "$archive"
