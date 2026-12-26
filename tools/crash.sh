#!/bin/sh
# tools/crash.sh LOG: the [crash] lines of a run of ffx-host.exe as functions and source lines.
LOG=${1:?a run log}
EXE="$(dirname "$0")/../build/win/ffx/ffx-host.exe"
A2L=$(ls -d ~/dev-tools/llvm-mingw-*/bin/addr2line.exe | tail -1)
grep "^\[crash\]" "$LOG" | head -3
grep -o "ffx-host.exe+0x[0-9a-f]*" "$LOG" | sed 's/ffx-host.exe+//' | while read off; do
    # addresses are offsets from the image base (0x140000000 for x86_64 PE)
    printf '%s ' "$off"; "$A2L" -f -C -p -e "$EXE" $(printf '0x%x' $((0x140000000 + off)))
done
