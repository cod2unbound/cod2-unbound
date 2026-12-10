#!/usr/bin/env bash
# Build a fresh Windows release under an isolated output directory.
#   layout     unsigned payload only
#   test       signed with a disposable lab certificate (the default signer)
#   production signed with the publisher certificate through the cloud signing
#              service; needs the private signing settings file, the owner's
#              Azure sign-in, a clean release commit and COD2_WINDOWS_TOOL_CACHE
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
output="${COD2_WINDOWS_RELEASE_OUTPUT:-$root/output/r05/package}"
base=sha256:eb9d795192ea5bf14d58d939dd76b2c3e4fe344f2a91b713093ba5a4d728b7e6
mode=${1:-layout}
launcher=${2:-}
[[ $# -le 2 ]] && [[ $mode == layout || $mode == test || $mode == production ]] &&
    [[ $mode == layout || -n $launcher ]] || {
    echo "Usage: $0 layout [LAUNCHER_WIN_X64_ZIP] | {test|production} LAUNCHER_WIN_X64_ZIP" >&2
    exit 2
}
settings="${COD2_WINDOWS_SIGNING_SETTINGS:-$HOME/.config/cod2-unbound/windows-signing.json}"
cache="${COD2_WINDOWS_TOOL_CACHE:-}"
signing=()
if [[ $mode == production ]]; then
    # Refuse before building: settings, clean release commit, a token, cached tools.
    [[ -n $cache ]] || { echo "Production signing refused: set COD2_WINDOWS_TOOL_CACHE to the checked tool cache" >&2; exit 2; }
    python3 -B "$root/tools/windows/package/production.py" preflight --settings "$settings" --root "$root"
    settings="$(cd "$(dirname "$settings")" && pwd)/$(basename "$settings")"
    signing=(--mount "type=bind,source=$settings,target=/signing/settings.json,readonly")
fi
: "${COD2_WINDOWS_COMPANY:?Specify the Windows publisher/company name}"
export COD2_WINDOWS_COMPANY COD2_WINDOWS_JOBS="${COD2_WINDOWS_JOBS:-3}"
export COD2_WINDOWS_COMMIT
COD2_WINDOWS_COMMIT=$(git -C "$root" rev-parse --short=12 HEAD)
COD2_PRODUCT_VERSION=$(python3 -B "$root/tools/build-version.py")
export COD2_PRODUCT_VERSION
COD2_RELEASE_BUILD_USERS="$(id -un)${COD2_RELEASE_BUILD_USERS:+;$COD2_RELEASE_BUILD_USERS}"
export COD2_RELEASE_BUILD_USERS
export SOURCE_DATE_EPOCH
SOURCE_DATE_EPOCH=$(git -C "$root" log -1 --format=%ct)
image=$base
runner=()
handoff=()
network=()
if [[ -n $launcher ]]; then
    launcher="$(cd "$(dirname "$launcher")" && pwd)/$(basename "$launcher")"
    [[ -f $launcher ]] || { echo "Launcher publish ZIP not found: $launcher" >&2; exit 2; }
    handoff=(--mount "type=bind,source=$launcher,target=/launcher-win-x64.zip,readonly")
fi
if [[ -n $cache ]]; then
    # Inno Setup and Jsign come from the cache and the build runs without a network.
    cache=$(cd "$cache" && pwd)
    handoff+=(--mount "type=bind,source=$cache,target=/tools,readonly")
    network=(--network none)
fi
if [[ $mode != layout ]]; then
    : "${COD2_WINDOWS_PACKAGE_IMAGE:?Specify the package build image by ID (see tools/windows/README.md)}"
    image=$COD2_WINDOWS_PACKAGE_IMAGE
    runner=(xvfb-run -a)
    if [[ ! $image =~ ^sha256:[0-9a-f]{64}$ ]]; then
        echo "COD2_WINDOWS_PACKAGE_IMAGE must be a full local image ID" >&2
        exit 2
    fi
fi

mkdir -p "$output"
run=$(mktemp -d "$output/release-XXXXXXXX")
echo "Windows $mode output in $run"
build=(docker run --rm --init --pull=never --platform linux/amd64
    --label cod2.windows.check=package ${network[@]+"${network[@]}"}
    -v "$root:/src:ro" -v "$run:/out"
    ${handoff[@]+"${handoff[@]}"} ${signing[@]+"${signing[@]}"}
    -e COD2_WINDOWS_COMPANY -e COD2_WINDOWS_JOBS -e COD2_WINDOWS_COMMIT -e COD2_PRODUCT_VERSION
    -e COD2_RELEASE_BUILD_USERS -e SOURCE_DATE_EPOCH -e COD2_SIGN_QUEUE=/out/sign-queue
    "$image" ${runner[@]+"${runner[@]}"} python3 -B /src/tools/windows/package/release.py "$mode")
[[ $mode == production ]] || exec "${build[@]}"

# Only the signing service container has a network. It starts, with a fresh
# token on its standard input, when the offline build asks for its first signature.
queue="$run/sign-queue"
mkdir "$queue"
"${build[@]}" &
builder=$!
signer=
stop_signer() {
    touch "$queue/stop"
    if [[ -n $signer ]]; then wait "$signer" || true; fi
    echo "Signatures made in this run: $(cat "$queue/signatures" 2>/dev/null || echo 0)"
}
trap stop_signer EXIT
while kill -0 "$builder" 2>/dev/null; do
    if [[ -z $signer ]] && compgen -G "$queue/*.request" > /dev/null; then
        token=$(python3 -B "$root/tools/windows/package/production.py" token --settings "$settings") || {
            kill "$builder" 2>/dev/null || true
            exit 1
        }
        printf '%s\n' "$token" | docker run --rm -i --init --pull=never --platform linux/amd64 \
            --label cod2.windows.check=package-signing \
            -v "$root:/src:ro" -v "$run:/out" ${handoff[@]+"${handoff[@]}"} "${signing[@]}" \
            "$image" python3 -B /src/tools/windows/package/sign_service.py \
            /out/sign-queue /tools/jsign-7.6.jar /signing/settings.json "${COD2_SIGN_LIMIT:-400}" &
        signer=$!
        token=
    fi
    sleep 2
done
status=0
wait "$builder" || status=$?
exit "$status"
