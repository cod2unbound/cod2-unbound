#!/bin/bash
# Optional archive or AppImage integration. Register opening choices without changing defaults.
set -euo pipefail

fail() { printf '%s\n' "$1" >&2; exit 1; }
[[ $# == 0 || ( $# == 1 && $1 == --remove ) ]] || fail "Usage: $0 [--remove]"
remove=false
if (( $# )); then remove=true; fi
[[ $(uname -s) == Linux ]] || fail "Desktop integration requires Linux."
root=$(cd -P -- "$(dirname -- "$0")" && pwd -P)
data=${XDG_DATA_HOME:-}
if [[ $data != /* ]]; then data=$HOME/.local/share; fi
[[ $data == /* && $data != / ]] || fail "Choose an absolute user data directory."
[[ $root != *[[:cntrl:]]* ]] || fail "Move the archive to a path without control characters."
id=com.cod2unbound.App
entry=applications/$id.desktop
executable=$root/bin/cod2-unbound
image=false
if [[ -f $root/lib/cod2-unbound/appimage ]]; then
    image=true
    executable=${COD2_DESKTOP_IMAGE:-}
    [[ $executable == /* && $executable != *[[:cntrl:]]* && -f $executable ]] ||
        fail "Run the installed AppImage with --install-desktop or --uninstall-desktop."
fi
template=$root/share/$entry
[[ -f $template ]] || fail "Run this script from the extracted CoD2 Unbound archive."
if ! $remove; then
    [[ -x $executable ]] || fail "Missing executable in bin. Extract the complete archive."
fi

# Desktop files unescape values once, then parse quoting in Exec. Double a
# literal percent to keep it separate from the single URI field code.
render_entry() {
    local ch encoded="" i line
    for ((i=0; i<${#executable}; ++i)); do
        ch=${executable:i:1}
        case $ch in
            \\) encoded+="\\\\\\\\" ;;
            '"'|'$'|'`') encoded+="\\\\$ch" ;;
            '%') encoded+='%%' ;;
            *) encoded+=$ch ;;
        esac
    done
    while IFS= read -r line; do
        case $line in
            Exec=*)
                if [[ $executable == *%* && ${1:-} != legacy ]]; then
                    # GIO checks the executable before expanding %% to %. Keep
                    # the script constant. Paths and URIs are positional arguments.
                    # shellcheck disable=SC2016
                    printf '%s' 'Exec=/bin/sh -c "exec \\"\\$@\\"" cod2-unbound '
                else
                    printf 'Exec='
                fi
                printf '"%s" -- %%u\n' "$encoded" ;;
            *) printf '%s\n' "$line" ;;
        esac
    done < "$template"
    printf 'X-CoD2Unbound-Archive=true\n'
}

# The AppImage mount disappears after exit, so copy its icons and MIME
# definitions. The archive can link to its permanent installation directory.
shopt -s nullglob
assets=("mime/packages/$id.xml")
for icon in "$root"/share/icons/hicolor/*/apps/"$id.png"; do
    assets+=("${icon#"$root/share/"}")
done
(( ${#assets[@]} > 1 )) || fail "No launcher icon found. Extract the complete archive."
desktop=$data/$entry
ours() {
    [[ ! -L $desktop && -f $desktop ]] && cmp -s -- "$desktop" <(render_entry "$@")
}
# Archive updates may change the name, icon or window class. Match the
# registration marker and the full escaped command, including the old
# percent-path spelling. Reject extra groups and ambiguous duplicate keys.
archive_entry() {
    local fields='^[[:space:]]*(\[|(Exec|X-CoD2Unbound-Archive)[[:space:]]*=)' actual expected
    ! $image && [[ ! -L $desktop && -f $desktop ]] || return 1
    actual=$(grep -aE "$fields" "$desktop") || return 1
    expected=$(render_entry | grep -aE "$fields") || return 1
    if [[ $actual == "$expected" ]]; then return 0; fi
    [[ $executable == *%* ]] || return 1
    expected=$(render_entry legacy | grep -aE "$fields") || return 1
    [[ $actual == "$expected" ]]
}
installed() {
    if $image; then
        [[ ! -L $data/$1 && -f $data/$1 ]] && cmp -s -- "$data/$1" "$root/share/$1"
    else
        [[ -L $data/$1 && $(readlink -- "$data/$1") == "$root/share/$1" ]]
    fi
}

if $remove; then
    # Also accept the exact entry written before the GIO percent-path fix.
    if ours || archive_entry || { [[ $executable == *%* ]] && ours legacy; }; then
        rm -- "$desktop"
    elif [[ -e $desktop || -L $desktop ]]; then
        fail "The desktop entry belongs to a different copy or has changed. Leaving it in place."
    elif $image; then
        exit 0
    fi
    for asset in "${assets[@]}"; do
        if installed "$asset"; then rm -- "$data/$asset"; fi
    done
else
    if [[ -e $desktop || -L $desktop ]]; then
        ours || archive_entry || fail "A different desktop entry exists. Uninstall its integration first."
    fi
    for asset in "${assets[@]}"; do
        [[ -f $root/share/$asset ]] || fail "Missing archive asset: $asset"
        if [[ -e $data/$asset || -L $data/$asset ]]; then
            if $image && ! ours; then fail "An existing desktop asset would be replaced: $asset"; fi
            installed "$asset" || fail "An existing desktop asset would be replaced: $asset"
        fi
    done
    # An incomplete AppImage registration has no desktop entry to identify
    # its copies on the next attempt. Undo only assets created by this run.
    created=()
    tmp=
    cleanup() {
        local asset
        if [[ -n $tmp ]]; then rm -f -- "$tmp"; fi
        if ! ours; then
            for asset in "${created[@]}"; do
                if installed "$asset"; then rm -- "$data/$asset"; fi
            done
        fi
    }
    trap cleanup EXIT
    mkdir -p -- "$data/applications"
    for asset in "${assets[@]}"; do
        if ! installed "$asset"; then
            mkdir -p -- "$data/${asset%/*}"
            if $image; then
                tmp=$(mktemp "$data/${asset%/*}/.cod2.XXXXXXXX")
                install -m 0644 "$root/share/$asset" "$tmp"
                ln -T -- "$tmp" "$data/$asset"
                created+=("$asset")
                rm -- "$tmp"
                tmp=
            else
                ln -sT -- "$root/share/$asset" "$data/$asset"
                created+=("$asset")
            fi
        fi
    done
    if ! ours; then
        tmp=$(mktemp "$data/applications/.$id.XXXXXXXX")
        render_entry > "$tmp"
        chmod 644 "$tmp"
        if archive_entry; then
            mv -T -- "$tmp" "$desktop"
        else
            ln -T -- "$tmp" "$desktop"
            rm -- "$tmp"
        fi
    fi
    trap - EXIT
fi

if command -v update-mime-database >/dev/null; then
    if [[ -d $data/mime/packages ]]; then update-mime-database "$data/mime"; fi
else
    printf '%s\n' "Install shared-mime-info and run this command again to refresh file types." >&2
fi
if command -v update-desktop-database >/dev/null; then
    if [[ -d $data/applications ]]; then update-desktop-database "$data/applications"; fi
else
    printf '%s\n' "Install desktop-file-utils and run this command again to refresh link handlers." >&2
fi
if $remove; then
    printf '%s\n' "Removed desktop integration. Game files and settings are unchanged."
elif $image; then
    printf '%s\n' "Registered CoD2 Unbound. Run this AppImage with --uninstall-desktop before moving or replacing it."
else
    printf '%s\n' "Registered CoD2 Unbound. Run uninstall-desktop.sh before moving or deleting this folder."
fi
