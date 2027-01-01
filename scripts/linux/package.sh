#!/bin/bash
# Assemble a fresh launcher publish and two native CMake build trees.
set -euo pipefail
export LC_ALL=C TZ=UTC
unset TAR_OPTIONS GZIP
umask 022
if [[ $# != 6 || ! $1 =~ ^[0-9]+\.[0-9]+\.[0-9]+$ || ! ${SOURCE_DATE_EPOCH:-} =~ ^[0-9]{1,10}$ ]]; then
    echo "Usage: SOURCE_DATE_EPOCH=SECONDS $0 VERSION LAUNCHER CLIENT_SDK PLAIN CODX NEW_OUTPUT" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")" && pwd -P)
root=$(cd "$here/../.." && pwd -P)
name="CoD2-Unbound-$1-linux-x86_64"
if [[ ${COD2_UNBOUND_CAMPAIGN:-0} == 1 ]]; then name+=-campaign-test; fi
launcher=$(realpath -e "$2")
if [[ ${COD2_UNBOUND_CAMPAIGN:-0} != 1 && ( -e $launcher/Campaign || -L $launcher/Campaign ) ]]; then
    echo "Use a launcher without the campaign for a public archive." >&2
    exit 1
fi
sdk=$(realpath -e "$3")
plain=$(realpath -e "$4")
codx=$(realpath -e "$5")
mkdir -- "$6"
out=$(realpath -e "$6")
stage="$out/$name"
app="$stage/lib/cod2-unbound"
id=com.cod2unbound.App
mkdir -p "$stage/bin" "$app/lib" "$stage/share/"{applications,mime/packages,metainfo}
install -m 755 "$here/cod2-unbound" "$stage/bin/"
install -m 644 "$here/desktop/$id.desktop" "$stage/share/applications/"
install -m 644 "$here/desktop/$id.xml" "$stage/share/mime/packages/"
install -m 644 "$here/desktop/$id.metainfo.xml" "$stage/share/metainfo/"
desktop-file-validate "$stage/share/applications/$id.desktop"
for size in 16 48 372; do
    install -Dm644 "$root/dotnet/CoD2Unbound.Windows/Assets/mark-$size.png" \
        "$stage/share/icons/hicolor/${size}x$size/apps/$id.png"
done
test -x "$launcher/CoD2Unbound.Linux.App"
test -s "$launcher/CoD2Unbound.Linux.App.runtimeconfig.json"
test -s "$launcher/notices/dxvk.txt"
test -s "$launcher/notices/lucide.txt"
test -s "$launcher/notices/courier-prime.txt"
# Only include published runtime files, our assets and component notices.
cd "$launcher"
install -m 755 CoD2Unbound.Linux.App "$app/"
install -m 644 ./*.dll ./*.json ./*.so "$app/"
mkdir "$app/Assets" "$app/notices"
install -m 644 Assets/*.svg Assets/*.png Assets/*.ttf "$app/Assets/"
install -m 644 notices/*.txt "$app/notices/"
install -m 644 "$sdk/licenses/vkd3d-2.1.tar.xz" "$root/scripts/build-linux-client-deps.sh" "$app/notices/"
(cd "$app/notices" && echo "7510146aff2adfb4ae07ab890701a607e5ff7c66e57100cfc9f630ec92eeda6a  vkd3d-2.1.tar.xz" | sha256sum --strict -c -)
for lib in libSDL2-2.0.so.0 libSDL3.so.0 libdxvk_d3d9.so.0 libvkd3d-shader.so.1; do
    install -m 644 "$sdk/lib/$lib" "$app/lib/$lib"
done
echo "2496ac21c894c0ce80ad29ad72cce7190d0cbfa6fe5bae3927edc7f7884cc272  $app/lib/libdxvk_d3d9.so.0" | sha256sum --strict -c -
native() {
    objcopy --strip-debug --remove-section=.gnu_debuglink -- "$1" "$2"
    chmod 755 "$2"
    local info
    info=$(readelf -Whd "$2")
    if [[ $info != *'Advanced Micro Devices X86-64'* || $info == *'(RPATH)'* || $info == *'(RUNPATH)'* ]]; then
        echo "Rebuild $1 for Linux x86-64 with -DCMAKE_SKIP_RPATH=ON" >&2
        exit 1
    fi
}
for edition in plain codx; do
    build=$plain
    if [[ $edition == codx ]]; then build=$codx; fi
    mkdir -p "$app/engine/$edition"
    for file in cod2_linux cod2_lnxded; do native "$build/$file" "$app/engine/$edition/$file"; done
done
reader=$plain
if [[ ${COD2_CODX_147:-0} == 1 || ${COD2_CODX_147:-0} == true ]]; then reader=$codx; fi
native "$reader/demofacts" "$app/demofacts"
native "$plain/mapplan" "$app/mapplan"
python3 -B "$here/check-abi.py" "$stage"
install -m 644 "$root/LICENSE" "$here/README.md" "$stage/"
# Opt-in local packages only. The AppImage uses this same staged tree.
if [[ ${COD2_UNBOUND_CAMPAIGN:-0} == 1 ]]; then
    python3 -I -B "$root/tools/campaign/stage.py" --platform linux --build "$plain" --output "$app/Campaign"
    for file in "$app"/Campaign/{campaign_client,campaign/{campaign,libcampaign_vm.so}}; do
        info=$(readelf -Whd "$file")
        if [[ $info != *'Advanced Micro Devices X86-64'* || $info == *'(RPATH)'* || $info == *'(RUNPATH)'* ]]; then
            echo "Rebuild the campaign with -DCMAKE_SKIP_RPATH=ON" >&2
            exit 1
        fi
    done
elif [[ -e $app/Campaign || -L $app/Campaign ]]; then
    echo "A public archive cannot include the campaign." >&2
    exit 1
fi
touch "$app/archive"
cd "$out"
# Keep the optional per-user integration scripts out of the sandboxed formats.
install -m 755 "$here/desktop/"{install-desktop,uninstall-desktop}.sh "$stage/"
tar --format=gnu --sort=name --mtime="@$SOURCE_DATE_EPOCH" --owner=0 --group=0 --numeric-owner \
    -cf - "$name" | gzip -n -6 > "$name.tar.gz"
sha256sum "$name.tar.gz" | tee "$name.tar.gz.sha256"
