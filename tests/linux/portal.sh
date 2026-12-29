#!/usr/bin/env bash
# Usage: bash tests/linux/portal.sh /path/to/CoD2Unbound.Linux.Tests
# The session bus has no activation directories and only one local Unix transport.
set -euo pipefail
umask 077
ulimit -c 0
if [[ $# == 0 || $(uname -s) != Linux ]]; then
    echo "Expected the Linux launcher test command." >&2
    exit 2
fi
work=$(mktemp -d /tmp/cod2-portal.XXXXXXXX)
trap 'rm -r -- "$work"' EXIT
export HOME=$work TMPDIR=$work XDG_RUNTIME_DIR=$work XDG_CONFIG_HOME=$work/config XDG_DATA_HOME=$work/data
export DBUS_SYSTEM_BUS_ADDRESS="unix:path=$work/absent" DOTNET_EnableDiagnostics=0 LC_ALL=C.UTF-8
unset DISPLAY WAYLAND_DISPLAY DBUS_SESSION_BUS_ADDRESS DBUS_STARTER_ADDRESS DBUS_STARTER_BUS_TYPE
read -ra flags <<< "$(pkg-config --cflags --libs gio-unix-2.0)"
"${CC:-cc}" -std=gnu11 -Wall -Wextra -Werror "$(dirname "$0")/portal.c" "${flags[@]}" -o "$work/portal"
cat > "$work/bus.conf" <<END
<busconfig>
  <type>session</type>
  <listen>unix:path=$work/bus</listen>
  <auth>EXTERNAL</auth>
  <policy context="default">
    <allow user="*"/>
    <allow own="org.freedesktop.portal.Desktop"/>
    <allow send_destination="*"/>
    <allow receive_sender="*"/>
  </policy>
</busconfig>
END
mkdir "$work/Folder"
printf fixture > "$work/Folder/100%2B + #1.CFG"
timeout 60s dbus-run-session --config-file="$work/bus.conf" -- bash -euo pipefail -s -- "$@" <<'SESSION'
    [[ ${DBUS_SESSION_BUS_ADDRESS%%,*} == "unix:path=$HOME/bus" && -S $HOME/bus ]]
    "$HOME/portal" &
    pid=$!
    trap "kill $pid 2>/dev/null || true" EXIT
    until [[ -f $HOME/ready ]]; do kill -0 "$pid"; sleep 0.02; done
    "$@" --check-portal "$HOME"
    wait "$pid"
    trap - EXIT
SESSION
