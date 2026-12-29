#!/bin/bash
set -euo pipefail
if (( $# )); then echo "Usage: $0" >&2; exit 2; fi
root=$(cd -P -- "$(dirname -- "$0")" && pwd -P)
exec "$root/install-desktop.sh" --remove
