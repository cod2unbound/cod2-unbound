#!/bin/sh
# Signs index.json with the maintainer's Ed25519 key and writes index.sig and index.pub.
set -eu
usage() {
    echo "Usage: sh sign-index.sh [--create-key | --replace-key] <catalogue folder> <private key file>" >&2
    exit 2
}
mode=sign
case "${1:-}" in
    --create-key) mode=create; shift ;;
    --replace-key) mode=replace; shift ;;
    -*) usage ;;
esac
[ "$#" -eq 2 ] || usage

here=$(CDPATH= cd -- "$(dirname "$0")" && pwd -P)
root=$(CDPATH= cd -- "$1" && pwd -P)
case "$2" in
    /*) key=$2 ;;
    *) key=$PWD/$2 ;;
esac
if [ "$mode" = create ]; then
    # The resolved path is also checked in Swift before writing, including new parents.
    [ ! -e "$key" ] && [ ! -L "$key" ] || { echo "Key already exists." >&2; exit 1; }
else
    [ -f "$key" ] || { echo "Signing key missing. Use --create-key for a new catalogue." >&2; exit 1; }
fi

scratch=$(mktemp -d "${TMPDIR:-/tmp}/cod2-directory-sign.XXXXXX")
publication=
cleanup() {
    rm -rf "$scratch"
    if [ -n "$publication" ]; then rm -rf "$publication"; fi
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
/usr/bin/xcrun swiftc -swift-version 6 -target "$(uname -m)-apple-macos13" -sdk "$(/usr/bin/xcrun --show-sdk-path)" -O -parse-as-library \
    "$here/Sign.swift" -o "$scratch/sign"
if [ "$mode" = create ]; then
    "$scratch/sign" create "$key" "$root"
    echo "Created a new signing key at $key. Back it up outside the repository."
    exit 0
fi
"$scratch/sign" public "$key" "$root" "$scratch/public"
for file in index.pub index.sig; do
    if [ -L "$root/$file" ] || [ -d "$root/$file" ]; then
        echo "$file must be a regular catalogue file." >&2
        exit 1
    fi
done
if [ -e "$root/index.pub" ] || [ -L "$root/index.pub" ]; then
    if [ "$mode" = sign ]; then
        if ! /usr/bin/base64 -D -i "$root/index.pub" > "$scratch/established" ||
           ! cmp -s "$scratch/public" "$scratch/established"; then
            echo "The signing key does not match index.pub. Use --replace-key only for an intentional key rotation." >&2
            exit 1
        fi
    fi
fi
publication=$(mktemp -d "$root/.signing.XXXXXX")
"$scratch/sign" sign "$root/index.json" "$key" "$publication/index.sig"
"$scratch/sign" verify "$root/index.json" "$scratch/public" "$publication/index.sig"
if [ "$mode" = replace ] || [ ! -e "$root/index.pub" ]; then
    /usr/bin/base64 -i "$scratch/public" > "$publication/index.pub"
    mv -f "$publication/index.pub" "$root/index.pub"
fi
mv -f "$publication/index.sig" "$root/index.sig"
echo "Signed $root/index.json. Public key: $(/bin/cat "$root/index.pub")"
