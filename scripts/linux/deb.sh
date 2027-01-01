#!/bin/bash
# Build an unsigned Ubuntu 24.04 package from the desktop archive's staging tree.
set -euo pipefail
export LC_ALL=C TZ=UTC
umask 022
fail() { printf '%s\n' "$1" >&2; exit 1; }
[[ $# == 3 ]] || fail "Usage: $0 STAGE VERSION OUTDIR"
[[ $(uname -s) == Linux && $2 =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || fail "Expected Linux and a version such as 0.7.0."
[[ ${SOURCE_DATE_EPOCH:-} =~ ^[0-9]{1,10}$ ]] || fail "Set SOURCE_DATE_EPOCH to the commit timestamp."
[[ ${DEB_MAINTAINER:-} =~ ^[[:print:]]+\ \<[^[:space:]\<\>]+@[^[:space:]\<\>]+\>$ ]] ||
    fail "Set DEB_MAINTAINER to the package maintainer's Name <email>."
stage=$(realpath -e -- "$1")
[[ ! -e $stage/lib/cod2-unbound/Campaign && ! -L $stage/lib/cod2-unbound/Campaign ]] ||
    fail "Use a public archive without the campaign."
out=$(realpath -m -- "$3")
name=cod2-unbound_${2}_amd64.deb
[[ $stage != / && $out != "$stage" && $out != "$stage/"* ]] || fail "Use separate staging and output directories."
[[ ! -e $out/$name && ! -L $out/$name && ! -e $out/$name.sha256 && ! -L $out/$name.sha256 ]] ||
    fail "Output already exists."
[[ ! -L $stage/bin && ! -L $stage/lib && ! -L $stage/share && -x $stage/bin/cod2-unbound &&
   -f $stage/lib/cod2-unbound/archive && -f $stage/share/applications/com.cod2unbound.App.desktop ]] ||
    fail "Expected the staged desktop archive."
mkdir -p -- "$out"
work=$(mktemp -d "$out/.deb.XXXXXXXX")
trap 'rm -r -- "$work"' EXIT
cd "$work"
mkdir -p pkg/DEBIAN pkg/usr/share/doc/cod2-unbound
cp -a -- "$stage"/{bin,lib,share} pkg/usr/
# Without a portable package marker the launcher uses distribution updates.
rm -- pkg/usr/lib/cod2-unbound/archive
install -m 0644 "$stage/LICENSE" pkg/usr/share/doc/cod2-unbound/copyright
install -m 0644 "$stage/README.md" pkg/usr/share/doc/cod2-unbound/
cat > pkg/DEBIAN/control <<EOF
Package: cod2-unbound
Version: $2
Section: games
Priority: optional
Architecture: amd64
Maintainer: $DEB_MAINTAINER
Installed-Size: $(du -sk --apparent-size pkg/usr | cut -f1)
Depends: libc6 (>= 2.38), libgcc-s1, libstdc++6, zlib1g, libcurl4t64, libssl3t64, libicu74, libgtk-3-0t64, librsvg2-2, libfontconfig1, libgl1, libx11-6, libvulkan1
Recommends: mesa-vulkan-drivers | vulkan-icd, libpulse0, libasound2t64, shared-mime-info
Homepage: https://cod2unbound.com/
Description: Play Call of Duty 2 multiplayer on Linux
 Includes the launcher, Original 1.3, CoD2x and dedicated servers.
 Requires your own licensed game files and a compatible Vulkan driver.
EOF
find pkg -exec touch -h -d "@$SOURCE_DATE_EPOCH" {} +
dpkg-deb --root-owner-group --threads-max=3 -Zxz -z6 --build pkg "$name"
sha256sum "$name" | tee "$name.sha256"
ln -T -- "$name" "$out/$name"
ln -T -- "$name.sha256" "$out/$name.sha256"
