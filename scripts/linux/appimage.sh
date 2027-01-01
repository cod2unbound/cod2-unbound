#!/bin/bash
# Assemble a type 2 image locally. No FUSE, appimagetool or runtime execution.
set -euo pipefail
export LC_ALL=C
umask 022
fail() { printf '%s\n' "$1" >&2; exit 1; }
[[ $# == 4 ]] || fail "Usage: $0 STAGE VERSION OUTDIR RUNTIME_X86_64"
[[ $(uname -s) == Linux ]] || fail "Build AppImages on Linux."
[[ $2 =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || fail "Invalid version."
if [[ ! ${SOURCE_DATE_EPOCH:-} =~ ^(0|[1-9][0-9]{0,9})$ ]] || (( SOURCE_DATE_EPOCH > 4294967295 )); then
    fail "Set SOURCE_DATE_EPOCH to a Unix timestamp that fits in 32 bits."
fi
here=$(cd -P -- "$(dirname -- "$0")" && pwd -P)
stage=$(realpath -e -- "$1")
out=$(realpath -m -- "$3")
id=com.cod2unbound.App
campaign=$stage/lib/cod2-unbound/Campaign
name=CoD2-Unbound-$2-x86_64
if [[ ${COD2_UNBOUND_CAMPAIGN:-0} == 1 ]]; then
    [[ -d $campaign && ! -L $campaign && -x $campaign/campaign_client &&
       -x $campaign/campaign/campaign && -f $campaign/campaign/fight.gsc ]] ||
        fail "Missing the staged campaign client or controller."
    name+=-campaign-test
elif [[ -e $campaign || -L $campaign ]]; then
    fail "A public AppImage cannot include the campaign."
fi
name+=.AppImage
[[ $stage != / && $out != "$stage" && $out != "$stage/"* ]] || fail "Use separate staging and output directories."
[[ ! -e $out/$name && ! -L $out/$name && ! -e $out/$name.sha256 && ! -L $out/$name.sha256 ]] ||
    fail "Output already exists."
[[ ! -L $stage/bin && ! -L $stage/share && -x $stage/bin/cod2-unbound &&
   -f $stage/share/applications/$id.desktop &&
   -f $stage/share/icons/hicolor/372x372/apps/$id.png ]] || fail "Incomplete desktop payload."
[[ -d $stage/lib/cod2-unbound && ! -L $stage/lib && ! -L $stage/lib/cod2-unbound &&
   -f $stage/lib/cod2-unbound/archive && ! -L $stage/lib/cod2-unbound/archive ]] ||
    fail "Missing regular archive marker in the staged installation."

mkdir -p -- "$out"
work=$(mktemp -d "$out/.appimage.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
# AppImage/type2-runtime fedfad51acc2860b2916a1eef32ba4a500ff31ef
# continuous release asset 657374641, runtime-x86_64 (statically linked).
sha256=617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46
cp -- "$4" "$work/runtime"
(cd "$work" && [[ $(stat -c %s runtime) == 944632 ]] &&
    printf '%s  runtime\n' "$sha256" | sha256sum --strict -c -) ||
    fail "AppImage runtime differs from the pinned x86_64 asset."

app=$work/AppDir
mkdir -p "$app/usr"
cp -a -- "$stage"/{bin,lib,share} "$app/usr/"
mkdir "$app/usr/share/doc"
install -d "$app/usr/share/doc/cod2-unbound"
install -m 0644 "$stage"/{LICENSE,README.md} "$app/usr/share/doc/cod2-unbound/"
mv -T "$app/usr/lib/cod2-unbound/"{archive,appimage}
install -m 0755 "$stage/install-desktop.sh" "$app/usr/install-desktop.sh"
install -m 0755 "$here/AppRun" "$app/AppRun"
ln -s "usr/share/applications/$id.desktop" "$app/$id.desktop"
ln -s "usr/share/icons/hicolor/372x372/apps/$id.png" "$app/$id.png"
ln -s "$id.png" "$app/.DirIcon"

# squashfs-tools 4.6.1 rejects SOURCE_DATE_EPOCH alongside explicit times.
# Set both times so even files older than the epoch have the same timestamp.
env -u SOURCE_DATE_EPOCH mksquashfs "$app" "$work/payload" \
    -noappend -all-root -no-xattrs -reproducible -no-progress \
    -mkfs-time "$SOURCE_DATE_EPOCH" -all-time "$SOURCE_DATE_EPOCH" \
    -comp zstd -b 1M -processors 1
cat "$work/runtime" "$work/payload" > "$work/$name"
chmod 0755 "$work/$name"
(cd "$work" && sha256sum "$name" | tee "$name.sha256")
ln -T -- "$work/$name" "$out/$name"
ln -T -- "$work/$name.sha256" "$out/$name.sha256"
