#!/bin/bash
# Export a prebuilt x86_64 installation to a local, unsigned single-file bundle.
# No SDK, configured Flatpak remote or installed runtime is used during export.
set -euo pipefail
export LC_ALL=C TZ=UTC
umask 022
fail() { printf '%s\n' "$1" >&2; exit 1; }
[[ $# == 3 ]] || fail "Usage: $0 STAGE VERSION OUTDIR"
[[ $(uname -s) == Linux ]] || fail "Build Flatpaks on Linux."
[[ $2 =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || fail "Invalid version."
if [[ ! ${SOURCE_DATE_EPOCH:-} =~ ^(0|[1-9][0-9]{0,9})$ ]] || (( SOURCE_DATE_EPOCH > 4294967295 )); then
    fail "Set SOURCE_DATE_EPOCH to a Unix timestamp that fits in 32 bits."
fi
stage=$(realpath -e -- "$1")
[[ ! -e $stage/lib/cod2-unbound/Campaign && ! -L $stage/lib/cod2-unbound/Campaign ]] ||
    fail "Use a public archive without the campaign."
out=$(realpath -m -- "$3")
id=com.cod2unbound.App
name=CoD2-Unbound-$2-x86_64.flatpak
[[ $stage != / && $out != "$stage" && $out != "$stage/"* ]] || fail "Use separate staging and output directories."
[[ ! -e $out/$name && ! -L $out/$name && ! -e $out/$name.sha256 && ! -L $out/$name.sha256 ]] ||
    fail "Output already exists."
[[ ! -L $stage/bin && ! -L $stage/share && -x $stage/bin/cod2-unbound &&
   -f $stage/share/applications/$id.desktop &&
   -f $stage/share/metainfo/$id.metainfo.xml && -f $stage/share/mime/packages/$id.xml ]] ||
    fail "Incomplete desktop payload."
[[ -d $stage/lib/cod2-unbound && ! -L $stage/lib && ! -L $stage/lib/cod2-unbound &&
   -f $stage/lib/cod2-unbound/archive && ! -L $stage/lib/cod2-unbound/archive ]] ||
    fail "Missing regular archive marker in the staged installation."

mkdir -p -- "$out"
work=$(mktemp -d "$out/.flatpak.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export HOME=$work/home XDG_DATA_HOME=$work/data XDG_CONFIG_HOME=$work/config
export XDG_CACHE_HOME=$work/cache XDG_RUNTIME_DIR=$work/run
export FLATPAK_USER_DIR=$work/user FLATPAK_SYSTEM_DIR=$work/system
mkdir -m 0700 "$HOME" "$XDG_RUNTIME_DIR"

# Supply the files and metadata that build-init would create. The GNOME
# runtime provides GTK 3 and a glibc new enough for the Ubuntu 24.04 build.
app=$work/app
mkdir -p "$app/files" "$app/var/tmp"
cp -a -- "$stage"/{bin,lib,share} "$app/files/"
mkdir "$app/files/share/doc"
install -d "$app/files/share/doc/cod2-unbound"
install -m 0644 "$stage"/{LICENSE,README.md} "$app/files/share/doc/cod2-unbound/"
mv -T "$app/files/lib/cod2-unbound/"{archive,flatpak}
cat > "$app/metadata" <<METADATA
[Application]
name=$id
runtime=org.gnome.Platform/x86_64/50
sdk=org.gnome.Sdk/x86_64/50
METADATA

# Read only the standard game folder, never a Steam account or a whole
# library. Custom libraries, Wine and removable media use the folder portal.
game_paths=()
for steam in .local/share/Steam .steam/debian-installation snap/steam/common/.local/share/Steam \
    .var/app/com.valvesoftware.Steam/{data/Steam,.local/share/Steam}; do
    game_paths+=("--filesystem=~/$steam/steamapps/common/Call of Duty 2:ro")
done
# Multiplayer needs the network. The X11 fallback needs IPC for shared
# graphics buffers. DRI enables Vulkan without granting all host devices.
flatpak build-finish --no-inherit-permissions --command=cod2-unbound \
    --share=network --share=ipc --socket=wayland --socket=fallback-x11 \
    --socket=pulseaudio --device=dri "${game_paths[@]}" "$app"
test -f "$app/export/share/applications/$id.desktop"
test -f "$app/export/share/mime/packages/$id.xml"
timestamp=$(date -u -d "@$SOURCE_DATE_EPOCH" +%Y-%m-%dT%H:%M:%SZ)
# Some offline build containers cannot create a second user namespace.
# Only allow in-container validation for the exact shipped project icons.
options=()
if [[ ${COD2_ISOLATED_ICON_CHECK:-0} == 1 ]]; then
    (
        cd "$app/export/share/icons"
        test "$(find . -type f | wc -l)" = 3
        test -z "$(find . -type l -print -quit)"
        sha256sum --strict -c - <<'SUMS'
3508c782cfdcd3bb27c1b3ac83acd761aaffba56b94644289587317b4a3214b4  hicolor/16x16/apps/com.cod2unbound.App.png
590b5bfcf17fce58f6490984e8fea488264181eb39e36301c42b8e5b21ca5a23  hicolor/372x372/apps/com.cod2unbound.App.png
afb66c0376ea92e0e1fc1d83b126c361bff1058e9575c859bc1b5a4c1838f70b  hicolor/48x48/apps/com.cod2unbound.App.png
SUMS
    )
    options+=(--disable-sandbox)
fi
flatpak build-export "${options[@]}" --arch=x86_64 --timestamp="$timestamp" --subject="CoD2 Unbound $2" \
    --no-update-summary "$work/repo" "$app" stable
flatpak build-bundle --arch=x86_64 "$work/repo" "$work/unsigned.flatpak" "$id" stable
# Use GLib to read the typed delta, so a format change fails the build.
read -r -a glib_flags <<< "$(pkg-config --cflags --libs glib-2.0)"
"${CC:-cc}" -std=c11 -O2 -Wall -o "$work/bundle-time" "$(dirname "$0")/bundle-time.c" "${glib_flags[@]}"
"$work/bundle-time" "$work/unsigned.flatpak" "$work/$name" "$SOURCE_DATE_EPOCH"
(cd "$work" && sha256sum "$name" | tee "$name.sha256")
ln -T -- "$work/$name" "$out/$name"
ln -T -- "$work/$name.sha256" "$out/$name.sha256"
