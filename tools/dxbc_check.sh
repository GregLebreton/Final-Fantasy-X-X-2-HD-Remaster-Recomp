#!/bin/sh
# dxbc_check.sh - translate every dumped shader (FFX_SHADER_DUMP) and validate the SPIR-V.
#   tools/dxbc_check.sh [shader dir]     default build/win/ffx/shaders
# Builds tools/dxbc_test.c with runtime/host/d3d11/dxbc.c (llvm-mingw), writes the .spv files to
# build/win/spv and runs the NDK's spirv-val on each (Vulkan 1.1 rules). Game data: stays in build/.
set -e
cd "$(dirname "$0")/.."
DEV=${DEV_TOOLS:-$HOME/dev-tools}
CC=$(ls -d "$DEV"/llvm-mingw-*/bin | tail -1)/x86_64-w64-mingw32-clang
VAL=$(ls -d "$DEV"/android-sdk/ndk/*/shader-tools/*/ | tail -1)spirv-val
IN=${1:-build/win/ffx/shaders}
OUT=build/win/spv
mkdir -p "$OUT"
rm -f "$OUT"/*.spv
"$CC" -O1 -g -Wall -Wno-unused-variable -I runtime/host/d3d11 tools/dxbc_test.c runtime/host/d3d11/dxbc.c -o build/win/dxbc_test.exe
build/win/dxbc_test.exe "$IN" "$OUT" || true
bad=0
for f in "$OUT"/*.spv; do
    if ! out=$("$VAL" --target-env vulkan1.1 "$f" 2>&1); then
        bad=$((bad + 1))
        [ $bad -le 8 ] && echo "INVALID $(basename "$f"): $out"
    fi
done
echo "spirv-val: $bad invalid of $(ls "$OUT"/*.spv | wc -l)"
