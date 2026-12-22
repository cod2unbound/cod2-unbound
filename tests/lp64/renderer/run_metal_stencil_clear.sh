#!/bin/bash
# run_metal_stencil_clear.sh <folder with lib/libd3d9metal.dylib and include/d3d9metal.h>
# The folder is what scripts/build-d3d9metal.sh leaves in its prefix. Needs a Metal GPU,
# opens no window. Exit 0: every clear reached the stencil; 1: one did not; 2: could not run.
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
prefix=${1:?give the prefix of the Metal library}
work=$(/usr/bin/mktemp -d "${TMPDIR:-/tmp}/metal-stencil.XXXXXX")
trap '/bin/rm -r "$work"' EXIT
/usr/bin/xcrun clang -arch arm64 -fobjc-arc -Wall -Wextra -Werror -I "$prefix/include" \
    "$here/metal_stencil_clear.m" -framework QuartzCore -framework Foundation -framework Metal -o "$work/test"
"$work/test" "$prefix/lib/libd3d9metal.dylib"
