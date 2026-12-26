#!/bin/sh
# compile one file for the Windows x86_64 test host (llvm-mingw)
M=$(cd ~ && pwd -W)/dev-tools/llvm-mingw-20261202-ucrt-x86_64
H=$(cd "$(dirname "$0")/.." && pwd -W)
P="$H/build/pcrecomp/runtime"
S="$H/build/win/sdl2"
SRC=$(cd ~ && pwd -W)/dev-tools/SDL2/SDL2-2.32.10
exec "$M/bin/x86_64-w64-mingw32-clang.exe" -fno-strict-aliasing -fwrapv -w -O1 -D_GNU_SOURCE -DHLE_NO_METAL \
  -I"$S/include" -I"$S/include-config-release/SDL2" -I"$S/include/SDL2" -I"$SRC/include" \
  -I"$H/runtime/compat" -I"$P/recomp32" -I"$P/win32hle" -I"$(cd ~ && pwd -W)/dev-tools/pl_mpeg" "$@"
