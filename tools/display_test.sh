#!/bin/sh
# Host-only checks for the Fit/Stretch presentation rectangle.
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
T="$HERE/build/display_test"
mkdir -p "$T"
${CC:-cc} -std=c99 -Wall -Wextra -Werror -I"$HERE/runtime/host" \
    "$HERE/tools/display_test.c" "$HERE/runtime/host/ffx_display.c" -o "$T/display_test"
"$T/display_test"
