#!/bin/bash
# Publish from a local NuGet feed in a clean .NET 10 SDK environment.
# Include the client SDK licences and upstream DXVK v3.1.1 LICENSE
# (dxvk-3.1.1-LICENSE.txt) with the three NuGet packages in INPUT.
set -euo pipefail
if [[ $# != 3 ]]; then
    echo "Usage: $0 INPUT CLIENT_SDK_LICENSES NEW_OUTPUT" >&2
    exit 2
fi
root=$(cd "$(dirname "$0")/../.." && pwd -P)
input=$(realpath -e "$1")
licenses=$(realpath -e "$2")
out=$(realpath -m "$3")
[[ ! -e $out && ! -L $3 && $(uname -s) == Linux ]]
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
export HOME="$work/home" DOTNET_CLI_HOME="$work/home" NUGET_PACKAGES="$work/packages" DOTNET_CLI_TELEMETRY_OPTOUT=1
export DOTNET_GENERATE_ASPNET_CERTIFICATE=false DOTNET_NOLOGO=1
mkdir "$work/home" "$work/feed" "$work/notices"
cd "$work/feed"
cat > pins <<'SUMS'
4f48051ab89575999f426340665f1fa0f7545829b331902a9d993d513fe4a338  microsoft.netcore.app.runtime.linux-x64.10.0.15.nupkg
251e96d072db6ce0ba6ed5cbe2e9b64afdbd80740e12cc0a954cc3b43472b8f8  microsoft.netcore.app.host.linux-x64.10.0.15.nupkg
f091ffccab4d03993e660bace277659a79dee0972f54d7f1f4bd46d680966241  bouncycastle.cryptography.2.7.0.nupkg
a5cb1a6ded7d2d7e92d550ba28edd21be2d1d4044662b399887351023e30ce64  dxvk-3.1.1-LICENSE.txt
SUMS
while read -r _ name; do cp -- "$input/$name" .; done < pins
sha256sum --strict -c pins
# Publish for a different RID in an isolated copy. The portable lockfiles in
# the checkout must stay unchanged, even if restore or compilation fails.
cd "$root"
cp --parents RELEASE_VERSION dotnet/{Directory.Build.props,NuGet.Config,global.json,CampaignProcess.cs} \
    dotnet/CoD2Unbound.Windows/Platform/WindowsUdpTransport.cs \
    launcher/Resources/Fonts/CourierPrime-*.ttf \
    launcher/Resources/{ConfigCatalog,ConfigRulesets,ConfigOptimizer,WeaponNames}.json "$work"
if [[ ${COD2_CODX_147:-0} == 1 || ${COD2_CODX_147:-0} == true ]]; then
    cp --parents launcher/Resources/ConfigCatalog147.json "$work"
fi
cp -R dotnet/CoD2Unbound.Windows/Assets "$work/dotnet/CoD2Unbound.Windows/"
for project in CoD2Unbound.Core CoD2Unbound.Linux CoD2Unbound.Linux.App; do
    find "dotnet/$project" -type d \( -name bin -o -name obj \) -prune -o \
        -type f \( -name '*.cs' -o -name '*.csproj' -o -name packages.lock.json \) -exec cp --parents -t "$work" {} +
done
cd "$work/dotnet"
project=CoD2Unbound.Linux.App
args=(-m:3 -p:NuGetAudit=false -p:DisableTransitiveFrameworkReferenceDownloads=true --source "$work/feed")
dotnet restore "$project" --locked-mode "${args[@]}"
dotnet restore "$project" -p:RuntimeIdentifier=linux-x64 -p:SelfContained=true -p:RuntimeFrameworkVersion=10.0.15 "${args[@]}"
notices="$work/notices"
cp "$root/LICENSE" "$notices/unbound.txt"
cp "$root/third_party/minimp3/LICENSE" "$notices/minimp3.txt"
cp "$root/dotnet/CoD2Unbound.Windows/Notices/speex.txt" "$notices/"
cp "$root/scripts/linux/engine-notices.txt" "$notices/opencod2.txt"
sed -n '/^Engine source notices$/,$p' "$root/scripts/linux/server/THIRD-PARTY.txt" > "$notices/engine-third-party.txt"
cp "$root/launcher/Resources/Fonts/OFL-BigShouldersStencilDisplay.txt" "$notices/big-shoulders.txt"
cp "$root/launcher/Resources/Fonts/OFL-CourierPrime.txt" "$notices/courier-prime.txt"
cp "$root/dotnet/CoD2Unbound.Linux.App/LICENSE-Lucide.txt" "$notices/lucide.txt"
cp "$work/feed/dxvk-3.1.1-LICENSE.txt" "$notices/dxvk.txt"
for name in SDL3-LICENSE sdl2-compat-LICENSE vkd3d-LICENSE vkd3d-COPYING vkd3d-AUTHORS COPYING.MinGW-w64; do
    cp "$licenses/$name.txt" "$notices/"
done
runtime="$NUGET_PACKAGES/microsoft.netcore.app.runtime.linux-x64/10.0.15"
cp "$runtime/LICENSE.TXT" "$notices/dotnet.txt"
cp "$runtime/THIRD-PARTY-NOTICES.TXT" "$notices/dotnet-third-party.txt"
cp "$NUGET_PACKAGES/bouncycastle.cryptography/2.7.0/LICENSE.md" "$notices/bouncycastle.txt"
for notice in "$notices"/*.txt; do test -s "$notice"; done
dotnet publish "$project" -r linux-x64 --self-contained true --no-restore -c Release -o "$work/publish" \
    -p:RuntimeFrameworkVersion=10.0.15 -p:LinuxNotices="$notices" -p:PublishReadyToRun=false \
    -p:DebugType=None -p:DebugSymbols=false -m:3
test -x "$work/publish/$project"
cp -R "$notices" "$work/publish/"
mv -T "$work/publish" "$out"
