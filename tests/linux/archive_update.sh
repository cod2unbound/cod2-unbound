#!/bin/bash
# Exercise the archive scripts without a desktop session or a game installation.
set -euo pipefail
source_dir=$(cd "$(dirname "$0")/../../scripts/linux/desktop" && pwd)
work=$(mktemp -d)
trap 'rm -r -- "$work"' EXIT
export HOME=$work XDG_DATA_HOME=$work/data
id=com.cod2unbound.App
entry=$XDG_DATA_HOME/applications/$id.desktop
for folder in 'Game' 'Game 100% %U "$"'; do
    root=$work/$folder
    mkdir -p "$root"/{bin,share/{applications,mime/packages,icons/hicolor/16x16/apps}}
    cp "$source_dir"/*.sh "$root/"
    cp "$source_dir/$id.desktop" "$root/share/applications/"
    cp "$source_dir/$id.xml" "$root/share/mime/packages/"
    touch "$root/share/icons/hicolor/16x16/apps/$id.png" "$root/bin/cod2-unbound"
    chmod +x "$root/bin/cod2-unbound"
    "$root/install-desktop.sh"
    cp "$entry" "$work/current"
    sed '/^StartupWMClass=/d' "$work/current" > "$work/old"
    if cmp -s "$work/current" "$work/old"; then echo 'Missing older template fixture' >&2; exit 1; fi
    cp "$work/old" "$entry"
    "$root/install-desktop.sh"
    cmp "$entry" "$work/current"
    for change in '/^X-CoD2Unbound-Archive=/d' 's|/bin/cod2-unbound|/other/bin/cod2-unbound|' \
                  '/^Exec=/p' 's/^X-CoD2Unbound-Archive=true$/X-CoD2Unbound-Archive=false/'; do
        sed "$change" "$work/old" > "$work/foreign"
        cp "$work/foreign" "$entry"
        for action in install uninstall; do
            if "$root/$action-desktop.sh" 2>"$work/error"; then
                echo "Unexpected $action of another entry ($change)" >&2
                exit 1
            fi
            cmp "$entry" "$work/foreign"
            test -L "$XDG_DATA_HOME/mime/packages/$id.xml"
        done
    done
    rm "$entry"
    ln -s "$work/old" "$entry"
    for action in install uninstall; do
        if "$root/$action-desktop.sh" 2>"$work/error"; then exit 1; fi
        test -L "$entry"
    done
    rm "$entry"
    if [[ $folder == *%* ]]; then
        sed 's|^Exec=/bin/sh .* cod2-unbound "|Exec="|' "$work/old" > "$entry"
        grep -q '^Exec="' "$entry"
        "$root/install-desktop.sh"
        cmp "$entry" "$work/current"
    fi
    cp "$work/old" "$entry"
    "$root/uninstall-desktop.sh"
    test ! -e "$entry"
    test ! -L "$XDG_DATA_HOME/mime/packages/$id.xml"
done
echo 'PASS: archive updates and removal preserve unrelated registrations'
